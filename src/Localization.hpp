#pragma once

#include "MemoryArena.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>

namespace gba
{
class Localization
{
  public:
    std::string_view Text(std::string_view key) const;
    const memory::String& Language() const
    {
        return language_;
    }

  private:
    friend Localization LoadLocalization(const memory::String&, const memory::String&);
    memory::String language_{"en"};
    memory::UnorderedMap<memory::String, memory::String, memory::StringHash,
                         memory::StringEqual>
        strings_;
};

Localization LoadLocalization(const memory::String& language, const memory::String& directory);
std::optional<memory::String> LocaleFromArgs(int argc, char* const argv[]);
memory::String SystemLanguageFromEnvironment();
memory::String SelectedLanguageFromArgs(int argc, char* const argv[]);
} // namespace gba
