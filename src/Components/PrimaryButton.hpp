#pragma once

#include <string_view>

namespace gba
{
class UI;
struct UITheme;

namespace components
{
[[nodiscard]] bool PrimaryButton(UI& ui, std::string_view label, const UITheme& theme);
} // namespace components
} // namespace gba
