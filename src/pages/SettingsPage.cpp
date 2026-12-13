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

namespace gba::pages
{
PageAction DrawSettingsPage(UI& ui, Localization& strings, AppConfig& config,
                            const memory::String& configPath, const memory::String& localeDirectory,
                            std::string_view appVersion, float scale, const UITheme& theme,
                            bool& themeDropdownOpen, bool& localeDropdownOpen,
                            bool& verticalSyncDropdownOpen)
{
    const float textScale = scale * theme.textScale;
    ui.Text(strings.Text("settings.heading"), theme.settingsHeadingWidth * scale,
            theme.settingsHeadingTextScale * textScale, theme.text);
    components::SectionLabel(ui, strings.Text("settings.theme"), scale, theme);

    struct ThemeOption
    {
        const char* key;
        const char* id;
        UIColorTheme colorTheme;
    };
    constexpr std::array<ThemeOption, 4> themeOptions{
        {{"settings.theme_light", "LIGHT", UIColorTheme::Light},
         {"settings.theme_catppuccin", "CATPPUCCIN", UIColorTheme::CatppuccinMocha},
         {"settings.theme_matrix", "MATRIX", UIColorTheme::Matrix},
         {"settings.theme_nightly", "NIGHTLY", UIColorTheme::Nightly}}};
    std::array<std::string_view, themeOptions.size()> themeLabels{};
    std::size_t selectedTheme = 0;
    for (std::size_t index = 0; index < themeOptions.size(); ++index)
    {
        themeLabels[index] = strings.Text(themeOptions[index].key);
        if (config.uiTheme.colorTheme == themeOptions[index].colorTheme)
        {
            selectedTheme = index;
        }
    }
    const bool themeWasOpen = themeDropdownOpen;
    if (components::Dropdown(ui, themeLabels, selectedTheme, themeDropdownOpen, theme))
    {
        const auto& option = themeOptions[selectedTheme];
        try
        {
            auto updatedConfig = config;
            SetColorTheme(updatedConfig.uiTheme, option.colorTheme);
            SaveConfig(configPath, updatedConfig);
            config = std::move(updatedConfig);
            GBA_LOG_INFO("UI color theme changed to %s", option.id);
        }
        catch (const std::exception& error)
        {
            GBA_LOG_ERROR("Could not save theme %s: %s", option.id, error.what());
        }
    }
    if (themeDropdownOpen && !themeWasOpen)
    {
        localeDropdownOpen = false;
        verticalSyncDropdownOpen = false;
    }

    components::SectionLabel(ui, strings.Text("settings.locale"), scale, theme);
    constexpr std::array<std::pair<const char*, const char*>, 2> locales{
        {{"settings.locale_en", "en"}, {"settings.locale_es", "es"}}};
    std::array<std::string_view, locales.size()> localeLabels{};
    std::size_t selectedLocale = strings.Language() == locales[1].second ? 1 : 0;
    for (std::size_t index = 0; index < locales.size(); ++index)
    {
        localeLabels[index] = strings.Text(locales[index].first);
    }
    const bool localeWasOpen = localeDropdownOpen;
    if (components::Dropdown(ui, localeLabels, selectedLocale, localeDropdownOpen, theme))
    {
        const auto& option = locales[selectedLocale];
        try
        {
            auto updatedLocalization = LoadLocalization(option.second, localeDirectory);
            auto updatedConfig = config;
            updatedConfig.locale = option.second;
            SaveConfig(configPath, updatedConfig);
            strings = std::move(updatedLocalization);
            config = std::move(updatedConfig);
            GBA_LOG_INFO("Locale changed to %s", option.second);
        }
        catch (const std::exception& error)
        {
            GBA_LOG_ERROR("Could not save locale %s: %s", option.second, error.what());
        }
    }
    if (localeDropdownOpen && !localeWasOpen)
    {
        themeDropdownOpen = false;
        verticalSyncDropdownOpen = false;
    }

    components::SectionLabel(ui, strings.Text("settings.vsync"), scale, theme);
    constexpr std::array<std::pair<const char*, bool>, 2> verticalSyncOptions{
        {{"settings.vsync_on", true}, {"settings.vsync_off", false}}};
    std::array<std::string_view, verticalSyncOptions.size()> verticalSyncLabels{};
    std::size_t selectedVerticalSync = config.verticalSync ? 0U : 1U;
    for (std::size_t index = 0; index < verticalSyncOptions.size(); ++index)
    {
        verticalSyncLabels[index] = strings.Text(verticalSyncOptions[index].first);
    }
    const bool verticalSyncWasOpen = verticalSyncDropdownOpen;
    if (components::Dropdown(ui, verticalSyncLabels, selectedVerticalSync,
                             verticalSyncDropdownOpen, theme))
    {
        const auto& option = verticalSyncOptions[selectedVerticalSync];
        try
        {
            auto updatedConfig = config;
            updatedConfig.verticalSync = option.second;
            SaveConfig(configPath, updatedConfig);
            config = std::move(updatedConfig);
            GBA_LOG_INFO("Vertical sync changed to %s", option.second ? "on" : "off");
        }
        catch (const std::exception& error)
        {
            GBA_LOG_ERROR("Could not save vertical sync setting: %s", error.what());
        }
    }
    if (verticalSyncDropdownOpen && !verticalSyncWasOpen)
    {
        themeDropdownOpen = false;
        localeDropdownOpen = false;
    }
    ui.Text(strings.Text("settings.session_note"), theme.settingsNoteWidth * scale, textScale,
            theme.mutedText);
    const memory::String versionLabel =
        memory::String(strings.Text("app.version")) + " " + memory::String(appVersion);
    ui.Text(versionLabel, theme.versionLabelWidth * scale, textScale, theme.mutedText);
    if (components::PrimaryButton(ui, strings.Text("nav.library"), theme))
    {
        return PageAction::Library;
    }
    return PageAction::None;
}
} // namespace gba::pages
