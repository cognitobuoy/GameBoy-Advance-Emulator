#include "SettingsPage.hpp"

#include "Components/Dropdown.hpp"
#include "Components/RadioGroup.hpp"
#include "Components/ThemePicker.hpp"
#include "Config.hpp"
#include "Logger.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <exception>
#include <string_view>
#include <utility>

namespace gba::pages
{
namespace
{
// Saves a changed copy of the config and adopts it only once it has been written.
template <typename Change>
void ApplyConfigChange(AppConfig& config, const memory::String& configPath, const char* what,
                       Change&& change)
{
    try
    {
        auto updatedConfig = config;
        change(updatedConfig);
        SaveConfig(configPath, updatedConfig);
        config = std::move(updatedConfig);
    }
    catch (const std::exception& error)
    {
        GBA_LOG_ERROR("Could not save %s: %s", what, error.what());
    }
}

void SectionHeader(UI& ui, std::string_view label, float scale, const UITheme& theme)
{
    const float textScale = 1.25F * theme.textScale * scale;
    const Rect row = ui.Reserve(ui.ContainerRect().width, 22.0F * scale, {8.0F * scale, 0, 0, 0});
    auto& renderer = ui.Renderer();
    renderer.DrawRoundedQuad(row.x, row.y + (row.height - 14.0F * scale) * 0.5F, 4.0F * scale,
                             14.0F * scale, 2.0F * scale, theme.accent);
    const float textX = row.x + 12.0F * scale;
    renderer.DrawText(textX, row.y + (row.height - 7.0F * textScale) * 0.5F, textScale, label,
                      theme.text);
    const float lineX = textX + Renderer2D::MeasureText(label, textScale) + 12.0F * scale;
    if (lineX < row.x + row.width)
    {
        renderer.DrawQuad(lineX, row.y + row.height * 0.5F, row.x + row.width - lineX,
                          std::max(1.0F, scale), theme.border);
    }
}

void FieldLabel(UI& ui, std::string_view label, float scale, const UITheme& theme)
{
    ui.Text(label, 12.0F * scale * theme.textScale, theme.textScale * scale, theme.mutedText);
}

void PathField(UI& ui, const Localization& strings, const UITheme& theme, float scale,
               std::string_view id, SettingsPathField field, const memory::String& value,
               SettingsState& state)
{
    const bool editing = state.editingPathField == field;
    TextEdit display(4096);
    display.SetText(value);
    const float gap = theme.componentSpacing * 0.5F;
    ui.BeginFlexContainer(FlexDirection::Row, 0.0F, theme.controlHeight, gap, 0.0F, {0, 0, 0, 0},
                          0.0F);
    const auto saveLabel = strings.Text("settings.save_path");
    const float saveWidth =
        editing ? Renderer2D::MeasureText(saveLabel, 1.4F * theme.textScale) + 40.0F * scale : 0.0F;
    const float fieldWidth =
        editing ? std::max(0.0F, ui.ContainerRect().width - saveWidth - gap) : 0.0F;
    const auto event = ui.TextInput(id, editing ? state.pathEdit : display, {}, editing, fieldWidth,
                                    theme.controlHeight);
    if (editing)
    {
        if (ui.FlexButton(saveLabel, saveWidth, theme.controlHeight, 0.0F, theme.accent,
                          theme.accentText))
        {
            state.commitPathRequested = true;
        }
    }
    ui.EndContainer();
    if (event == TextInputEvent::Focus)
    {
        state.editingPathField = field;
        state.pathEdit.SetText(value);
        state.localeDropdownOpen = false;
    }
    else if (event == TextInputEvent::Blur && !state.commitPathRequested)
    {
        state.editingPathField = SettingsPathField::None;
    }
}
} // namespace

PageAction DrawSettingsPage(UI& ui, Localization& strings, AppConfig& config,
                            const memory::String& configPath, const memory::String& localeDirectory,
                            std::string_view appVersion, float scale, const UITheme& theme,
                            SettingsState& state)
{
    auto& renderer = ui.Renderer();
    const float textScale = scale * theme.textScale;
    PageAction action = PageAction::None;
    const Rect page = ui.ContainerRect();
    renderer.DrawGradient(page.x - theme.componentPadding, page.y - theme.componentPadding,
                          page.width + 2.0F * theme.componentPadding, 150.0F * scale, theme.radius,
                          animation::WithOpacity(theme.accent, 0.14F),
                          animation::WithOpacity(theme.accent, 0.0F));

    const float headerHeight = 52.0F * scale;
    ui.BeginFlexContainer(FlexDirection::Row, 0.0F, headerHeight, theme.componentSpacing, 0.0F,
                          {0, 0, 0, 0}, 0.0F);
    {
        const auto backLabel = strings.Text("nav.library");
        const float backWidth =
            Renderer2D::MeasureText(backLabel, 1.4F * theme.textScale) + 44.0F * scale;
        const Rect header = ui.ContainerRect();
        const Rect title = ui.Reserve(
            std::max(0.0F, header.width - backWidth - theme.componentSpacing), headerHeight);
        const float headingScale = theme.settingsHeadingTextScale * textScale;
        renderer.DrawText(title.x, title.y + 4.0F * scale, headingScale,
                          strings.Text("settings.heading"), theme.text);
        const float underlineY = title.y + 4.0F * scale + 7.0F * headingScale + 6.0F * scale;
        renderer.DrawRoundedQuad(title.x, underlineY, 40.0F * scale, 4.0F * scale, 2.0F * scale,
                                 theme.accent);
        renderer.DrawText(title.x + 50.0F * scale, underlineY + 2.0F * scale - 3.5F * textScale,
                          textScale, strings.Text("settings.subtitle"), theme.mutedText);
        if (ui.FlexButton(backLabel, backWidth, theme.controlHeight, 0.0F, theme.card, theme.text,
                          {(headerHeight - theme.controlHeight) * 0.5F, 0.0F, 0.0F, 0.0F}))
        {
            action = PageAction::Library;
        }
    }
    ui.EndContainer();

    const float footerHeight = 10.0F * textScale;
    const float scrollHeight =
        std::max(120.0F * scale, ui.RemainingSpace() - footerHeight - theme.componentSpacing);
    [[maybe_unused]] const float contentWidth =
        ui.BeginScrollArea(scrollHeight, state.contentHeight, state.scrollOffset);

    // Library folders.
    SectionHeader(ui, strings.Text("settings.section_library"), scale, theme);
    FieldLabel(ui, strings.Text("settings.rom_directory"), scale, theme);
    PathField(ui, strings, theme, scale, "settings-rom-directory", SettingsPathField::RomDirectory,
              config.romDirectory, state);
    FieldLabel(ui, strings.Text("settings.save_directory"), scale, theme);
    PathField(ui, strings, theme, scale, "settings-save-directory",
              SettingsPathField::SaveDataDirectory, config.saveDataDirectory, state);
    ui.Text(strings.Text("settings.path_hint"), 12.0F * textScale, textScale,
            animation::WithOpacity(theme.mutedText, 0.8F));

    // Appearance.
    SectionHeader(ui, strings.Text("settings.section_appearance"), scale, theme);
    FieldLabel(ui, strings.Text("settings.theme"), scale, theme);
    struct ThemeOption
    {
        const char* key;
        const char* id;
        UIColorTheme colorTheme;
    };
    constexpr std::array<ThemeOption, 5> themeOptions{
        {{"settings.theme_light", "LIGHT", UIColorTheme::Light},
         {"settings.theme_catppuccin", "CATPPUCCIN", UIColorTheme::CatppuccinMocha},
         {"settings.theme_matrix", "MATRIX", UIColorTheme::Matrix},
         {"settings.theme_nightly", "NIGHTLY", UIColorTheme::Nightly},
         {"settings.theme_xbox", "XBOX", UIColorTheme::Xbox}}};
    std::array<components::ThemeChoice, themeOptions.size()> themeChoices{};
    std::size_t selectedTheme = 0;
    for (std::size_t index = 0; index < themeOptions.size(); ++index)
    {
        themeChoices[index].label = strings.Text(themeOptions[index].key);
        themeChoices[index].palette = defaultUITheme;
        SetColorTheme(themeChoices[index].palette, themeOptions[index].colorTheme);
        if (config.uiTheme.colorTheme == themeOptions[index].colorTheme)
        {
            selectedTheme = index;
        }
    }
    if (components::ThemePicker(ui, themeChoices, selectedTheme, theme))
    {
        const auto& option = themeOptions[selectedTheme];
        ApplyConfigChange(config, configPath, "theme", [&option](AppConfig& updated)
                          { SetColorTheme(updated.uiTheme, option.colorTheme); });
        GBA_LOG_INFO("UI color theme changed to %s", option.id);
    }

    FieldLabel(ui, strings.Text("settings.animations"), scale, theme);
    const std::array<std::string_view, 2> onOff{strings.Text("settings.option_on"),
                                                strings.Text("settings.option_off")};
    std::size_t animationChoice = config.animations ? 0U : 1U;
    if (components::RadioGroup(ui, onOff, animationChoice, theme))
    {
        ApplyConfigChange(config, configPath, "animation setting",
                          [animationChoice](AppConfig& updated)
                          { updated.animations = animationChoice == 0U; });
    }

    FieldLabel(ui, strings.Text("settings.locale"), scale, theme);
    constexpr std::array<std::pair<const char*, const char*>, 2> locales{
        {{"settings.locale_en", "en"}, {"settings.locale_es", "es"}}};
    std::array<std::string_view, locales.size()> localeLabels{};
    std::size_t selectedLocale = strings.Language() == locales[1].second ? 1 : 0;
    for (std::size_t index = 0; index < locales.size(); ++index)
    {
        localeLabels[index] = strings.Text(locales[index].first);
    }
    if (components::Dropdown(ui, localeLabels, selectedLocale, state.localeDropdownOpen, theme))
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

    // Display.
    SectionHeader(ui, strings.Text("settings.section_display"), scale, theme);
    FieldLabel(ui, strings.Text("settings.vsync"), scale, theme);
    std::size_t verticalSyncChoice = config.verticalSync ? 0U : 1U;
    if (components::RadioGroup(ui, onOff, verticalSyncChoice, theme))
    {
        ApplyConfigChange(config, configPath, "vertical sync setting",
                          [verticalSyncChoice](AppConfig& updated)
                          { updated.verticalSync = verticalSyncChoice == 0U; });
        GBA_LOG_INFO("Vertical sync changed to %s", config.verticalSync ? "on" : "off");
    }

    // Layout tokens.
    SectionHeader(ui, strings.Text("settings.layout"), scale, theme);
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
        const float value = config.uiTheme.*(option.value);
        std::array<char, 32U> formattedValue{};
        const auto formatted =
            std::to_chars(formattedValue.data(), formattedValue.data() + formattedValue.size(),
                          value, std::chars_format::fixed, 2);
        ui.BeginFlexContainer(FlexDirection::Row, 0.0F, theme.controlHeight,
                              theme.componentSpacing * 0.25F, 0.0F, {0, 0, 0, 0}, 0.0F);
        const Rect row = ui.ContainerRect();
        const float buttonWidth = theme.controlHeight;
        const Rect label = ui.Reserve(
            std::max(0.0F, row.width - 2.0F * buttonWidth - theme.componentSpacing * 0.5F),
            theme.controlHeight);
        renderer.DrawRoundedQuad(label.x, label.y, label.width, label.height,
                                 theme.buttonRadius * theme.componentScale, theme.card);
        const float labelScale = 1.4F * theme.textScale;
        const float labelY = label.y + (label.height - 7.0F * labelScale) * 0.5F;
        renderer.DrawText(label.x + 14.0F * scale, labelY, labelScale, strings.Text(option.label),
                          theme.text);
        const std::string_view valueText(
            formattedValue.data(), static_cast<std::size_t>(formatted.ptr - formattedValue.data()));
        renderer.DrawText(label.x + label.width - 14.0F * scale -
                              Renderer2D::MeasureText(valueText, labelScale),
                          labelY, labelScale, valueText, theme.accent);
        const bool decrease =
            ui.FlexButton("-", buttonWidth, theme.controlHeight, 0.0F, theme.card, theme.text);
        const bool increase =
            ui.FlexButton("+", buttonWidth, theme.controlHeight, 0.0F, theme.card, theme.text);
        ui.EndContainer();
        if (decrease || increase)
        {
            const float delta = decrease ? -option.step : option.step;
            ApplyConfigChange(config, configPath, option.label,
                              [&option, value, delta](AppConfig& updated)
                              {
                                  updated.uiTheme.*(option.value) =
                                      std::clamp(value + delta, 0.0F, option.maximum);
                              });
        }
    }
    ui.EndContainer();
    state.contentHeight = ui.LastScrollContentHeight() + 12.0F * scale;

    const Rect footer = ui.Reserve(ui.ContainerRect().width, footerHeight);
    const memory::String version =
        memory::String(strings.Text("app.version")) + " " + memory::String(appVersion);
    const float versionWidth = Renderer2D::MeasureText(version, textScale);
    renderer.DrawText(footer.x, footer.y, textScale, strings.Text("settings.session_note"),
                      theme.mutedText);
    renderer.DrawText(footer.x + footer.width - versionWidth, footer.y, textScale, version,
                      theme.mutedText);
    return action;
}
} // namespace gba::pages
