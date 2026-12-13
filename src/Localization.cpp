#include "Localization.hpp"
#include "Environment.hpp"

#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string_view>

namespace gba
{
namespace
{
void LoadFile(const std::filesystem::path& path,
              memory::UnorderedMap<memory::String, memory::String, memory::StringHash,
                                   memory::StringEqual>& strings,
              bool required)
{
    std::ifstream input(path);
    if (!input)
    {
        if (required)
        {
            throw std::runtime_error("Could not open locale file: " + path.string());
        }
        return;
    }
    memory::String line;
    std::size_t lineNumber = 0;
    while (std::getline(input, line))
    {
        ++lineNumber;
        const auto first = line.find_first_not_of(" \t\r");
        if (first == memory::String::npos || line[first] == '#' || line[first] == ';')
        {
            continue;
        }
        const auto equals = line.find('=', first);
        if (equals == memory::String::npos)
        {
            throw std::runtime_error("Expected key=value in " + path.string() + ":" +
                                     std::to_string(lineNumber));
        }
        const auto keyEnd =
            equals > first ? line.find_last_not_of(" \t\r", equals - 1) : memory::String::npos;
        const auto valueStart = line.find_first_not_of(" \t", equals + 1);
        if (keyEnd == memory::String::npos || valueStart == memory::String::npos)
        {
            throw std::runtime_error("Empty localization key or value in " + path.string());
        }
        const auto valueEnd = line.find_last_not_of(" \t\r");
        strings[line.substr(first, keyEnd - first + 1)] =
            line.substr(valueStart, valueEnd - valueStart + 1);
    }
}
} // namespace

std::string_view Localization::Text(std::string_view key) const
{
    const auto found = strings_.find(key);
    return found == strings_.end() ? std::string_view(key) : std::string_view(found->second);
}

Localization LoadLocalization(const memory::String& language, const memory::String& directory)
{
    if (language.empty() ||
        language.find_first_not_of(
            "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") !=
            memory::String::npos)
    {
        throw std::runtime_error(("Invalid locale name: " + language).c_str());
    }
    Localization localization;
    const auto base = std::filesystem::path(directory);
    LoadFile(base / "en.lang", localization.strings_, true);
    if (language != "en")
    {
        LoadFile(base / (language + ".lang"), localization.strings_, true);
    }
    localization.language_ = language;
    return localization;
}

std::optional<memory::String> LocaleFromArgs(int argc, char* const argv[])
{
    for (int index = 1; index < argc; ++index)
    {
        const std::string_view argument(argv[index]);
        constexpr std::string_view prefix = "--locale=";
        if (argument.starts_with(prefix))
        {
            return memory::String(argument.substr(prefix.size()));
        }
        if (argument == "--locale")
        {
            if (index + 1 >= argc)
            {
                throw std::runtime_error("--locale requires a language code");
            }
            return argv[index + 1];
        }
    }
    return std::nullopt;
}

memory::String SystemLanguageFromEnvironment()
{
    const auto environmentLocale = detail::ReadEnvironmentVariable("LANG");
    if (environmentLocale.has_value() && !environmentLocale->empty())
    {
        memory::String language = *environmentLocale;
        const auto separator = language.find_first_of("_.@");
        if (separator != memory::String::npos)
        {
            language.resize(separator);
        }
        if (language.size() >= 2)
        {
            language.resize(2);
        }
        if (language == "C" || language == "c" || language == "PO" || language == "po")
        {
            return "en";
        }
        if (!language.empty())
        {
            return language;
        }
    }
    return "en";
}

memory::String SelectedLanguageFromArgs(int argc, char* const argv[])
{
    const auto locale = LocaleFromArgs(argc, argv);
    return locale.has_value() ? *locale : SystemLanguageFromEnvironment();
}
} // namespace gba
