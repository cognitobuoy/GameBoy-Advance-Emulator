#pragma once

#include <string_view>

namespace gba {
class UI;
struct UITheme;

namespace components {
bool TonalButton(UI& ui, std::string_view label, float height, const UITheme& theme,
                 bool selected = false);
} // namespace components
} // namespace gba
