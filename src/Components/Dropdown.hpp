#pragma once

#include <cstddef>
#include <span>
#include <string_view>

namespace gba {
class UI;
struct UITheme;

namespace components {
bool Dropdown(UI& ui, std::span<const std::string_view> options, std::size_t& selectedIndex,
              bool& expanded, float height, const UITheme& theme);
} // namespace components
} // namespace gba
