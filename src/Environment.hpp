#pragma once

#include <cstdlib>
#include <optional>
#include <stdexcept>
#include <string>

namespace gba::detail {
inline std::optional<std::string> ReadEnvironmentVariable(const char* name) {
#if defined(_WIN32)
  char* value = nullptr;
  std::size_t length = 0;
  const auto error = _dupenv_s(&value, &length, name);
  if (error != 0) {
    std::free(value);
    throw std::runtime_error(std::string("Could not read environment variable: ") + name);
  }
  if (value == nullptr)
    return std::nullopt;
  std::string result(value);
  std::free(value);
  return result;
#else
  const char* value = std::getenv(name);
  if (value == nullptr)
    return std::nullopt;
  return std::string(value);
#endif
}
} // namespace gba::detail
