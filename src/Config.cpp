#include "Config.hpp"

#include "Environment.hpp"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace gba {
namespace {
std::string_view Trim(std::string_view value) {
  while (!value.empty() && (value.front() == ' ' || value.front() == '\t' || value.front() == '\r'))
    value.remove_prefix(1);
  while (!value.empty() && (value.back() == ' ' || value.back() == '\t' || value.back() == '\r'))
    value.remove_suffix(1);
  return value;
}

bool IsValidLocale(std::string_view locale) {
  return !locale.empty() &&
         locale.find_first_not_of(
             "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") ==
             std::string_view::npos;
}

float ParseFloat(std::string_view value, std::size_t line) {
  std::string text(value);
  std::size_t consumed = 0;
  float result = 0.0F;
  try {
    result = std::stof(text, &consumed);
  } catch (const std::invalid_argument&) {
    throw std::runtime_error("Invalid number on config line " + std::to_string(line));
  } catch (const std::out_of_range&) {
    throw std::runtime_error("Invalid number on config line " + std::to_string(line));
  }
  if (consumed != text.size() || !std::isfinite(result))
    throw std::runtime_error("Invalid number on config line " + std::to_string(line));
  return result;
}

UIColorTheme ParseColorTheme(std::string_view value, std::size_t line) {
  if (value == "material")
    return UIColorTheme::Material;
  if (value == "catppuccin_mocha")
    return UIColorTheme::CatppuccinMocha;
  if (value == "matrix")
    return UIColorTheme::Matrix;
  throw std::runtime_error("Unknown color theme on config line " + std::to_string(line));
}

std::string_view ColorThemeName(UIColorTheme colorTheme) {
  switch (colorTheme) {
  case UIColorTheme::Material:
    return "material";
  case UIColorTheme::CatppuccinMocha:
    return "catppuccin_mocha";
  case UIColorTheme::Matrix:
    return "matrix";
  }
  throw std::runtime_error("Cannot save an unknown color theme");
}

constexpr Color FromRgb(unsigned int rgb) {
  constexpr float channelScale = 1.0F / 255.0F;
  return {static_cast<float>((rgb >> 16U) & 0xffU) * channelScale,
          static_cast<float>((rgb >> 8U) & 0xffU) * channelScale,
          static_cast<float>(rgb & 0xffU) * channelScale, 1.0F};
}

void CheckNonnegative(float value, std::size_t line) {
  if (value < 0.0F)
    throw std::runtime_error("Config sizes must be nonnegative on line " + std::to_string(line));
}

void ValidateConfig(const AppConfig& config) {
  if (!IsValidLocale(config.locale))
    throw std::runtime_error("Cannot save an invalid locale: " + config.locale);
  const auto& theme = config.uiTheme;
  const float values[]{theme.componentScale,   theme.textScale,    theme.componentSpacing,
                       theme.componentPadding, theme.margin,       theme.radius,
                       theme.borderWidth,      theme.buttonHeight, theme.buttonRadius,
                       theme.hoverBrightness};
  for (const float value : values) {
    if (!std::isfinite(value) || value < 0.0F)
      throw std::runtime_error("Cannot save invalid UI configuration values");
  }
}

std::optional<std::string> ExplicitConfigPath(int argc, const char* const argv[]) {
  std::optional<std::string> path;
  for (int index = 1; index < argc; ++index) {
    const std::string_view argument(argv[index]);
    constexpr std::string_view configPrefix = "--config=";
    if (argument.starts_with("--ui-config=") || argument == "--ui-config")
      throw std::runtime_error("Unknown argument: " + std::string(argument));
    if (argument.starts_with(configPrefix)) {
      if (argument.size() == configPrefix.size())
        throw std::runtime_error("--config requires a file path");
      if (path.has_value())
        throw std::runtime_error("Multiple config file paths were specified");
      path = std::string(argument.substr(configPrefix.size()));
    } else if (argument == "--config") {
      if (index + 1 >= argc || argv[index + 1][0] == '\0')
        throw std::runtime_error(std::string(argument) + " requires a file path");
      if (path.has_value())
        throw std::runtime_error("Multiple config file paths were specified");
      path = argv[++index];
    }
  }
  return path;
}
} // namespace

void SetColorTheme(UITheme& theme, UIColorTheme colorTheme) {
  theme.colorTheme = colorTheme;
  switch (colorTheme) {
  case UIColorTheme::Material:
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
    break;
  }
}

AppConfig ParseConfig(std::istream& input, AppConfig config) {
  std::string storage;
  std::size_t lineNumber = 0;
  while (std::getline(input, storage)) {
    ++lineNumber;
    auto line = Trim(storage);
    if (line.empty() || line.front() == '#' || line.front() == ';')
      continue;
    const auto equals = line.find('=');
    if (equals == std::string_view::npos)
      throw std::runtime_error("Expected key=value on config line " + std::to_string(lineNumber));
    const auto key = Trim(line.substr(0, equals));
    const auto value = Trim(line.substr(equals + 1));
    if (key.empty() || value.empty())
      throw std::runtime_error("Empty key or value on config line " + std::to_string(lineNumber));

    auto& theme = config.uiTheme;
    if (key == "locale") {
      if (!IsValidLocale(value))
        throw std::runtime_error("Invalid locale on config line " + std::to_string(lineNumber));
      config.locale = value;
    } else if (key == "color_theme")
      SetColorTheme(theme, ParseColorTheme(value, lineNumber));
    else if (key == "component_scale")
      theme.componentScale = ParseFloat(value, lineNumber);
    else if (key == "text_scale")
      theme.textScale = ParseFloat(value, lineNumber);
    else if (key == "component_spacing")
      theme.componentSpacing = ParseFloat(value, lineNumber);
    else if (key == "component_padding")
      theme.componentPadding = ParseFloat(value, lineNumber);
    else if (key == "margin")
      theme.margin = ParseFloat(value, lineNumber);
    else if (key == "radius")
      theme.radius = ParseFloat(value, lineNumber);
    else if (key == "border_width")
      theme.borderWidth = ParseFloat(value, lineNumber);
    else if (key == "button_height")
      theme.buttonHeight = ParseFloat(value, lineNumber);
    else if (key == "button_radius")
      theme.buttonRadius = ParseFloat(value, lineNumber);
    else if (key == "hover_brightness")
      theme.hoverBrightness = ParseFloat(value, lineNumber);
    else
      throw std::runtime_error("Unknown config key on line " + std::to_string(lineNumber));

    if (key == "component_scale" || key == "text_scale" || key == "component_spacing" ||
        key == "component_padding" || key == "margin" || key == "radius" || key == "border_width" ||
        key == "button_height" || key == "button_radius" || key == "hover_brightness")
      CheckNonnegative(ParseFloat(value, lineNumber), lineNumber);
  }
  if (input.bad())
    throw std::runtime_error("Error while reading config");
  return config;
}

AppConfig LoadConfig(const std::string& path, AppConfig base) {
  std::ifstream file(path);
  if (!file)
    throw std::runtime_error("Could not open config: " + path);
  return ParseConfig(file, std::move(base));
}

void SaveConfig(const std::string& path, const AppConfig& config) {
  ValidateConfig(config);
  const std::filesystem::path filePath(path);
  if (filePath.has_parent_path())
    std::filesystem::create_directories(filePath.parent_path());
  std::ofstream file(filePath, std::ios::trunc);
  if (!file)
    throw std::runtime_error("Could not write config: " + path);
  const auto& theme = config.uiTheme;
  file << "# Game Boy Advance Emulator configuration\n"
       << std::setprecision(std::numeric_limits<float>::max_digits10)
       << "locale = " << config.locale << "\n"
       << "color_theme = " << ColorThemeName(theme.colorTheme) << "\n"
       << "component_scale = " << theme.componentScale << "\n"
       << "text_scale = " << theme.textScale << "\n"
       << "component_spacing = " << theme.componentSpacing << "\n"
       << "component_padding = " << theme.componentPadding << "\n"
       << "margin = " << theme.margin << "\n"
       << "radius = " << theme.radius << "\n"
       << "border_width = " << theme.borderWidth << "\n"
       << "button_height = " << theme.buttonHeight << "\n"
       << "button_radius = " << theme.buttonRadius << "\n"
       << "hover_brightness = " << theme.hoverBrightness << "\n";
  file.flush();
  if (!file)
    throw std::runtime_error("Could not finish writing config: " + path);
}

std::string UserConfigDirectory() {
#if defined(_WIN32)
  const auto appData = detail::ReadEnvironmentVariable("APPDATA");
  if (appData.has_value() && !appData->empty())
    return (std::filesystem::path(*appData) / "gameboy-advance-emulator").string();
  const auto userProfile = detail::ReadEnvironmentVariable("USERPROFILE");
  if (userProfile.has_value() && !userProfile->empty())
    return (std::filesystem::path(*userProfile) / "AppData" / "Roaming" /
            "gameboy-advance-emulator")
        .string();
#else
  const auto xdgConfigHome = detail::ReadEnvironmentVariable("XDG_CONFIG_HOME");
  if (xdgConfigHome.has_value() && !xdgConfigHome->empty())
    return (std::filesystem::path(*xdgConfigHome) / "gameboy-advance-emulator").string();
  const auto home = detail::ReadEnvironmentVariable("HOME");
  if (home.has_value() && !home->empty())
    return (std::filesystem::path(*home) / ".config" / "gameboy-advance-emulator").string();
#endif
  throw std::runtime_error("Could not determine the user configuration directory");
}

std::string ResolveConfigFilePath(int argc, const char* const argv[],
                                  const std::string& configDirectory) {
  if (const auto explicitPath = ExplicitConfigPath(argc, argv); explicitPath.has_value())
    return *explicitPath;
  if (configDirectory.empty())
    throw std::runtime_error("The user configuration directory is empty");
  return (std::filesystem::path(configDirectory) / "config.conf").string();
}

LoadedConfig LoadConfigFromArgs(int argc, const char* const argv[],
                                const std::string& configDirectory, AppConfig base) {
  const auto explicitPath = ExplicitConfigPath(argc, argv);
  const auto path =
      explicitPath.has_value() ? *explicitPath : ResolveConfigFilePath(argc, argv, configDirectory);
  if (explicitPath.has_value())
    return {LoadConfig(path, std::move(base)), path};
  if (std::filesystem::exists(path))
    return {LoadConfig(path, std::move(base)), path};

  SaveConfig(path, base);
  return {std::move(base), path};
}

LoadedConfig LoadConfigFromArgs(int argc, const char* const argv[], AppConfig base) {
  if (const auto explicitPath = ExplicitConfigPath(argc, argv); explicitPath.has_value())
    return {LoadConfig(*explicitPath, std::move(base)), *explicitPath};
  return LoadConfigFromArgs(argc, argv, UserConfigDirectory(), std::move(base));
}
} // namespace gba
