#pragma once

#include <string_view>

namespace gba
{
class UI;
struct UITheme;

namespace components
{
void SectionLabel(UI& ui, std::string_view label, float scale, const UITheme& theme);
} // namespace components
} // namespace gba
