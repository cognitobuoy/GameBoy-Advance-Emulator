#ifndef GBA_APP_ENTRY_POINT
#error "GBA_APP_ENTRY_POINT must name the application entry function"
#endif

extern int GBA_APP_ENTRY_POINT(int argc, char** argv);

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>

#include <cstdlib>
#include <exception>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
std::string ToUtf8(const wchar_t* argument) {
  const int length = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, argument, -1, nullptr, 0, nullptr, nullptr);
  if (length == 0)
    throw std::runtime_error("Could not convert a Windows command-line argument to UTF-8");
  std::string converted(static_cast<std::size_t>(length), '\0');
  if (WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, argument, -1, converted.data(), length, nullptr, nullptr) == 0)
    throw std::runtime_error("Could not convert a Windows command-line argument to UTF-8");
  converted.pop_back();
  return converted;
}
} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
  int argumentCount = 0;
  LPWSTR* wideArguments = CommandLineToArgvW(GetCommandLineW(), &argumentCount);
  if (wideArguments == nullptr) {
    MessageBoxW(nullptr, L"Could not read the Windows command line.", L"Game Boy Advance Emulator",
                MB_OK | MB_ICONERROR);
    return EXIT_FAILURE;
  }

  std::vector<std::string> arguments;
  std::vector<char*> argumentPointers;
  try {
    arguments.reserve(static_cast<std::size_t>(argumentCount));
    for (int index = 0; index < argumentCount; ++index)
      arguments.push_back(ToUtf8(wideArguments[index]));

    argumentPointers.reserve(arguments.size() + 1);
    for (auto& argument : arguments)
      argumentPointers.push_back(argument.data());
    argumentPointers.push_back(nullptr);
  } catch (const std::exception& error) {
    LocalFree(wideArguments);
    MessageBoxA(nullptr, error.what(), "Game Boy Advance Emulator", MB_OK | MB_ICONERROR);
    return EXIT_FAILURE;
  }
  LocalFree(wideArguments);
  return GBA_APP_ENTRY_POINT(argumentCount, argumentPointers.data());
}
#else
int main(int argc, char** argv) {
  return GBA_APP_ENTRY_POINT(argc, argv);
}
#endif
