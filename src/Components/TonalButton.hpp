#pragma once

#include <string_view>

namespace gba
{
class UI;
struct UITheme;

namespace components
{
[[nodiscard]] bool TonalButton(UI& ui, std::string_view label, const UITheme& theme, bool selected = false);
} // namespace components
} // namespace gba
