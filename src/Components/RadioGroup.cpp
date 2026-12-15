#include "Components/RadioGroup.hpp"

#include <algorithm>

namespace gba::components
{
bool RadioGroup(UI& ui, std::span<const std::string_view> options, std::size_t& selectedIndex,
                const UITheme& theme, FlexDirection direction)
{
    if (options.empty())
    {
        return false;
    }
    const float gap = theme.componentSpacing * 0.25F;
    const bool row = direction == FlexDirection::Row;
    const auto count = static_cast<float>(options.size());
    const float height =
        row ? theme.controlHeight : count * theme.controlHeight + (count - 1.0F) * gap;
    ui.BeginFlexContainer(direction, 0.0F, height, gap, 0.0F, {0, 0, 0, 0}, 0.0F);
    const float rowWidth = ui.ContainerRect().width;
    const float itemWidth = row ? std::max(0.0F, (rowWidth - (count - 1.0F) * gap) / count) : 0.0F;
    bool changed = false;
    for (std::size_t index = 0; index < options.size(); ++index)
    {
        if (ui.RadioButton(options[index], index == selectedIndex, itemWidth,
                           theme.controlHeight) &&
            index != selectedIndex)
        {
            selectedIndex = index;
            changed = true;
        }
    }
    ui.EndContainer();
    return changed;
}
} // namespace gba::components
