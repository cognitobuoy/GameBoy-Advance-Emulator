#include "SettingsPage.hpp"

#include "Components/Dropdown.hpp"
#include "Components/KeyCap.hpp"
#include "Components/RadioGroup.hpp"
#include "Components/ThemePicker.hpp"
#include "Config.hpp"
#include "Logger.hpp"
#include "pages/PageWidgets.hpp"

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
    if (ui.Clicked(row) || FocusControl(ui, state.focus, row).activated)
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
    BeginFocusFrame(state.focus);
    if (PageHeader(ui, strings.Text("settings.heading"), strings.Text("settings.subtitle"),
                   strings.Text("nav.library"), scale, theme, state.focus))
    {
        action = PageAction::Library;
    }

    const float footerHeight = type.LineHeight(TextRole::Caption);
    const float scrollHeight =
        std::max(120.0F * scale, ui.RemainingSpace() - footerHeight - theme.componentSpacing);
    [[maybe_unused]] const float contentWidth =
        ui.BeginScrollArea(scrollHeight, state.contentHeight, state.scrollOffset);
    const Rect viewport = ui.LastRect();
    // Registers the widgets drawn since top as one control and returns what it should do.
    const auto focusGroup = [&ui, &state](float top)
    { return FocusControl(ui, state.focus, ui.RectSince(top)); };

    // Library folders.
    SectionHeader(ui, strings.Text("settings.section_library"), scale, theme);
    FieldLabel(ui, strings.Text("settings.rom_directory"), theme);
    // Choosing a folder with the keyboard or a controller starts editing it, as a click does.
    const auto pathField =
        [&](std::string_view id, SettingsPathField field, const memory::String& value)
    {
        const float top = ui.CursorY();
        PathField(ui, strings, theme, scale, id, field, value, state);
        if (focusGroup(top).activated && state.editingPathField != field)
        {
            state.editingPathField = field;
            state.pathEdit.SetText(value);
            state.localeDropdownOpen = false;
            state.rebinding.reset();
        }
    };
    pathField("settings-rom-directory", SettingsPathField::RomDirectory, config.romDirectory);
    FieldLabel(ui, strings.Text("settings.save_directory"), theme);
    pathField("settings-save-directory", SettingsPathField::SaveDataDirectory,
              config.saveDataDirectory);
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
    const float themeTop = ui.CursorY();
    const bool themePicked = components::ThemePicker(ui, themeChoices, selectedTheme, theme);
    if (StepChoice(focusGroup(themeTop), themeChoices.size(), selectedTheme) || themePicked)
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
    const float textScaleTop = ui.CursorY();
    const bool textScalePicked =
        components::RadioGroup(ui, textScaleLabels, textScaleChoice, theme);
    if (StepChoice(focusGroup(textScaleTop), textScales.size(), textScaleChoice) || textScalePicked)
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
    const float animationTop = ui.CursorY();
    const bool animationPicked = components::RadioGroup(ui, onOff, animationChoice, theme);
    if (StepChoice(focusGroup(animationTop), onOff.size(), animationChoice) || animationPicked)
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
    const float localeTop = ui.CursorY();
    const bool localePicked =
        components::Dropdown(ui, localeLabels, selectedLocale, state.localeDropdownOpen, theme);
    if (StepChoice(focusGroup(localeTop), localeLabels.size(), selectedLocale) || localePicked)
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
        const auto controllerLabel = strings.Text("settings.controller_settings");
        ui.BeginFlexContainer(FlexDirection::Row, 0.0F, theme.controlHeight, gap, 0.0F,
                              {0, 0, 0, 0}, 0.0F);
        if (ui.FlexButton(controllerLabel,
                          type.Width(controllerLabel, TextRole::Label) + 44.0F * scale,
                          theme.controlHeight, 0.0F, theme.accent, theme.accentText) ||
            FocusControl(ui, state.focus, ui.LastRect()).activated)
        {
            action = PageAction::Controller;
        }
        const bool resetClicked =
            ui.FlexButton(resetLabel, type.Width(resetLabel, TextRole::Label) + 44.0F * scale,
                          theme.controlHeight, 0.0F, theme.card, theme.text);
        if ((FocusControl(ui, state.focus, ui.LastRect()).activated || resetClicked) &&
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
    const float verticalSyncTop = ui.CursorY();
    const bool verticalSyncPicked = components::RadioGroup(ui, onOff, verticalSyncChoice, theme);
    if (StepChoice(focusGroup(verticalSyncTop), onOff.size(), verticalSyncChoice) ||
        verticalSyncPicked)
    {
        ApplyConfigChange(config, configPath, "vertical sync setting",
                          [verticalSyncChoice](AppConfig& updated)
                          { updated.verticalSync = verticalSyncChoice == 0U; });
        GBA_LOG_INFO("Vertical sync changed to %s", config.verticalSync ? "on" : "off");
    }
    ui.EndContainer();
    state.contentHeight = ui.LastScrollContentHeight() + 12.0F * scale;
    EndFocusFrame(state.focus);
    RevealFocus(state.focus, viewport, state.scrollOffset, 16.0F * scale);

    const Rect footer = ui.Reserve(ui.ContainerRect().width, footerHeight);
    const memory::String version =
        memory::String(strings.Text("app.version")) + " " + memory::String(appVersion);
    const float versionWidth = type.Width(version, TextRole::Caption);
    type.DrawCentered(
        renderer, footer.x, footer.y, footer.height,
        type.Fit(state.controllerHint.empty() ? strings.Text("settings.session_note")
                                              : std::string_view(state.controllerHint),
                 TextRole::Caption, std::max(0.0F, footer.width - versionWidth - 20.0F * scale)),
        TextRole::Caption, theme.text);
    type.DrawCentered(renderer, footer.x + footer.width - versionWidth, footer.y, footer.height,
                      version, TextRole::Caption, theme.text);
    return action;
}
} // namespace gba::pages
