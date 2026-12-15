#pragma once

#include "UI/UI.hpp"

#include <cstddef>
#include <span>
#include <string_view>

namespace gba
{
namespace components
{
// One radio button per option, laid out in a row or a column. Returns true when the user picks
// an option other than selectedIndex, which is then updated.
[[nodiscard]] bool RadioGroup(UI& ui, std::span<const std::string_view> options,
                              std::size_t& selectedIndex, const UITheme& theme,
                              FlexDirection direction = FlexDirection::Row);
} // namespace components
} // namespace gba
