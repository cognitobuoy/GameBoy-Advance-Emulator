#include "Logger.hpp"

#include <array>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <mutex>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace gba
{
namespace
{
std::mutex logMutex;
constexpr std::array<const char*, 4> levelNames{"DEBUG", "INFO", "WARN", "ERROR"};
} // namespace

void Log(LogLevel level, const char* format, ...) noexcept
{
    std::array<char, 1024> buffer{};
    va_list args;
    va_start(args, format);
    const int length = std::vsnprintf(buffer.data(), buffer.size(), format, args);
    va_end(args);
    if (length < 0)
    {
        return;
    }
    const auto index = static_cast<unsigned int>(level);
    const char* label = index < levelNames.size() ? levelNames[index] : "LOG";
    std::lock_guard lock(logMutex);
    std::fwrite("[", 1, 1, stderr);
    std::fwrite(label, 1, std::strlen(label), stderr);
    std::fwrite("] ", 1, 2, stderr);
    const auto messageLength = static_cast<std::size_t>(length) < buffer.size()
                                   ? static_cast<std::size_t>(length)
                                   : buffer.size() - 1;
    std::fwrite(buffer.data(), 1, messageLength, stderr);
    std::fwrite("\n", 1, 1, stderr);
#if defined(_WIN32)
    std::array<char, 1056> debugMessage{};
    std::snprintf(debugMessage.data(), debugMessage.size(), "[%s] %s\n", label, buffer.data());
    OutputDebugStringA(debugMessage.data());
    if (level == LogLevel::error)
    {
        MessageBoxA(nullptr, buffer.data(), "Game Boy Advance Emulator", MB_OK | MB_ICONERROR);
    }
#endif
}
} // namespace gba
