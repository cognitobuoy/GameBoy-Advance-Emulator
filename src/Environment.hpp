#pragma once

#include "MemoryArena.hpp"

#include <cstdlib>
#include <optional>
#include <stdexcept>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace gba::detail
{
[[nodiscard]] inline std::optional<memory::String> ReadEnvironmentVariable(const char* name)
{
#if defined(_WIN32)
    SetLastError(ERROR_SUCCESS);
    const DWORD required = GetEnvironmentVariableA(name, nullptr, 0);
    if (required == 0)
    {
        if (GetLastError() == ERROR_ENVVAR_NOT_FOUND)
        {
            return std::nullopt;
        }
        return memory::String{};
    }
    memory::String result(required, '\0');
    const DWORD written = GetEnvironmentVariableA(name, result.data(), required);
    if (written >= required)
    {
        throw std::runtime_error("Environment variable changed while it was being read");
    }
    result.resize(written);
    return result;
#else
    const char* value = std::getenv(name);
    if (value == nullptr)
    {
        return std::nullopt;
    }
    return memory::String(value);
#endif
}
} // namespace gba::detail
