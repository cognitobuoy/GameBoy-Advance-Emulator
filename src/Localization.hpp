#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>

namespace gba {
class Localization {
public:
  std::string_view Text(const std::string& key) const;
  const std::string& Language() const {
    return language_;
  }

private:
  friend Localization LoadLocalization(const std::string&, const std::string&);
  std::string language_{"en"};
  std::unordered_map<std::string, std::string> strings_;
};

Localization LoadLocalization(const std::string& language, const std::string& directory);
std::optional<std::string> LocaleFromArgs(int argc, char* const argv[]);
std::string SystemLanguageFromEnvironment();
std::string SelectedLanguageFromArgs(int argc, char* const argv[]);
} // namespace gba
