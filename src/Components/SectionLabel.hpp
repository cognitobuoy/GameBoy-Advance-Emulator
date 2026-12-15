#pragma once

#include <string_view>

namespace gba
{
class UI;
struct UITheme;

namespace components
{
// A section title in the Title role with a short accent bar beside it.
void SectionLabel(UI& ui, std::string_view label, const UITheme& theme);
} // namespace components
} // namespace gba
