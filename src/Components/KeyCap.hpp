#pragma once

#include "UI/UI.hpp"

#include <string_view>

namespace gba::components
{
// Width of a key cap showing label, at least as wide as it is tall.
[[nodiscard]] float KeyCapWidth(const UI& ui, std::string_view label, float height);
// Draws a keyboard key with label in the Label role. highlight (0..1) blends the cap toward
// the accent color, for keys being rebound or pressed.
void DrawKeyCap(UI& ui, const Rect& rect, std::string_view label, float highlight);
} // namespace gba::components
