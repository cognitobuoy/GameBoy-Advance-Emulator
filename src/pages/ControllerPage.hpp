#pragma once

#include "Config.hpp"
#include "Gamepad.hpp"
#include "KeyBindings.hpp"
#include "Localization.hpp"
#include "PageAction.hpp"
#include "UI/Focus.hpp"
#include "UI/UI.hpp"

#include <optional>

namespace gba::pages
{
struct ControllerPageState
{
    // The GBA button waiting for a controller button. A button binds only once it has been
    // held for a second, so a quick press while moving through the page never binds.
    std::optional<GbaButton> rebinding;
    // The controller button being held toward binding, and how long it has been held.
    std::optional<GamepadButton> rebindCandidate;
    ButtonHold rebindHold;
    float scrollOffset{0.0F};
    // Measured on the previous frame so the scroll area fits whatever the sections need.
    float contentHeight{1600.0F};
    // The control the keyboard or a controller has highlighted.
    FocusNavigation focus;
};

struct ControllerTestState
{
    // How far the controller's back button has been held toward leaving the page, from 0 to 1.
    float backHoldProgress{0.0F};
    float scrollOffset{0.0F};
    float contentHeight{1000.0F};
    // The back button, reachable from the keyboard.
    FocusNavigation focus;
};

// Ends a rebinding wait and forgets any button held toward it.
void StopRebinding(ControllerPageState& state);

// The controller page: the connected controller, its button mapping, and controller options,
// all reachable with the controller. Changes are saved to configPath as they are made.
[[nodiscard]] PageAction DrawControllerPage(UI& ui, const Localization& strings, AppConfig& config,
                                            const memory::String& configPath,
                                            const GamepadState& gamepad, float scale,
                                            const UITheme& theme, ControllerPageState& state);

// The controller test page: a live picture of the controller that lights each held button, and
// the GBA buttons those presses reach. Every press is a test; leaving with the controller takes
// a held back button.
[[nodiscard]] PageAction DrawControllerTestPage(UI& ui, const Localization& strings,
                                                const AppConfig& config,
                                                const GamepadState& gamepad, float scale,
                                                const UITheme& theme, ControllerTestState& state);
} // namespace gba::pages
