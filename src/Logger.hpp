#pragma once

namespace gba
{
enum class LogLevel
{
    debug,
    info,
    warning,
    error
};

void Log(LogLevel level, const char* format, ...) noexcept;
} // namespace gba

#ifndef GBA_LOG_LEVEL
#define GBA_LOG_LEVEL 0
#endif

#define GBA_LOG_DEBUG(...)                                                                         \
    do                                                                                             \
    {                                                                                              \
        if (GBA_LOG_LEVEL <= 0)                                                                    \
            ::gba::Log(::gba::LogLevel::debug, __VA_ARGS__);                                       \
    } while (false)
#define GBA_LOG_INFO(...) ::gba::Log(::gba::LogLevel::info, __VA_ARGS__)
#define GBA_LOG_WARNING(...) ::gba::Log(::gba::LogLevel::warning, __VA_ARGS__)
#define GBA_LOG_ERROR(...) ::gba::Log(::gba::LogLevel::error, __VA_ARGS__)
