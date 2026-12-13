#pragma once

namespace gba
{
class UI;
struct UITheme;

namespace components
{
void BeginCard(UI& ui, float width, float height, const UITheme& theme, bool selected = false);
} // namespace components
} // namespace gba
