#include "SingleInstance.hpp"

#include "MemoryArena.hpp"

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <cstdlib>
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>

#include <array>
#include <charconv>
#include <string>
#endif

namespace gba
{
#if defined(_WIN32)
namespace
{
// Session-local names, so each signed-in user gets their own instance.
[[nodiscard]] memory::WString KernelObjectName(std::string_view name, std::wstring_view suffix)
{
    memory::WString result(L"Local\\");
    for (const char character : name)
    {
        result.push_back(static_cast<wchar_t>(static_cast<unsigned char>(character)));
    }
    result.append(suffix);
    return result;
}

struct WindowSearch
{
    DWORD processId;
    HWND window;
};

[[nodiscard]] BOOL CALLBACK FindProcessWindow(HWND window, LPARAM parameter)
{
    auto* search = reinterpret_cast<WindowSearch*>(parameter);
    DWORD processId = 0;
    GetWindowThreadProcessId(window, &processId);
    // The app's main window is its only unowned, visible top-level window.
    if (processId == search->processId && IsWindowVisible(window) != FALSE &&
        GetWindow(window, GW_OWNER) == nullptr)
    {
        search->window = window;
        return FALSE;
    }
    return TRUE;
}
} // namespace

SingleInstance::SingleInstance(std::string_view name)
{
    const auto mutexName = KernelObjectName(name, L".Instance");
    mutex_ = CreateMutexW(nullptr, FALSE, mutexName.c_str());
    // Without a mutex there is no way to coordinate, so run rather than refuse to start.
    const bool alreadyRunning = mutex_ != nullptr && GetLastError() == ERROR_ALREADY_EXISTS;
    const auto ownerName = KernelObjectName(name, L".Owner");
    if (!alreadyRunning)
    {
        primary_ = true;
        primaryProcessId_ = static_cast<std::uint32_t>(GetCurrentProcessId());
        // Record this process's ID where a later copy can find it.
        ownerMapping_ = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0,
                                           sizeof(DWORD), ownerName.c_str());
        if (ownerMapping_ != nullptr)
        {
            if (void* view = MapViewOfFile(ownerMapping_, FILE_MAP_WRITE, 0, 0, sizeof(DWORD)))
            {
                *static_cast<DWORD*>(view) = GetCurrentProcessId();
                UnmapViewOfFile(view);
            }
        }
        return;
    }
    CloseHandle(mutex_);
    mutex_ = nullptr;
    HANDLE mapping = OpenFileMappingW(FILE_MAP_READ, FALSE, ownerName.c_str());
    if (mapping == nullptr)
    {
        return;
    }
    if (const void* view = MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, sizeof(DWORD)))
    {
        const DWORD processId = *static_cast<const DWORD*>(view);
        if (processId != 0U)
        {
            primaryProcessId_ = static_cast<std::uint32_t>(processId);
        }
        UnmapViewOfFile(view);
    }
    CloseHandle(mapping);
}

SingleInstance::~SingleInstance()
{
    if (ownerMapping_ != nullptr)
    {
        CloseHandle(ownerMapping_);
    }
    if (mutex_ != nullptr)
    {
        CloseHandle(mutex_);
    }
}

bool SingleInstance::ActivatePrimaryWindow() const
{
    if (!primaryProcessId_.has_value())
    {
        return false;
    }
    WindowSearch search{static_cast<DWORD>(*primaryProcessId_), nullptr};
    EnumWindows(FindProcessWindow, reinterpret_cast<LPARAM>(&search));
    if (search.window == nullptr)
    {
        return false;
    }
    if (IsIconic(search.window) != FALSE)
    {
        ShowWindow(search.window, SW_RESTORE);
    }
    return SetForegroundWindow(search.window) != FALSE;
}
#else
namespace
{
[[nodiscard]] memory::String LockFilePath(std::string_view name)
{
    // The runtime directory belongs to the user; /tmp is shared, so name the file per user.
    const char* runtimeDirectory = std::getenv("XDG_RUNTIME_DIR");
    if (runtimeDirectory != nullptr && runtimeDirectory[0] != '\0')
    {
        return memory::String(runtimeDirectory) + "/" + memory::String(name) + ".lock";
    }
    return "/tmp/" + memory::String(name) + "-" + memory::String(std::to_string(getuid())) +
           ".lock";
}

[[nodiscard]] std::optional<std::uint32_t> ReadProcessId(int file)
{
    std::array<char, 16> text{};
    const auto length = pread(file, text.data(), text.size(), 0);
    if (length <= 0)
    {
        return std::nullopt;
    }
    std::uint32_t processId = 0U;
    const auto* end = text.data() + length;
    const auto [last, error] = std::from_chars(text.data(), end, processId);
    if (error != std::errc{} || last == text.data() || processId == 0U)
    {
        return std::nullopt;
    }
    return processId;
}
} // namespace

SingleInstance::SingleInstance(std::string_view name)
{
    lockFile_ = open(LockFilePath(name).c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0600);
    if (lockFile_ < 0)
    {
        // Without a lock file there is no way to coordinate, so run rather than refuse to start.
        primary_ = true;
        primaryProcessId_ = static_cast<std::uint32_t>(getpid());
        return;
    }
    if (flock(lockFile_, LOCK_EX | LOCK_NB) == 0)
    {
        primary_ = true;
        primaryProcessId_ = static_cast<std::uint32_t>(getpid());
        const auto text = std::to_string(getpid());
        if (ftruncate(lockFile_, 0) == 0)
        {
            [[maybe_unused]] const auto written = pwrite(lockFile_, text.data(), text.size(), 0);
        }
        return;
    }
    primaryProcessId_ = ReadProcessId(lockFile_);
    close(lockFile_);
    lockFile_ = -1;
}

SingleInstance::~SingleInstance()
{
    // Closing the file releases the lock. The file stays, so the next copy locks the same one.
    if (lockFile_ >= 0)
    {
        close(lockFile_);
    }
}

bool SingleInstance::ActivatePrimaryWindow() const
{
    return false;
}
#endif

bool SingleInstance::IsPrimary() const
{
    return primary_;
}

std::optional<std::uint32_t> SingleInstance::PrimaryProcessId() const
{
    return primaryProcessId_;
}
} // namespace gba
