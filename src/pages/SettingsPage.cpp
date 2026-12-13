#include "SettingsPage.hpp"

#include "Components/Dropdown.hpp"
#include "Components/PrimaryButton.hpp"
#include "Components/SectionLabel.hpp"
#include "Config.hpp"
#include "Logger.hpp"

#include <array>
#include <exception>
#include <string_view>
#include <utility>

namespace gba::pages {
PageAction DrawSettingsPage(UI& ui, Localization& strings, AppConfig& config,
                            const std::string& configPath, const std::string& localeDirectory,
                            std::string_view appVersion, float scale, bool& themeDropdownOpen,
                            bool& localeDropdownOpen) {
  const float textScale = scale * config.uiTheme.textScale;
  ui.Text(strings.Text("settings.heading"), 48.0F * scale, 2.1F * textScale, config.uiTheme.text);
  components::SectionLabel(ui, strings.Text("settings.theme"), scale, config.uiTheme);

  struct ThemeOption {
    const char* key;
    const char* id;
    UIColorTheme colorTheme;
  };
  constexpr std::array<ThemeOption, 3> themeOptions{
      {{"settings.theme_material", "MATERIAL", UIColorTheme::Material},
       {"settings.theme_catppuccin", "CATPPUCCIN", UIColorTheme::CatppuccinMocha},
       {"settings.theme_matrix", "MATRIX", UIColorTheme::Matrix}}};
  std::array<std::string_view, themeOptions.size()> themeLabels{};
  std::size_t selectedTheme = 0;
  for (std::size_t index = 0; index < themeOptions.size(); ++index) {
    themeLabels[index] = strings.Text(themeOptions[index].key);
    if (config.uiTheme.colorTheme == themeOptions[index].colorTheme)
      selectedTheme = index;
  }
  const bool themeWasOpen = themeDropdownOpen;
  if (components::Dropdown(ui, themeLabels, selectedTheme, themeDropdownOpen,
                           config.uiTheme.buttonHeight, config.uiTheme)) {
    const auto& option = themeOptions[selectedTheme];
    try {
      auto updatedConfig = config;
      SetColorTheme(updatedConfig.uiTheme, option.colorTheme);
      SaveConfig(configPath, updatedConfig);
      config = std::move(updatedConfig);
      GBA_LOG_INFO("UI color theme changed to %s", option.id);
    } catch (const std::exception& error) {
      GBA_LOG_ERROR("Could not save theme %s: %s", option.id, error.what());
    }
  }
  if (themeDropdownOpen && !themeWasOpen)
    localeDropdownOpen = false;

  components::SectionLabel(ui, strings.Text("settings.locale"), scale, config.uiTheme);
  constexpr std::array<std::pair<const char*, const char*>, 2> locales{
      {{"settings.locale_en", "en"}, {"settings.locale_es", "es"}}};
  std::array<std::string_view, locales.size()> localeLabels{};
  std::size_t selectedLocale = strings.Language() == locales[1].second ? 1 : 0;
  for (std::size_t index = 0; index < locales.size(); ++index)
    localeLabels[index] = strings.Text(locales[index].first);
  const bool localeWasOpen = localeDropdownOpen;
  if (components::Dropdown(ui, localeLabels, selectedLocale, localeDropdownOpen,
                           config.uiTheme.buttonHeight, config.uiTheme)) {
    const auto& option = locales[selectedLocale];
    try {
      auto updatedLocalization = LoadLocalization(option.second, localeDirectory);
      auto updatedConfig = config;
      updatedConfig.locale = option.second;
      SaveConfig(configPath, updatedConfig);
      strings = std::move(updatedLocalization);
      config = std::move(updatedConfig);
      GBA_LOG_INFO("Locale changed to %s", option.second);
    } catch (const std::exception& error) {
      GBA_LOG_ERROR("Could not save locale %s: %s", option.second, error.what());
    }
  }
  if (localeDropdownOpen && !localeWasOpen)
    themeDropdownOpen = false;
  ui.Text(strings.Text("settings.session_note"), 32.0F * scale, 1.0F * textScale,
          config.uiTheme.mutedText);
  const std::string versionLabel =
      std::string(strings.Text("app.version")) + " " + std::string(appVersion);
  ui.Text(versionLabel, 28.0F * scale, 1.0F * textScale, config.uiTheme.mutedText);
  if (components::PrimaryButton(ui, strings.Text("nav.library"), config.uiTheme.buttonHeight,
                                config.uiTheme))
    return PageAction::Library;
  return PageAction::None;
}
} // namespace gba::pages
