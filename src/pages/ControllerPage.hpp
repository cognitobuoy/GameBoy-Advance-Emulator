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
    // The GBA button waiting for a controller button; the app routes the next press here.
    std::optional<GbaButton> rebinding;
    // The mapping row under the pointer on the previous frame, ringed on the picture.
    std::optional<GbaButton> hovered;
    // How far the controller's back button has been held toward leaving the page, from 0 to 1.
    float backHoldProgress{0.0F};
    float scrollOffset{0.0F};
    // Measured on the previous frame so the scroll area fits whatever the sections need.
    float contentHeight{1600.0F};
    // The control the keyboard or a controller has highlighted.
    FocusNavigation focus;
};

// The controller page: a live picture of the connected controller, its button mapping, and
// controller options. Changes are saved to configPath as they are made.
[[nodiscard]] PageAction DrawControllerPage(UI& ui, const Localization& strings, AppConfig& config,
                                            const memory::String& configPath,
                                            const GamepadState& gamepad, float scale,
                                            const UITheme& theme, ControllerPageState& state);
} // namespace gba::pages
