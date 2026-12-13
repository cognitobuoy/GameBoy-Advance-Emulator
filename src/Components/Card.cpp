#include "Components/Card.hpp"

#include "UI/UI.hpp"

namespace gba::components
{
void BeginCard(UI& ui, float width, float height, const UITheme& theme, bool selected)
{
    ui.BeginFlexContainer(FlexDirection::Row, width, height,
                          theme.componentSpacing * theme.cardGapFactor,
                          theme.componentPadding * theme.cardPaddingFactor,
                          selected ? theme.cardSelected : theme.card,
                          theme.radius, 0.0F, {}, selected ? theme.borderSelected : theme.border,
                          theme.borderWidth);
}
} // namespace gba::components
