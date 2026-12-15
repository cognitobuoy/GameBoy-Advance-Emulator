#include "Components/Dropdown.hpp"

#include "UI/UI.hpp"

namespace gba::components
{
bool Dropdown(UI& ui, std::span<const std::string_view> options, std::size_t& selectedIndex,
              bool& expanded, const UITheme& theme)
{
    if (options.empty())
    {
        expanded = false;
        return false;
    }
    if (selectedIndex >= options.size())
    {
        selectedIndex = 0;
    }

    if (ui.FlexButtonWithChevron(options[selectedIndex], 0.0F, theme.controlHeight, 0.0F,
                                 theme.card, theme.text, expanded))
    {
        expanded = !expanded;
    }

    if (!expanded)
    {
        return false;
    }

    const float menuPadding = theme.componentPadding * theme.dropdownPaddingFactor;
    const float menuGap = theme.componentSpacing * theme.dropdownGapFactor;
    const float borderWidth = theme.borderWidth;
    const float menuHeight = static_cast<float>(options.size()) * (theme.controlHeight + menuGap) +
                             theme.dropdownOuterPaddingFactor * (menuPadding + borderWidth);
    // Fade and settle the menu in when it opens.
    auto& renderer = ui.Renderer();
    const float previousOpacity = renderer.Opacity();
    const float reveal =
        ui.Animate(ui.WidgetId(options[selectedIndex]) ^ 0x6D656E75ULL, 1.0F, 0.0F);
    renderer.SetOpacity(previousOpacity * reveal);
    ui.BeginFlexContainer(FlexDirection::Column, 0.0F, menuHeight, menuGap, menuPadding,
                          theme.panel, theme.radius, 0.0F, {}, theme.border, borderWidth);
    bool selectionChanged = false;
    for (std::size_t index = 0; index < options.size(); ++index)
    {
        const bool selected = index == selectedIndex;
        if (ui.FlexButton(options[index], 0.0F, theme.controlHeight, 0.0F,
                          selected ? theme.cardSelected : theme.card,
                          selected ? theme.borderSelected : theme.text))
        {
            expanded = false;
            if (!selected)
            {
                selectedIndex = index;
                selectionChanged = true;
            }
            break;
        }
    }
    ui.EndContainer();
    renderer.SetOpacity(previousOpacity);
    return selectionChanged;
}
} // namespace gba::components
