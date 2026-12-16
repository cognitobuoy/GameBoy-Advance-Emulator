#include "pages/ControllerPage.hpp"

#include "Components/ControllerDiagram.hpp"
#include "Components/KeyCap.hpp"
#include "Components/RadioGroup.hpp"
#include "pages/PageWidgets.hpp"

#include <algorithm>
#include <array>
#include <string_view>

namespace gba::pages
{
namespace
{
// The localization key naming a controller's family.
[[nodiscard]] std::string_view FamilyLabelKey(GamepadFamily family)
{
    switch (family)
    {
    case GamepadFamily::Xbox:
        return "controller.family_xbox";
    case GamepadFamily::PlayStation:
        return "controller.family_playstation";
    case GamepadFamily::Generic:
        break;
    }
    return "controller.family_generic";
}

// A card naming the connected controller, with a dot that is lit while one is connected.
void StatusRow(UI& ui, const Localization& strings, const GamepadState& gamepad, float scale,
               const UITheme& theme)
{
    const Typography type = ui.Type();
    auto& renderer = ui.Renderer();
    const float height =
        std::max(theme.controlHeight * 1.4F,
                 type.Height(TextRole::Title) + type.Height(TextRole::Caption) + 26.0F * scale);
    const Rect row = ui.Reserve(ui.ContainerRect().width, height);
    renderer.DrawRoundedQuad(row.x, row.y, row.width, row.height, theme.radius, theme.card);
    renderer.DrawRoundedOutline(row.x, row.y, row.width, row.height, theme.radius,
                                std::max(1.0F, theme.borderWidth),
                                gamepad.connected ? theme.borderSelected : theme.border);
    const float dotRadius = 6.0F * scale;
    const float dotX = row.x + 20.0F * scale;
    const float dotY = row.y + row.height * 0.5F;
    const Color dot = gamepad.connected ? theme.accent : theme.mutedText;
    if (gamepad.connected)
    {
        const float glow = 0.25F + 0.2F * animation::Pulse(ui.Time(), 2.0F);
        renderer.DrawCircle(dotX, dotY, dotRadius * 2.0F, animation::WithOpacity(dot, glow));
    }
    renderer.DrawCircle(dotX, dotY, dotRadius, dot);

    const float textX = dotX + 20.0F * scale;
    const float textWidth = std::max(0.0F, row.x + row.width - textX - 16.0F * scale);
    const std::string_view title = gamepad.connected ? std::string_view(gamepad.name)
                                                     : strings.Text("controller.none_connected");
    const std::string_view detail = gamepad.connected ? strings.Text(FamilyLabelKey(gamepad.family))
                                                      : strings.Text("controller.connect_hint");
    const float blockHeight =
        type.Height(TextRole::Title) + 8.0F * scale + type.Height(TextRole::Caption);
    const float top = row.y + (row.height - blockHeight) * 0.5F;
    type.Draw(renderer, textX, top, type.Fit(title, TextRole::Title, textWidth), TextRole::Title,
              theme.text);
    type.Draw(renderer, textX, top + type.Height(TextRole::Title) + 8.0F * scale,
              type.Fit(detail, TextRole::Caption, textWidth), TextRole::Caption, theme.text);
}

// One row of the mapping grid: the GBA button's name and a cap naming its controller button.
void MappingRow(UI& ui, const Localization& strings, const UITheme& theme, float scale,
                const AppConfig& config, GamepadLayout layout, std::uint32_t heldGbaButtons,
                GbaButton button, float width, ControllerPageState& state)
{
    const Typography type = ui.Type();
    const Rect row = ui.Reserve(width, theme.controlHeight);
    auto& renderer = ui.Renderer();
    const bool waiting = state.rebinding == button;
    const std::uint64_t id = ui.WidgetId(GamepadConfigKey(button));
    const FocusItem focus = FocusControl(ui, state.focus, row);
    const bool hovered = ui.Hovered(row);
    const float hover = ui.Animate(id, hovered ? 1.0F : 0.0F, 0.0F);
    renderer.DrawRoundedQuad(row.x, row.y, row.width, row.height,
                             theme.buttonRadius * theme.componentScale,
                             animation::Lerp(theme.card, theme.cardSelected, hover * 0.6F));
    const float padding = 14.0F * scale;
    type.DrawCentered(renderer, row.x + padding, row.y, row.height,
                      strings.Text(ButtonLabelKey(button)), TextRole::Body, theme.text);

    // While waiting, the cap names the button being held toward binding, if any.
    const std::optional<GamepadButton> candidate =
        waiting ? state.rebindCandidate : std::optional<GamepadButton>();
    const auto label =
        waiting && !candidate.has_value()
            ? strings.Text("controller.hold_button")
            : strings.Text(GamepadButtonLabelKey(
                  candidate.value_or(config.gamepadControls.Button(button)), layout));
    const float capHeight = row.height - 10.0F * scale;
    const float capWidth =
        std::min(components::KeyCapWidth(ui, label, capHeight), row.width * 0.55F);
    const Rect cap{row.x + row.width - capWidth - 5.0F * scale, row.y + 5.0F * scale, capWidth,
                   capHeight};
    // The cap lights up while its button is held, so the mapping can be tried out here.
    const bool held = (heldGbaButtons & ButtonMask(button)) != 0U;
    const float pressHighlight = ui.Animate(id ^ 0x70616448656C64ULL, held ? 1.0F : 0.0F, 0.0F);
    const float progress = candidate.has_value() ? state.rebindHold.progress : 0.0F;
    const float highlight = candidate.has_value() ? 0.4F + 0.6F * progress
                            : waiting ? 0.55F + 0.45F * animation::Pulse(ui.Time(), 1.2F)
                                      : pressHighlight;
    components::DrawKeyCap(ui, cap, label, highlight);
    if (candidate.has_value())
    {
        // A bar along the row fills while the new button is held.
        const float barHeight = 3.0F * scale;
        renderer.DrawRoundedQuad(row.x, row.y + row.height - barHeight, row.width * progress,
                                 barHeight, barHeight * 0.5F, theme.accent);
    }
    if (ui.Clicked(row) || focus.activated)
    {
        StopRebinding(state);
        if (!waiting)
        {
            state.rebinding = button;
        }
    }
}

// While the controller's back button is held, a card at the bottom of the page fills a bar
// toward leaving it.
void DrawBackHold(UI& ui, const Rect& page, std::string_view message, float progress, float scale,
                  const UITheme& theme)
{
    if (progress <= 0.0F)
    {
        return;
    }
    const Typography type = ui.Type();
    auto& renderer = ui.Renderer();
    const float padding = 16.0F * scale;
    const float barHeight = 6.0F * scale;
    const auto text =
        type.Fit(message, TextRole::Label, std::max(0.0F, page.width - 4.0F * padding));
    const float width =
        std::max(260.0F * scale, type.Width(text, TextRole::Label) + 2.0F * padding);
    const float height = type.Height(TextRole::Label) + barHeight + 2.5F * padding;
    const float x = page.x + (page.width - width) * 0.5F;
    const float y = page.y + page.height - height - padding;
    const float radius = std::min(theme.radius, height * 0.5F);
    renderer.DrawShadow(x, y + 4.0F * scale, width, height, radius, 12.0F * scale,
                        {0.0F, 0.0F, 0.0F, 0.45F});
    renderer.DrawRoundedQuad(x, y, width, height, radius, theme.panel);
    renderer.DrawRoundedOutline(x, y, width, height, radius, std::max(1.0F, theme.borderWidth),
                                theme.accent);
    type.Draw(renderer, x + (width - type.Width(text, TextRole::Label)) * 0.5F, y + padding, text,
              TextRole::Label, theme.text);
    const float barX = x + padding;
    const float barY = y + height - padding - barHeight;
    const float barWidth = width - 2.0F * padding;
    renderer.DrawRoundedQuad(barX, barY, barWidth, barHeight, barHeight * 0.5F, theme.cardSelected);
    renderer.DrawRoundedQuad(barX, barY, barWidth * std::min(1.0F, progress), barHeight,
                             barHeight * 0.5F, theme.accent);
}

// An on/off choice that saves the config when it changes.
template <typename Apply>
void OnOffSetting(UI& ui, const Localization& strings, AppConfig& config,
                  const memory::String& configPath, const UITheme& theme, FocusNavigation& focus,
                  std::string_view label, bool value, const char* what, Apply&& apply)
{
    FieldLabel(ui, label, theme);
    const std::array<std::string_view, 2> onOff{strings.Text("settings.option_on"),
                                                strings.Text("settings.option_off")};
    std::size_t choice = value ? 0U : 1U;
    const float top = ui.CursorY();
    const bool picked = components::RadioGroup(ui, onOff, choice, theme);
    if (StepChoice(FocusControl(ui, focus, ui.RectSince(top)), onOff.size(), choice) || picked)
    {
        ApplyConfigChange(config, configPath, what,
                          [&apply, choice](AppConfig& updated) { apply(updated, choice == 0U); });
    }
}
} // namespace

void StopRebinding(ControllerPageState& state)
{
    state.rebinding.reset();
    state.rebindCandidate.reset();
    ResetButtonHold(state.rebindHold);
}

PageAction DrawControllerPage(UI& ui, const Localization& strings, AppConfig& config,
                              const memory::String& configPath, const GamepadState& gamepad,
                              float scale, const UITheme& theme, ControllerPageState& state)
{
    const Typography type = ui.Type();
    PageAction action = PageAction::None;
    BeginFocusFrame(state.focus);
    if (PageHeader(ui, strings.Text("controller.heading"), strings.Text("controller.subtitle"),
                   strings.Text("controller.back"), scale, theme, state.focus))
    {
        action = PageAction::Settings;
    }

    const float scrollHeight = std::max(120.0F * scale, ui.RemainingSpace());
    [[maybe_unused]] const float contentWidth =
        ui.BeginScrollArea(scrollHeight, state.contentHeight, state.scrollOffset);
    const Rect viewport = ui.LastRect();

    const GamepadLayout layout = ResolveGamepadLayout(config.controllerStyle, gamepad.family);
    const GamepadReading reading = config.controllerEnabled ? gamepad.reading : GamepadReading{};
    const std::uint32_t heldGbaButtons =
        GbaButtonsForGamepad(config.gamepadControls, reading.buttons, config.stickMovesDpad);
    const float gap = theme.componentSpacing * 0.5F;

    // The connected controller, and the way to the test page.
    SectionHeader(ui, strings.Text("controller.section_status"), scale, theme);
    StatusRow(ui, strings, gamepad, scale, theme);
    {
        const auto testLabel = strings.Text("controller.test_button");
        ui.BeginFlexContainer(FlexDirection::Row, 0.0F, theme.controlHeight, gap, 0.0F,
                              {0, 0, 0, 0}, 0.0F);
        if (ui.FlexButton(testLabel, type.Width(testLabel, TextRole::Label) + 44.0F * scale,
                          theme.controlHeight, 0.0F, theme.accent, theme.accentText) ||
            FocusControl(ui, state.focus, ui.LastRect()).activated)
        {
            StopRebinding(state);
            action = PageAction::ControllerTest;
        }
        ui.EndContainer();
    }
    ui.Text(strings.Text(config.controllerEnabled ? "controller.test_page_hint"
                                                  : "controller.disabled_hint"),
            TextRole::Caption, theme.text);

    // Mapping.
    SectionHeader(ui, strings.Text("controller.section_mapping"), scale, theme);
    {
        constexpr std::array<GbaButton, gbaButtonCount> order{
            GbaButton::Up, GbaButton::Down, GbaButton::Left, GbaButton::Right, GbaButton::A,
            GbaButton::B,  GbaButton::L,    GbaButton::R,    GbaButton::Start, GbaButton::Select};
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
                MappingRow(ui, strings, theme, scale, config, layout, heldGbaButtons, order[index],
                           rowWidth, state);
            }
            ui.EndContainer();
        }
        const memory::String mappingHint =
            memory::String(strings.Text("controller.mapping_hint_prefix")) + " " +
            memory::String(strings.Text(GamepadButtonLabelKey(GamepadButton::East, layout))) + " " +
            memory::String(strings.Text("controller.mapping_hint_suffix"));
        ui.Text(mappingHint, TextRole::Caption, theme.text);
        const auto resetLabel = strings.Text("settings.reset_controls");
        ui.BeginFlexContainer(FlexDirection::Row, 0.0F, theme.controlHeight, gap, 0.0F,
                              {0, 0, 0, 0}, 0.0F);
        const bool resetClicked =
            ui.FlexButton(resetLabel, type.Width(resetLabel, TextRole::Label) + 44.0F * scale,
                          theme.controlHeight, 0.0F, theme.card, theme.text);
        if ((FocusControl(ui, state.focus, ui.LastRect()).activated || resetClicked) &&
            config.gamepadControls != GamepadBindings{})
        {
            StopRebinding(state);
            ApplyConfigChange(config, configPath, "controller mapping",
                              [](AppConfig& updated) { updated.gamepadControls = {}; });
            GBA_LOG_INFO("Controller mapping reset to defaults");
        }
        ui.EndContainer();
    }

    // Options.
    SectionHeader(ui, strings.Text("controller.section_options"), scale, theme);
    OnOffSetting(ui, strings, config, configPath, theme, state.focus,
                 strings.Text("controller.enabled"), config.controllerEnabled, "controller setting",
                 [](AppConfig& updated, bool on) { updated.controllerEnabled = on; });
    OnOffSetting(ui, strings, config, configPath, theme, state.focus,
                 strings.Text("controller.stick_dpad"), config.stickMovesDpad, "stick setting",
                 [](AppConfig& updated, bool on) { updated.stickMovesDpad = on; });

    FieldLabel(ui, strings.Text("controller.style"), theme);
    constexpr std::array<GamepadStyle, 3> styles{GamepadStyle::Automatic, GamepadStyle::Xbox,
                                                 GamepadStyle::PlayStation};
    const std::array<std::string_view, styles.size()> styleLabels{
        strings.Text("controller.style_auto"), strings.Text("controller.family_xbox"),
        strings.Text("controller.family_playstation")};
    std::size_t styleChoice = 0U;
    for (std::size_t index = 0; index < styles.size(); ++index)
    {
        if (styles[index] == config.controllerStyle)
        {
            styleChoice = index;
        }
    }
    const float styleTop = ui.CursorY();
    const bool stylePicked = components::RadioGroup(ui, styleLabels, styleChoice, theme);
    if (StepChoice(FocusControl(ui, state.focus, ui.RectSince(styleTop)), styles.size(),
                   styleChoice) ||
        stylePicked)
    {
        const GamepadStyle style = styles[styleChoice];
        ApplyConfigChange(config, configPath, "controller style",
                          [style](AppConfig& updated) { updated.controllerStyle = style; });
    }
    ui.EndContainer();
    state.contentHeight = ui.LastScrollContentHeight() + 12.0F * scale;
    EndFocusFrame(state.focus);
    RevealFocus(state.focus, viewport, state.scrollOffset, 16.0F * scale);
    return action;
}

PageAction DrawControllerTestPage(UI& ui, const Localization& strings, const AppConfig& config,
                                  const GamepadState& gamepad, float scale, const UITheme& theme,
                                  ControllerTestState& state)
{
    PageAction action = PageAction::None;
    const Rect page = ui.ContainerRect();
    BeginFocusFrame(state.focus);
    if (PageHeader(ui, strings.Text("controller_test.heading"),
                   strings.Text("controller_test.subtitle"), strings.Text("controller_test.back"),
                   scale, theme, state.focus))
    {
        action = PageAction::Controller;
    }
    EndFocusFrame(state.focus);

    const float scrollHeight = std::max(120.0F * scale, ui.RemainingSpace());
    [[maybe_unused]] const float contentWidth =
        ui.BeginScrollArea(scrollHeight, state.contentHeight, state.scrollOffset);

    const GamepadLayout layout = ResolveGamepadLayout(config.controllerStyle, gamepad.family);
    const GamepadReading reading = config.controllerEnabled ? gamepad.reading : GamepadReading{};
    const std::uint32_t heldGbaButtons =
        GbaButtonsForGamepad(config.gamepadControls, reading.buttons, config.stickMovesDpad);

    StatusRow(ui, strings, gamepad, scale, theme);
    // Single presses are for trying buttons, so the controller leaves the page with a hold.
    const memory::String backButton(
        strings.Text(GamepadButtonLabelKey(GamepadButton::East, layout)));
    const memory::String holdHint = memory::String(strings.Text("controller.hold_back_prefix")) +
                                    " " + backButton + " " +
                                    memory::String(strings.Text("controller.hold_back_suffix"));
    ui.Text(holdHint, TextRole::Caption, theme.text);
    {
        // The picture keeps one size for the display, wherever the window is resized.
        const float pictureHeight = 340.0F * scale;
        const Rect picture = ui.Reserve(ui.ContainerRect().width, pictureHeight);
        components::ControllerDiagramInput diagram;
        diagram.layout = layout;
        diagram.reading = reading;
        diagram.dimmed = !gamepad.connected || !config.controllerEnabled;
        components::DrawControllerDiagram(ui, picture, diagram);
    }
    ui.Text(strings.Text(config.controllerEnabled ? "controller.test_hint"
                                                  : "controller.disabled_hint"),
            TextRole::Caption, theme.text);

    // The GBA buttons the held controller buttons press, with the controller button bound to
    // each, so the mapping can be checked at a glance.
    SectionHeader(ui, strings.Text("controller_test.section_gba"), scale, theme);
    {
        constexpr std::array<GbaButton, gbaButtonCount> order{
            GbaButton::Up, GbaButton::Down, GbaButton::Left, GbaButton::Right, GbaButton::A,
            GbaButton::B,  GbaButton::L,    GbaButton::R,    GbaButton::Start, GbaButton::Select};
        const float gap = theme.componentSpacing * 0.5F;
        const float available = ui.ContainerRect().width;
        const std::size_t columns = available >= 900.0F * scale ? 5U : 2U;
        const float capWidth =
            (available - static_cast<float>(columns - 1U) * gap) / static_cast<float>(columns);
        const float capHeight = theme.controlHeight * 1.5F;
        const Typography type = ui.Type();
        for (std::size_t first = 0; first < order.size(); first += columns)
        {
            ui.BeginFlexContainer(FlexDirection::Row, 0.0F, capHeight, gap, 0.0F, {0, 0, 0, 0},
                                  0.0F);
            for (std::size_t index = first; index < std::min(order.size(), first + columns);
                 ++index)
            {
                const GbaButton button = order[index];
                const Rect cap = ui.Reserve(capWidth, capHeight);
                const bool held = (heldGbaButtons & ButtonMask(button)) != 0U;
                const float highlight =
                    ui.Animate(ui.WidgetId(GamepadConfigKey(button)) ^ 0x7465737443617073ULL,
                               held ? 1.0F : 0.0F, 0.0F);
                // At rest the tile is a plain card; a held button fills it with the accent.
                auto& renderer = ui.Renderer();
                renderer.DrawRoundedQuad(cap.x, cap.y, cap.width, cap.height, theme.buttonRadius,
                                         animation::Lerp(theme.card, theme.accent, highlight));
                renderer.DrawRoundedOutline(cap.x, cap.y, cap.width, cap.height, theme.buttonRadius,
                                            std::max(1.0F, theme.borderWidth),
                                            animation::Lerp(theme.border, theme.accent, highlight));
                // The GBA button's name above the controller button bound to it.
                const Color ink = animation::Lerp(theme.text, theme.accentText, highlight);
                const auto name = type.Fit(strings.Text(ButtonLabelKey(button)), TextRole::Label,
                                           cap.width - 12.0F * scale);
                const auto bound = type.Fit(strings.Text(GamepadButtonLabelKey(
                                                config.gamepadControls.Button(button), layout)),
                                            TextRole::Caption, cap.width - 12.0F * scale);
                const float blockHeight =
                    type.Height(TextRole::Label) + 6.0F * scale + type.Height(TextRole::Caption);
                const float top = cap.y + (cap.height - blockHeight) * 0.5F;
                type.Draw(ui.Renderer(),
                          cap.x + (cap.width - type.Width(name, TextRole::Label)) * 0.5F, top, name,
                          TextRole::Label, ink);
                type.Draw(ui.Renderer(),
                          cap.x + (cap.width - type.Width(bound, TextRole::Caption)) * 0.5F,
                          top + type.Height(TextRole::Label) + 6.0F * scale, bound,
                          TextRole::Caption, ink);
            }
            ui.EndContainer();
        }
    }
    ui.EndContainer();
    state.contentHeight = ui.LastScrollContentHeight() + 12.0F * scale;
    DrawBackHold(ui, page,
                 memory::String(strings.Text("controller.keep_holding_prefix")) + " " + backButton +
                     " " + memory::String(strings.Text("controller.keep_holding_suffix")),
                 state.backHoldProgress, scale, theme);
    return action;
}
} // namespace gba::pages
