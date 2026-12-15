#include "SettingsPage.hpp"

#include "Components/Dropdown.hpp"
#include "Components/PrimaryButton.hpp"
#include "Components/SectionLabel.hpp"
#include "Config.hpp"
#include "Logger.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <exception>
#include <string_view>
#include <utility>

namespace gba::pages
{
PageAction DrawSettingsPage(UI& ui, Localization& strings, AppConfig& config,
                            const memory::String& configPath, const memory::String& localeDirectory,
                            std::string_view appVersion, float scale, const UITheme& theme,
                            bool& themeDropdownOpen, bool& localeDropdownOpen,
                            bool& verticalSyncDropdownOpen, SettingsPathField& editingPathField,
                            memory::String& pathEditBuffer, float& settingsScrollOffset)
{
    const float textScale = scale * theme.textScale;
    ui.Text(strings.Text("settings.heading"), theme.settingsHeadingWidth * scale,
            theme.settingsHeadingTextScale * textScale, theme.text);

    const float scrollHeight = std::max(220.0F, (theme.baseWindowHeight - 340.0F) * scale);
    [[maybe_unused]] const float settingsContentStartY =
        ui.BeginScrollArea(scrollHeight, 1300.0F * scale, settingsScrollOffset);
    const auto pathLabel = [&pathEditBuffer](bool editing, const memory::String& value)
    {
        constexpr std::size_t visiblePathCharacters = 56U;
        memory::String label = editing ? "> " : "";
        if (value.size() > visiblePathCharacters)
        {
            label += "...";
            label += value.substr(value.size() - visiblePathCharacters);
        }
        else
        {
            label += value;
        }
        if (editing)
        {
            label = "> " + pathEditBuffer;
            if (label.size() > visiblePathCharacters)
            {
                label = "> ..." + pathEditBuffer.substr(pathEditBuffer.size() - 52U);
            }
        }
        return label;
    };
    components::SectionLabel(ui, strings.Text("settings.rom_directory"), scale, theme);
    const auto romDirectoryLabel =
        pathLabel(editingPathField == SettingsPathField::RomDirectory, config.romDirectory);
    if (ui.FlexButton(romDirectoryLabel, 0.0F, theme.controlHeight, 0.0F, theme.card, theme.text))
    {
        editingPathField = SettingsPathField::RomDirectory;
        pathEditBuffer = config.romDirectory;
    }
    components::SectionLabel(ui, strings.Text("settings.save_directory"), scale, theme);
    const auto saveDirectoryLabel = pathLabel(
        editingPathField == SettingsPathField::SaveDataDirectory, config.saveDataDirectory);
    if (ui.FlexButton(saveDirectoryLabel, 0.0F, theme.controlHeight, 0.0F, theme.card, theme.text))
    {
        editingPathField = SettingsPathField::SaveDataDirectory;
        pathEditBuffer = config.saveDataDirectory;
    }
    ui.Text(strings.Text("settings.path_hint"), theme.settingsNoteWidth * scale, textScale,
            theme.mutedText);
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
    if (components::Dropdown(ui, verticalSyncLabels, selectedVerticalSync, verticalSyncDropdownOpen,
                             theme))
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

    components::SectionLabel(ui, strings.Text("settings.layout"), scale, theme);
    struct LayoutOption
    {
        const char* label;
        float UITheme::* value;
        float step;
        float maximum;
    };
    constexpr std::array<LayoutOption, 10U> layoutOptions{{
        {"settings.component_scale", &UITheme::componentScale, 0.1F, 3.0F},
        {"settings.text_scale", &UITheme::textScale, 0.1F, 3.0F},
        {"settings.component_spacing", &UITheme::componentSpacing, 1.0F, 64.0F},
        {"settings.component_padding", &UITheme::componentPadding, 1.0F, 64.0F},
        {"settings.margin", &UITheme::margin, 1.0F, 64.0F},
        {"settings.radius", &UITheme::radius, 1.0F, 64.0F},
        {"settings.border_width", &UITheme::borderWidth, 0.25F, 8.0F},
        {"settings.button_height", &UITheme::controlHeight, 1.0F, 120.0F},
        {"settings.button_radius", &UITheme::buttonRadius, 1.0F, 64.0F},
        {"settings.hover_brightness", &UITheme::hoverBrightness, 0.01F, 1.0F},
    }};
    for (const auto& option : layoutOptions)
    {
        auto& value = config.uiTheme.*(option.value);
        std::array<char, 32U> formattedValue{};
        const auto formatted =
            std::to_chars(formattedValue.data(), formattedValue.data() + formattedValue.size(),
                          value, std::chars_format::fixed, 2);
        const auto label = memory::String(strings.Text(option.label)) + " " +
                           memory::String(formattedValue.data(), formatted.ptr);
        ui.BeginFlexContainer(FlexDirection::Row, 0.0F, theme.controlHeight,
                              theme.componentSpacing * 0.25F, 0.0F, {0, 0, 0, 0}, 0.0F);
        [[maybe_unused]] const bool labelClicked =
            ui.FlexButton(label, 0.0F, theme.controlHeight, 1.0F, theme.card, theme.text);
        const bool decrease = ui.FlexButton("-", theme.controlHeight, theme.controlHeight, 0.0F,
                                            theme.card, theme.text);
        const bool increase = ui.FlexButton("+", theme.controlHeight, theme.controlHeight, 0.0F,
                                            theme.card, theme.text);
        ui.EndContainer();
        if (decrease || increase)
        {
            const float delta = decrease ? -option.step : option.step;
            auto updatedConfig = config;
            auto& updatedValue = updatedConfig.uiTheme.*(option.value);
            updatedValue = std::clamp(value + delta, 0.0F, option.maximum);
            try
            {
                SaveConfig(configPath, updatedConfig);
                config = std::move(updatedConfig);
            }
            catch (const std::exception& error)
            {
                GBA_LOG_ERROR("Could not save UI setting %s: %s", option.label, error.what());
            }
        }
    }
    if ((editingPathField != SettingsPathField::None) &&
        (themeDropdownOpen || localeDropdownOpen || verticalSyncDropdownOpen))
    {
        themeDropdownOpen = false;
        localeDropdownOpen = false;
        verticalSyncDropdownOpen = false;
    }
    ui.EndContainer();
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
