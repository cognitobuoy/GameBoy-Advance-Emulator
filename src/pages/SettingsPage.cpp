#include "SettingsPage.hpp"

#include "Components/Dropdown.hpp"
#include "Components/KeyCap.hpp"
#include "Components/RadioGroup.hpp"
#include "Components/ThemePicker.hpp"
#include "Config.hpp"
#include "Logger.hpp"

#include <algorithm>
#include <array>
#include <cmath>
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
    const Typography type = ui.Type();
    const Rect row = ui.Reserve(ui.ContainerRect().width, type.LineHeight(TextRole::Heading2),
                                {10.0F * scale, 0, 2.0F * scale, 0});
    auto& renderer = ui.Renderer();
    const float barHeight = type.Height(TextRole::Heading2);
    renderer.DrawRoundedQuad(row.x, row.y + (row.height - barHeight) * 0.5F, 4.0F * scale,
                             barHeight, 2.0F * scale, theme.accent);
    const float textX = row.x + 14.0F * scale;
    type.DrawCentered(renderer, textX, row.y, row.height, label, TextRole::Heading2, theme.text);
    const float lineX = textX + type.Width(label, TextRole::Heading2) + 14.0F * scale;
    if (lineX < row.x + row.width)
    {
        renderer.DrawQuad(lineX, row.y + row.height * 0.5F, row.x + row.width - lineX,
                          std::max(1.0F, scale), theme.border);
    }
}

void FieldLabel(UI& ui, std::string_view label, const UITheme& theme)
{
    ui.Text(label, TextRole::Label, theme.mutedText);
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
        editing ? ui.Type().Width(saveLabel, TextRole::Label) + 40.0F * scale : 0.0F;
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
        state.rebinding.reset();
    }
    else if (event == TextInputEvent::Blur && !state.commitPathRequested)
    {
        state.editingPathField = SettingsPathField::None;
    }
}
// One row of the controls grid: the GBA button's name and a key cap to rebind it.
void ControlRow(UI& ui, const Localization& strings, const UITheme& theme, float scale,
                const KeyBindings& controls, GbaButton button, float width, SettingsState& state)
{
    const Typography type = ui.Type();
    const Rect row = ui.Reserve(width, theme.controlHeight);
    auto& renderer = ui.Renderer();
    const bool waiting = state.rebinding == button;
    const std::uint64_t id = ui.WidgetId(ButtonConfigKey(button));
    const bool hovered = ui.Hovered(row);
    const float hover = ui.Animate(id, hovered ? 1.0F : 0.0F, 0.0F);
    renderer.DrawRoundedQuad(row.x, row.y, row.width, row.height,
                             theme.buttonRadius * theme.componentScale,
                             animation::Lerp(theme.card, theme.cardSelected, hover * 0.6F));
    const float padding = 14.0F * scale;
    type.DrawCentered(renderer, row.x + padding, row.y, row.height,
                      strings.Text(ButtonLabelKey(button)), TextRole::Body, theme.text);

    const auto keyLabel =
        waiting ? strings.Text("settings.press_key") : KeyName(controls.Key(button));
    const float capHeight = row.height - 10.0F * scale;
    const float capWidth =
        std::min(components::KeyCapWidth(ui, keyLabel, capHeight), row.width * 0.55F);
    const Rect cap{row.x + row.width - capWidth - 5.0F * scale, row.y + 5.0F * scale, capWidth,
                   capHeight};
    const float highlight = waiting ? 0.55F + 0.45F * animation::Pulse(ui.Time(), 1.2F) : 0.0F;
    components::DrawKeyCap(ui, cap, keyLabel, highlight);
    if (ui.Clicked(row))
    {
        state.rebinding = waiting ? std::nullopt : std::optional<GbaButton>(button);
        state.editingPathField = SettingsPathField::None;
        state.localeDropdownOpen = false;
    }
}
} // namespace

PageAction DrawSettingsPage(UI& ui, Localization& strings, AppConfig& config,
                            const memory::String& configPath, const memory::String& localeDirectory,
                            std::string_view appVersion, float scale, const UITheme& theme,
                            SettingsState& state)
{
    auto& renderer = ui.Renderer();
    const Typography type = ui.Type();
    PageAction action = PageAction::None;
    const Rect page = ui.ContainerRect();
    renderer.DrawGradient(page.x - theme.componentPadding, page.y - theme.componentPadding,
                          page.width + 2.0F * theme.componentPadding, 150.0F * scale, theme.radius,
                          animation::WithOpacity(theme.accent, 0.14F),
                          animation::WithOpacity(theme.accent, 0.0F));

    // Tall enough for the heading, its underline, and the subtitle at any text size.
    const float headerHeight =
        std::max({64.0F * scale, theme.controlHeight,
                  type.Height(TextRole::Heading1) + type.Height(TextRole::Body) + 21.0F * scale});
    ui.BeginFlexContainer(FlexDirection::Row, 0.0F, headerHeight, theme.componentSpacing, 0.0F,
                          {0, 0, 0, 0}, 0.0F);
    {
        const auto backLabel = strings.Text("nav.library");
        const float backWidth = type.Width(backLabel, TextRole::Label) + 44.0F * scale;
        const Rect header = ui.ContainerRect();
        const Rect title = ui.Reserve(
            std::max(0.0F, header.width - backWidth - theme.componentSpacing), headerHeight);
        type.Draw(renderer, title.x, title.y + 2.0F * scale, strings.Text("settings.heading"),
                  TextRole::Heading1, theme.text);
        const float underlineY =
            title.y + 2.0F * scale + type.Height(TextRole::Heading1) + 5.0F * scale;
        renderer.DrawRoundedQuad(title.x, underlineY, 40.0F * scale, 4.0F * scale, 2.0F * scale,
                                 theme.accent);
        type.Draw(renderer, title.x, underlineY + 10.0F * scale,
                  type.Fit(strings.Text("settings.subtitle"), TextRole::Body, title.width),
                  TextRole::Body, theme.mutedText);
        if (ui.FlexButton(backLabel, backWidth, theme.controlHeight, 0.0F, theme.card, theme.text,
                          {(headerHeight - theme.controlHeight) * 0.5F, 0.0F, 0.0F, 0.0F}))
        {
            action = PageAction::Library;
        }
    }
    ui.EndContainer();

    const float footerHeight = type.LineHeight(TextRole::Caption);
    const float scrollHeight =
        std::max(120.0F * scale, ui.RemainingSpace() - footerHeight - theme.componentSpacing);
    [[maybe_unused]] const float contentWidth =
        ui.BeginScrollArea(scrollHeight, state.contentHeight, state.scrollOffset);

    // Library folders.
    SectionHeader(ui, strings.Text("settings.section_library"), scale, theme);
    FieldLabel(ui, strings.Text("settings.rom_directory"), theme);
    PathField(ui, strings, theme, scale, "settings-rom-directory", SettingsPathField::RomDirectory,
              config.romDirectory, state);
    FieldLabel(ui, strings.Text("settings.save_directory"), theme);
    PathField(ui, strings, theme, scale, "settings-save-directory",
              SettingsPathField::SaveDataDirectory, config.saveDataDirectory, state);
    ui.Text(strings.Text("settings.path_hint"), TextRole::Caption, theme.text);

    // Appearance.
    SectionHeader(ui, strings.Text("settings.section_appearance"), scale, theme);
    FieldLabel(ui, strings.Text("settings.theme"), theme);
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

    FieldLabel(ui, strings.Text("settings.text_size"), theme);
    constexpr std::array<float, 5> textScales{0.75F, 1.0F, 1.25F, 1.5F, 2.0F};
    constexpr std::array<std::string_view, textScales.size()> textScaleLabels{"75%", "100%", "125%",
                                                                              "150%", "200%"};
    // A size set by hand in the config file selects the nearest choice.
    std::size_t textScaleChoice = 0;
    for (std::size_t index = 1; index < textScales.size(); ++index)
    {
        if (std::abs(textScales[index] - config.uiTheme.textScale) <
            std::abs(textScales[textScaleChoice] - config.uiTheme.textScale))
        {
            textScaleChoice = index;
        }
    }
    if (components::RadioGroup(ui, textScaleLabels, textScaleChoice, theme))
    {
        const float textScale = textScales[textScaleChoice];
        ApplyConfigChange(config, configPath, "text size", [textScale](AppConfig& updated)
                          { updated.uiTheme.textScale = textScale; });
        GBA_LOG_INFO("Text size changed to %s", textScaleLabels[textScaleChoice].data());
    }

    FieldLabel(ui, strings.Text("settings.animations"), theme);
    const std::array<std::string_view, 2> onOff{strings.Text("settings.option_on"),
                                                strings.Text("settings.option_off")};
    std::size_t animationChoice = config.animations ? 0U : 1U;
    if (components::RadioGroup(ui, onOff, animationChoice, theme))
    {
        ApplyConfigChange(config, configPath, "animation setting",
                          [animationChoice](AppConfig& updated)
                          { updated.animations = animationChoice == 0U; });
    }

    FieldLabel(ui, strings.Text("settings.locale"), theme);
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

    // Controls.
    SectionHeader(ui, strings.Text("settings.section_controls"), scale, theme);
    {
        constexpr std::array<GbaButton, gbaButtonCount> order{
            GbaButton::Up, GbaButton::Down, GbaButton::Left, GbaButton::Right, GbaButton::A,
            GbaButton::B,  GbaButton::L,    GbaButton::R,    GbaButton::Start, GbaButton::Select};
        const float gap = theme.componentSpacing * 0.5F;
        const float available = ui.ContainerRect().width;
        const std::size_t columns = available >= 560.0F * scale ? 2U : 1U;
        const float rowWidth =
            (available - static_cast<float>(columns - 1U) * gap) / static_cast<float>(columns);
        for (std::size_t first = 0; first < order.size(); first += columns)
        {
            ui.BeginFlexContainer(FlexDirection::Row, 0.0F, theme.controlHeight, gap, 0.0F,
                                  {0, 0, 0, 0}, 0.0F);
            for (std::size_t index = first; index < std::min(order.size(), first + columns);
                 ++index)
            {
                ControlRow(ui, strings, theme, scale, config.controls, order[index], rowWidth,
                           state);
            }
            ui.EndContainer();
        }
        ui.Text(strings.Text("settings.controls_hint"), TextRole::Caption, theme.text);
        const auto resetLabel = strings.Text("settings.reset_controls");
        ui.BeginFlexContainer(FlexDirection::Row, 0.0F, theme.controlHeight, gap, 0.0F,
                              {0, 0, 0, 0}, 0.0F);
        if (ui.FlexButton(resetLabel, type.Width(resetLabel, TextRole::Label) + 44.0F * scale,
                          theme.controlHeight, 0.0F, theme.card, theme.text) &&
            config.controls != KeyBindings{})
        {
            state.rebinding.reset();
            ApplyConfigChange(config, configPath, "controls",
                              [](AppConfig& updated) { updated.controls = KeyBindings{}; });
            GBA_LOG_INFO("Controls reset to defaults");
        }
        ui.EndContainer();
    }

    // Display.
    SectionHeader(ui, strings.Text("settings.section_display"), scale, theme);
    FieldLabel(ui, strings.Text("settings.vsync"), theme);
    std::size_t verticalSyncChoice = config.verticalSync ? 0U : 1U;
    if (components::RadioGroup(ui, onOff, verticalSyncChoice, theme))
    {
        ApplyConfigChange(config, configPath, "vertical sync setting",
                          [verticalSyncChoice](AppConfig& updated)
                          { updated.verticalSync = verticalSyncChoice == 0U; });
        GBA_LOG_INFO("Vertical sync changed to %s", config.verticalSync ? "on" : "off");
    }
    ui.EndContainer();
    state.contentHeight = ui.LastScrollContentHeight() + 12.0F * scale;

    const Rect footer = ui.Reserve(ui.ContainerRect().width, footerHeight);
    const memory::String version =
        memory::String(strings.Text("app.version")) + " " + memory::String(appVersion);
    const float versionWidth = type.Width(version, TextRole::Caption);
    type.DrawCentered(renderer, footer.x, footer.y, footer.height,
                      type.Fit(strings.Text("settings.session_note"), TextRole::Caption,
                               std::max(0.0F, footer.width - versionWidth - 20.0F * scale)),
                      TextRole::Caption, theme.text);
    type.DrawCentered(renderer, footer.x + footer.width - versionWidth, footer.y, footer.height,
                      version, TextRole::Caption, theme.text);
    return action;
}
} // namespace gba::pages
