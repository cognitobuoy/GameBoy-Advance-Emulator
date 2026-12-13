#include "Localization.hpp"
#include "Environment.hpp"

#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string_view>

namespace gba {
namespace {
void LoadFile(const std::filesystem::path& path,
              std::unordered_map<std::string, std::string>& strings, bool required) {
  std::ifstream input(path);
  if (!input) {
    if (required)
      throw std::runtime_error("Could not open locale file: " + path.string());
    return;
  }
  std::string line;
  std::size_t lineNumber = 0;
  while (std::getline(input, line)) {
    ++lineNumber;
    const auto first = line.find_first_not_of(" \t\r");
    if (first == std::string::npos || line[first] == '#' || line[first] == ';')
      continue;
    const auto equals = line.find('=', first);
    if (equals == std::string::npos)
      throw std::runtime_error("Expected key=value in " + path.string() + ":" +
                               std::to_string(lineNumber));
    const auto keyEnd =
        equals > first ? line.find_last_not_of(" \t\r", equals - 1) : std::string::npos;
    const auto valueStart = line.find_first_not_of(" \t", equals + 1);
    if (keyEnd == std::string::npos || valueStart == std::string::npos)
      throw std::runtime_error("Empty localization key or value in " + path.string());
    const auto valueEnd = line.find_last_not_of(" \t\r");
    strings[line.substr(first, keyEnd - first + 1)] =
        line.substr(valueStart, valueEnd - valueStart + 1);
  }
}
} // namespace

std::string_view Localization::Text(const std::string& key) const {
  const auto found = strings_.find(key);
  return found == strings_.end() ? std::string_view(key) : std::string_view(found->second);
}

Localization LoadLocalization(const std::string& language, const std::string& directory) {
  if (language.empty() ||
      language.find_first_not_of(
          "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") != std::string::npos)
    throw std::runtime_error("Invalid locale name: " + language);
  Localization localization;
  const auto base = std::filesystem::path(directory);
  LoadFile(base / "en.lang", localization.strings_, true);
  if (language != "en")
    LoadFile(base / (language + ".lang"), localization.strings_, true);
  localization.language_ = language;
  return localization;
}

std::optional<std::string> LocaleFromArgs(int argc, char* const argv[]) {
  for (int index = 1; index < argc; ++index) {
    const std::string_view argument(argv[index]);
    constexpr std::string_view prefix = "--locale=";
    if (argument.starts_with(prefix))
      return std::string(argument.substr(prefix.size()));
    if (argument == "--locale") {
      if (index + 1 >= argc)
        throw std::runtime_error("--locale requires a language code");
      return argv[index + 1];
    }
  }
  return std::nullopt;
}

std::string SystemLanguageFromEnvironment() {
  const auto environmentLocale = detail::ReadEnvironmentVariable("LANG");
  if (environmentLocale.has_value() && !environmentLocale->empty()) {
    std::string language = *environmentLocale;
    const auto separator = language.find_first_of("_.@");
    if (separator != std::string::npos)
      language.resize(separator);
    if (language.size() >= 2)
      language.resize(2);
    if (language == "C" || language == "c" || language == "PO" || language == "po")
      return "en";
    if (!language.empty())
      return language;
  }
  return "en";
}

std::string SelectedLanguageFromArgs(int argc, char* const argv[]) {
  const auto locale = LocaleFromArgs(argc, argv);
  return locale.has_value() ? *locale : SystemLanguageFromEnvironment();
}
} // namespace gba
