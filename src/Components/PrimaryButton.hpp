#pragma once

#include <string_view>

namespace gba {
class UI;
struct UITheme;

namespace components {
bool PrimaryButton(UI& ui, std::string_view label, float height, const UITheme& theme);
} // namespace components
} // namespace gba
