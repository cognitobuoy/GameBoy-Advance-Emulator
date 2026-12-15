#pragma once

#include "UI/UI.hpp"

#include <cstddef>
#include <span>
#include <string_view>

namespace gba
{
namespace components
{
struct ThemeChoice
{
    std::string_view label;
    UITheme palette;
};

// A grid of theme previews; each shows the palette's surfaces and accent beside a radio button.
// Returns true when a different theme is picked, updating selectedIndex.
[[nodiscard]] bool ThemePicker(UI& ui, std::span<const ThemeChoice> choices,
                               std::size_t& selectedIndex, const UITheme& theme);
} // namespace components
} // namespace gba
