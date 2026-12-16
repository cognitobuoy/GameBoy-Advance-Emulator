#pragma once

#include "Gamepad.hpp"
#include "UI/UI.hpp"

#include <cstdint>

namespace gba::components
{
struct ControllerDiagramInput
{
    GamepadLayout layout{GamepadLayout::Xbox};
    // The live controller sample: held buttons fill with the accent and the sticks lean.
    GamepadReading reading;
    // Buttons ringed in the accent, such as the one a GBA button is bound to.
    std::uint32_t highlighted{0};
    // Fades the drawing toward the background, such as while no controller is connected.
    bool dimmed{false};
};

// The part of area the drawing fills, centred and kept at the controller's proportions.
[[nodiscard]] Rect ControllerDiagramBounds(const Rect& area);
// The centre of button in a drawing filling area, as a zero-size rect.
[[nodiscard]] Rect ControllerButtonCenter(const Rect& area, GamepadLayout layout,
                                          GamepadButton button);
// Draws an Xbox or PlayStation controller in the theme's colors, showing which buttons are held.
void DrawControllerDiagram(UI& ui, const Rect& area, const ControllerDiagramInput& input);
} // namespace gba::components
