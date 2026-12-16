#include "Config.hpp"

#include "Environment.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace gba
{
namespace
{
constexpr char userConfigDirectoryName[] = "GameBoy Advance Emulator";

[[nodiscard]] std::string_view Trim(std::string_view value)
{
    while (!value.empty() &&
           (value.front() == ' ' || value.front() == '\t' || value.front() == '\r'))
    {
        value.remove_prefix(1);
    }
    while (!value.empty() && (value.back() == ' ' || value.back() == '\t' || value.back() == '\r'))
    {
        value.remove_suffix(1);
    }
    return value;
}

[[nodiscard]] bool IsValidLocale(std::string_view locale)
{
    return !locale.empty() &&
           locale.find_first_not_of(
               "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") ==
               std::string_view::npos;
}

// Layout keys written by earlier versions. Layout now comes from the theme, so these are
// accepted and ignored to keep old config files loading.
constexpr std::array<std::string_view, 10> retiredLayoutKeys{
    "component_scale", "text_scale",      "component_spacing", "component_padding",
    "margin",          "radius",          "border_width",      "button_height",
    "button_radius",   "hover_brightness"};

[[nodiscard]] float ParseFontScale(std::string_view value, std::size_t line)
{
    float scale = 0.0F;
    const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), scale);
    if (error != std::errc{} || end != value.data() + value.size() || !std::isfinite(scale) ||
        scale < minimumTextScale || scale > maximumTextScale)
    {
        throw std::runtime_error("Font scale must be a number from 0.75 to 2 on config line " +
                                 std::to_string(line));
    }
    return scale;
}

[[nodiscard]] memory::String FormatFontScale(float scale)
{
    std::array<char, 32> text{};
    const auto [end, error] = std::to_chars(text.data(), text.data() + text.size(), scale);
    return error == std::errc{} ? memory::String(text.data(), end) : memory::String("1");
}

[[nodiscard]] UIColorTheme ParseColorTheme(std::string_view value, std::size_t line)
{
    if (value == "light" || value == "material")
    {
        return UIColorTheme::Light;
    }
    if (value == "catppuccin_mocha")
    {
        return UIColorTheme::CatppuccinMocha;
    }
    if (value == "matrix")
    {
        return UIColorTheme::Matrix;
    }
    if (value == "nightly")
    {
        return UIColorTheme::Nightly;
    }
    if (value == "xbox")
    {
        return UIColorTheme::Xbox;
    }
    throw std::runtime_error("Unknown color theme on config line " + std::to_string(line));
}

[[nodiscard]] std::string_view ColorThemeName(UIColorTheme colorTheme)
{
    switch (colorTheme)
    {
    case UIColorTheme::Light:
        return "light";
    case UIColorTheme::CatppuccinMocha:
        return "catppuccin_mocha";
    case UIColorTheme::Matrix:
        return "matrix";
    case UIColorTheme::Nightly:
        return "nightly";
    case UIColorTheme::Xbox:
        return "xbox";
    }
    throw std::runtime_error("Cannot save an unknown color theme");
}

[[nodiscard]] memory::String ToMemoryString(const std::filesystem::path& path)
{
    const auto nativePath = path.string();
    return {nativePath.begin(), nativePath.end()};
}

[[nodiscard]] constexpr Color FromRgb(unsigned int rgb)
{
    constexpr float channelScale = 1.0F / 255.0F;
    return {static_cast<float>((rgb >> 16U) & 0xffU) * channelScale,
            static_cast<float>((rgb >> 8U) & 0xffU) * channelScale,
            static_cast<float>(rgb & 0xffU) * channelScale, 1.0F};
}

void ValidateConfig(const AppConfig& config)
{
    if (!IsValidLocale(config.locale))
    {
        throw std::runtime_error(("Cannot save an invalid locale: " + config.locale).c_str());
    }
    if (!(config.uiTheme.textScale >= minimumTextScale &&
          config.uiTheme.textScale <= maximumTextScale))
    {
        throw std::runtime_error("Cannot save a font scale outside 0.75 to 2");
    }
    if (config.romDirectory.empty() || config.saveDataDirectory.empty())
    {
        throw std::runtime_error("Cannot save empty ROM or save-data directories");
    }
    for (const KeyCode key : config.controls.keys)
    {
        if (!IsBindableKey(key))
        {
            throw std::runtime_error("Cannot save a control bound to an unusable key");
        }
    }
    for (const GamepadButton button : config.gamepadControls.buttons)
    {
        if (!IsBindableGamepadButton(button))
        {
            throw std::runtime_error("Cannot save a control bound to a reserved controller button");
        }
    }
}

[[nodiscard]] bool ParseOnOff(std::string_view value, std::string_view what, std::size_t line)
{
    if (value == "on")
    {
        return true;
    }
    if (value == "off")
    {
        return false;
    }
    throw std::runtime_error(std::string(what) + " must be 'on' or 'off' on config line " +
                             std::to_string(line));
}

[[nodiscard]] std::optional<memory::String> ExplicitConfigPath(int argc, const char* const argv[])
{
    std::optional<memory::String> path;
    for (int index = 1; index < argc; ++index)
    {
        const std::string_view argument(argv[index]);
        constexpr std::string_view configPrefix = "--config=";
        if (argument.starts_with("--ui-config=") || argument == "--ui-config")
        {
            throw std::runtime_error(("Unknown argument: " + memory::String(argument)).c_str());
        }
        if (argument.starts_with(configPrefix))
        {
            if (argument.size() == configPrefix.size())
            {
                throw std::runtime_error("--config requires a file path");
            }
            if (path.has_value())
            {
                throw std::runtime_error("Multiple config file paths were specified");
            }
            path = memory::String(argument.substr(configPrefix.size()));
        }
        else if (argument == "--config")
        {
            if (index + 1 >= argc || argv[index + 1][0] == '\0')
            {
                throw std::runtime_error(
                    (memory::String(argument) + " requires a file path").c_str());
            }
            if (path.has_value())
            {
                throw std::runtime_error("Multiple config file paths were specified");
            }
            path = argv[++index];
        }
    }
    return path;
}
} // namespace

void SetColorTheme(UITheme& theme, UIColorTheme colorTheme)
{
    theme.colorTheme = colorTheme;
    // Every theme shares one layout, so switching themes changes colors and never moves or
    // resizes anything. Only the hover step varies, since dark surfaces need a stronger one.
    theme.componentSpacing = defaultUITheme.componentSpacing;
    theme.componentPadding = defaultUITheme.componentPadding;
    theme.margin = defaultUITheme.margin;
    theme.radius = defaultUITheme.radius;
    theme.borderWidth = defaultUITheme.borderWidth;
    theme.controlHeight = defaultUITheme.controlHeight;
    theme.buttonRadius = defaultUITheme.buttonRadius;
    theme.hoverBrightness = defaultUITheme.hoverBrightness;
    switch (colorTheme)
    {
    case UIColorTheme::Light:
        theme.canvas = defaultUITheme.canvas;
        theme.panel = defaultUITheme.panel;
        theme.card = defaultUITheme.card;
        theme.cardSelected = defaultUITheme.cardSelected;
        theme.border = defaultUITheme.border;
        theme.borderSelected = defaultUITheme.borderSelected;
        theme.text = defaultUITheme.text;
        theme.mutedText = defaultUITheme.mutedText;
        theme.accent = defaultUITheme.accent;
        theme.accentText = defaultUITheme.accentText;
        break;
    case UIColorTheme::CatppuccinMocha:
        theme.canvas = FromRgb(0x1E1E2EU);
        theme.panel = FromRgb(0x181825U);
        theme.card = FromRgb(0x313244U);
        theme.cardSelected = FromRgb(0x45475AU);
        theme.border = FromRgb(0x6C7086U);
        theme.borderSelected = FromRgb(0xCBA6F7U);
        theme.text = FromRgb(0xCDD6F4U);
        theme.mutedText = FromRgb(0xA6ADC8U);
        theme.accent = FromRgb(0xA6E3A1U);
        theme.accentText = FromRgb(0x1E1E2EU);
        theme.hoverBrightness = 0.12F;
        break;
    case UIColorTheme::Matrix:
        theme.canvas = FromRgb(0x020804U);
        theme.panel = FromRgb(0x06140AU);
        theme.card = FromRgb(0x0A1B0EU);
        theme.cardSelected = FromRgb(0x0D2B14U);
        theme.border = FromRgb(0x174A20U);
        theme.borderSelected = FromRgb(0x39FF14U);
        theme.text = FromRgb(0xB7FFB0U);
        theme.mutedText = FromRgb(0x4F9B59U);
        theme.accent = FromRgb(0x1F9D3AU);
        theme.accentText = FromRgb(0xD5FFD0U);
        theme.hoverBrightness = 0.12F;
        break;
    case UIColorTheme::Nightly:
        theme.canvas = FromRgb(0x0D111BU);
        theme.panel = FromRgb(0x141B28U);
        theme.card = FromRgb(0x1B2638U);
        theme.cardSelected = FromRgb(0x263955U);
        theme.border = FromRgb(0x34445CU);
        theme.borderSelected = FromRgb(0x6CA9FFU);
        theme.text = FromRgb(0xE6EDF7U);
        theme.mutedText = FromRgb(0xA0AEC0U);
        theme.accent = FromRgb(0x4F8FEAU);
        theme.accentText = FromRgb(0xFFFFFFU);
        theme.hoverBrightness = 0.08F;
        break;
    case UIColorTheme::Xbox:
        // Console-dashboard look: near-black surfaces, white text, and the signature green.
        theme.canvas = FromRgb(0x0A0A0AU);
        theme.panel = FromRgb(0x141414U);
        theme.card = FromRgb(0x222222U);
        theme.cardSelected = FromRgb(0x1C3A1CU);
        theme.border = FromRgb(0x333333U);
        theme.borderSelected = FromRgb(0x5DC21EU);
        theme.text = FromRgb(0xF2F2F2U);
        theme.mutedText = FromRgb(0x9A9A9AU);
        theme.accent = FromRgb(0x107C10U);
        theme.accentText = FromRgb(0xFFFFFFU);
        theme.hoverBrightness = 0.10F;
        break;
    }
}

AppConfig ParseConfig(std::istream& input, AppConfig config)
{
    memory::String storage;
    std::size_t lineNumber = 0;
    while (std::getline(input, storage))
    {
        ++lineNumber;
        auto line = Trim(storage);
        if (line.empty() || line.front() == '#' || line.front() == ';')
        {
            continue;
        }
        const auto equals = line.find('=');
        if (equals == std::string_view::npos)
        {
            throw std::runtime_error("Expected key=value on config line " +
                                     std::to_string(lineNumber));
        }
        const auto key = Trim(line.substr(0, equals));
        const auto value = Trim(line.substr(equals + 1));
        if (key.empty() || value.empty())
        {
            throw std::runtime_error("Empty key or value on config line " +
                                     std::to_string(lineNumber));
        }

        auto& theme = config.uiTheme;
        if (key == "locale")
        {
            if (!IsValidLocale(value))
            {
                throw std::runtime_error("Invalid locale on config line " +
                                         std::to_string(lineNumber));
            }
            config.locale = value;
        }
        else if (key == "vsync")
        {
            if (value == "on")
            {
                config.verticalSync = true;
            }
            else if (value == "off")
            {
                config.verticalSync = false;
            }
            else
            {
                throw std::runtime_error("VSync must be 'on' or 'off' on config line " +
                                         std::to_string(lineNumber));
            }
        }
        else if (key == "animations")
        {
            if (value == "on")
            {
                config.animations = true;
            }
            else if (value == "off")
            {
                config.animations = false;
            }
            else
            {
                throw std::runtime_error("Animations must be 'on' or 'off' on config line " +
                                         std::to_string(lineNumber));
            }
        }
        else if (key == "rom_directory")
        {
            config.romDirectory = value;
        }
        else if (key == "save_data_directory")
        {
            config.saveDataDirectory = value;
        }
        else if (key == "color_theme")
        {
            SetColorTheme(theme, ParseColorTheme(value, lineNumber));
        }
        else if (key == "font_scale")
        {
            theme.textScale = ParseFontScale(value, lineNumber);
        }
        else if (const auto button = ButtonFromConfigKey(key); button.has_value())
        {
            const auto boundKey = ParseKeyName(value);
            if (!boundKey.has_value() || !IsBindableKey(*boundKey))
            {
                throw std::runtime_error("Unknown or reserved key name on config line " +
                                         std::to_string(lineNumber));
            }
            config.controls.keys[static_cast<std::size_t>(*button)] = *boundKey;
        }
        else if (const auto padButton = GbaButtonFromGamepadConfigKey(key); padButton.has_value())
        {
            const auto bound = ParseGamepadButtonName(value);
            if (!bound.has_value() || !IsBindableGamepadButton(*bound))
            {
                throw std::runtime_error("Unknown or reserved controller button on config line " +
                                         std::to_string(lineNumber));
            }
            config.gamepadControls.buttons[static_cast<std::size_t>(*padButton)] = *bound;
        }
        else if (key == "controller")
        {
            config.controllerEnabled = ParseOnOff(value, "Controller", lineNumber);
        }
        else if (key == "controller_stick_dpad")
        {
            config.stickMovesDpad = ParseOnOff(value, "Controller stick D-pad", lineNumber);
        }
        else if (key == "controller_style")
        {
            const auto style = ParseGamepadStyleName(value);
            if (!style.has_value())
            {
                throw std::runtime_error(
                    "Controller style must be 'auto', 'xbox', or 'playstation' on config line " +
                    std::to_string(lineNumber));
            }
            config.controllerStyle = *style;
        }
        else if (std::find(retiredLayoutKeys.begin(), retiredLayoutKeys.end(), key) ==
                 retiredLayoutKeys.end())
        {
            throw std::runtime_error("Unknown config key on line " + std::to_string(lineNumber));
        }
    }
    if (input.bad())
    {
        throw std::runtime_error("Error while reading config");
    }
    return config;
}

AppConfig LoadConfig(std::string_view path, AppConfig base)
{
    const std::filesystem::path filePath(path);
    std::ifstream file(filePath);
    if (!file)
    {
        throw std::runtime_error(memory::Concatenate("Could not open config: ", path).c_str());
    }
    return ParseConfig(file, std::move(base));
}

void SaveConfig(std::string_view path, const AppConfig& config)
{
    ValidateConfig(config);
    const std::filesystem::path filePath(path);
    if (filePath.has_parent_path())
    {
        std::filesystem::create_directories(filePath.parent_path());
    }
    std::ofstream file(filePath, std::ios::trunc);
    if (!file)
    {
        throw std::runtime_error(memory::Concatenate("Could not write config: ", path).c_str());
    }
    const auto& theme = config.uiTheme;
    file << "# Game Boy Advance Emulator configuration\n"
         << "locale = " << config.locale << "\n"
         << "rom_directory = " << config.romDirectory << "\n"
         << "save_data_directory = " << config.saveDataDirectory << "\n"
         << "vsync = " << (config.verticalSync ? "on" : "off") << "\n"
         << "animations = " << (config.animations ? "on" : "off") << "\n"
         << "color_theme = " << ColorThemeName(theme.colorTheme) << "\n"
         << "font_scale = " << FormatFontScale(theme.textScale) << "\n";
    for (std::size_t index = 0; index < gbaButtonCount; ++index)
    {
        const auto button = static_cast<GbaButton>(index);
        file << ButtonConfigKey(button) << " = " << KeyName(config.controls.Key(button)) << "\n";
    }
    file << "controller = " << (config.controllerEnabled ? "on" : "off") << "\n"
         << "controller_stick_dpad = " << (config.stickMovesDpad ? "on" : "off") << "\n"
         << "controller_style = " << GamepadStyleName(config.controllerStyle) << "\n";
    for (std::size_t index = 0; index < gbaButtonCount; ++index)
    {
        const auto button = static_cast<GbaButton>(index);
        file << GamepadConfigKey(button) << " = "
             << GamepadButtonName(config.gamepadControls.Button(button)) << "\n";
    }
    file.flush();
    if (!file)
    {
        throw std::runtime_error(
            memory::Concatenate("Could not finish writing config: ", path).c_str());
    }
}

memory::String UserConfigDirectory()
{
#if defined(_WIN32)
    const auto appData = detail::ReadEnvironmentVariable("APPDATA");
    if (appData.has_value() && !appData->empty())
    {
        return ToMemoryString(std::filesystem::path(*appData) / userConfigDirectoryName);
    }
    const auto userProfile = detail::ReadEnvironmentVariable("USERPROFILE");
    if (userProfile.has_value() && !userProfile->empty())
    {
        return ToMemoryString(std::filesystem::path(*userProfile) / "AppData" / "Roaming" /
                              userConfigDirectoryName);
    }
#else
    const auto xdgConfigHome = detail::ReadEnvironmentVariable("XDG_CONFIG_HOME");
    if (xdgConfigHome.has_value() && !xdgConfigHome->empty())
    {
        return ToMemoryString(std::filesystem::path(*xdgConfigHome) / userConfigDirectoryName);
    }
    const auto home = detail::ReadEnvironmentVariable("HOME");
    if (home.has_value() && !home->empty())
    {
        return ToMemoryString(std::filesystem::path(*home) / ".config" / userConfigDirectoryName);
    }
#endif
    throw std::runtime_error("Could not determine the user configuration directory");
}

memory::String DefaultSaveDataDirectory()
{
    const std::filesystem::path productDirectory(userConfigDirectoryName);
#if defined(_WIN32)
    const auto localAppData = detail::ReadEnvironmentVariable("LOCALAPPDATA");
    if (localAppData.has_value() && !localAppData->empty())
    {
        return ToMemoryString(std::filesystem::path(*localAppData) / productDirectory / "saves");
    }
    const auto userProfile = detail::ReadEnvironmentVariable("USERPROFILE");
    if (userProfile.has_value() && !userProfile->empty())
    {
        return ToMemoryString(std::filesystem::path(*userProfile) / "AppData" / "Local" /
                              productDirectory / "saves");
    }
#elif defined(__APPLE__)
    const auto home = detail::ReadEnvironmentVariable("HOME");
    if (home.has_value() && !home->empty())
    {
        return ToMemoryString(std::filesystem::path(*home) / "Library" / "Application Support" /
                              productDirectory / "saves");
    }
#else
    const auto xdgDataHome = detail::ReadEnvironmentVariable("XDG_DATA_HOME");
    if (xdgDataHome.has_value() && !xdgDataHome->empty())
    {
        return ToMemoryString(std::filesystem::path(*xdgDataHome) / "gameboy-advance-emulator" /
                              "saves");
    }
    const auto home = detail::ReadEnvironmentVariable("HOME");
    if (home.has_value() && !home->empty())
    {
        return ToMemoryString(std::filesystem::path(*home) / ".local" / "share" /
                              "gameboy-advance-emulator" / "saves");
    }
#endif
    return ToMemoryString(std::filesystem::temp_directory_path() / productDirectory / "saves");
}

memory::String DefaultThumbnailCacheDirectory()
{
    return ToMemoryString(std::filesystem::path(DefaultSaveDataDirectory()).parent_path() /
                          "thumbnails");
}

memory::String ResolveConfigFilePath(int argc, const char* const argv[],
                                     std::string_view configDirectory)
{
    if (const auto explicitPath = ExplicitConfigPath(argc, argv); explicitPath.has_value())
    {
        return *explicitPath;
    }
    if (configDirectory.empty())
    {
        throw std::runtime_error("The user configuration directory is empty");
    }
    return ToMemoryString(std::filesystem::path(configDirectory) / "config.conf");
}

LoadedConfig LoadConfigFromArgs(int argc, const char* const argv[],
                                std::string_view configDirectory, AppConfig base)
{
    const auto explicitPath = ExplicitConfigPath(argc, argv);
    const auto path = explicitPath.has_value() ? *explicitPath
                                               : ResolveConfigFilePath(argc, argv, configDirectory);
    if (explicitPath.has_value())
    {
        return {LoadConfig(path, std::move(base)), path};
    }
    if (std::filesystem::exists(path))
    {
        return {LoadConfig(path, std::move(base)), path};
    }

    SaveConfig(path, base);
    return {std::move(base), path};
}

LoadedConfig LoadConfigFromArgs(int argc, const char* const argv[], AppConfig base)
{
    if (const auto explicitPath = ExplicitConfigPath(argc, argv); explicitPath.has_value())
    {
        return {LoadConfig(*explicitPath, std::move(base)), *explicitPath};
    }
    return LoadConfigFromArgs(argc, argv, UserConfigDirectory(), std::move(base));
}
} // namespace gba
