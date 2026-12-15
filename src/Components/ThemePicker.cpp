#include "Components/ThemePicker.hpp"

#include <algorithm>

namespace gba::components
{
namespace
{
void DrawPalettePreview(Renderer2D& renderer, const Rect& area, const UITheme& palette,
                        float radius, float opacity)
{
    // A miniature window: canvas, a panel with two cards, and an accent button.
    renderer.DrawRoundedQuad(area.x, area.y, area.width, area.height, radius,
                             animation::WithOpacity(palette.canvas, opacity));
    const float inset = area.height * 0.14F;
    const float panelX = area.x + inset;
    const float panelY = area.y + inset;
    const float panelWidth = area.width - 2.0F * inset;
    const float panelHeight = area.height - 2.0F * inset;
    renderer.DrawRoundedQuad(panelX, panelY, panelWidth, panelHeight, radius * 0.6F,
                             animation::WithOpacity(palette.panel, opacity));
    const float cardWidth = panelWidth * 0.3F;
    const float cardHeight = panelHeight * 0.56F;
    const float cardY = panelY + panelHeight * 0.14F;
    renderer.DrawRoundedQuad(panelX + panelWidth * 0.06F, cardY, cardWidth, cardHeight,
                             radius * 0.4F, animation::WithOpacity(palette.card, opacity));
    renderer.DrawRoundedQuad(panelX + panelWidth * 0.42F, cardY, cardWidth, cardHeight,
                             radius * 0.4F, animation::WithOpacity(palette.cardSelected, opacity));
    renderer.DrawRoundedOutline(panelX + panelWidth * 0.42F, cardY, cardWidth, cardHeight,
                                radius * 0.4F, std::max(1.0F, area.height * 0.04F),
                                animation::WithOpacity(palette.borderSelected, opacity));
    const float buttonHeight = panelHeight * 0.16F;
    renderer.DrawRoundedQuad(panelX + panelWidth * 0.06F,
                             panelY + panelHeight - buttonHeight - panelHeight * 0.08F,
                             panelWidth * 0.5F, buttonHeight, buttonHeight * 0.5F,
                             animation::WithOpacity(palette.accent, opacity));
    renderer.DrawRoundedQuad(panelX + panelWidth * 0.78F, cardY, panelWidth * 0.14F,
                             panelHeight * 0.08F, panelHeight * 0.04F,
                             animation::WithOpacity(palette.text, opacity));
    renderer.DrawRoundedQuad(panelX + panelWidth * 0.78F, cardY + panelHeight * 0.16F,
                             panelWidth * 0.1F, panelHeight * 0.08F, panelHeight * 0.04F,
                             animation::WithOpacity(palette.mutedText, opacity));
}
} // namespace

bool ThemePicker(UI& ui, std::span<const ThemeChoice> choices, std::size_t& selectedIndex,
                 const UITheme& theme)
{
    if (choices.empty())
    {
        return false;
    }
    const float scale = theme.componentScale;
    const float gap = theme.componentSpacing * 0.5F;
    const float available = ui.ContainerRect().width;
    // Wide enough for the longest name beside its radio dot, so large text means fewer columns.
    const Typography type = ui.Type();
    float widestLabel = 0.0F;
    for (const auto& choice : choices)
    {
        widestLabel = std::max(widestLabel, type.Width(choice.label, TextRole::Body));
    }
    const float minimumTileWidth =
        std::max(180.0F * scale,
                 widestLabel + std::max(theme.radioSize * scale, type.Height(TextRole::Body)) +
                     3.0F * 10.0F * scale + 12.0F * scale);
    const auto columns = static_cast<std::size_t>(std::clamp(
        (available + gap) / (minimumTileWidth + gap), 1.0F, static_cast<float>(choices.size())));
    const std::size_t rows = (choices.size() + columns - 1U) / columns;
    const float tileWidth = std::max(0.0F, (available - static_cast<float>(columns - 1U) * gap) /
                                               static_cast<float>(columns));
    const float previewHeight = 58.0F * scale;
    const float tileHeight = previewHeight + theme.controlHeight + 12.0F * scale;
    bool changed = false;
    auto& renderer = ui.Renderer();
    for (std::size_t row = 0; row < rows; ++row)
    {
        ui.BeginFlexContainer(FlexDirection::Row, 0.0F, tileHeight, gap, 0.0F, {0, 0, 0, 0}, 0.0F);
        for (std::size_t column = 0; column < columns; ++column)
        {
            const std::size_t index = row * columns + column;
            if (index >= choices.size())
            {
                break;
            }
            const auto& choice = choices[index];
            const bool selected = index == selectedIndex;
            const std::uint64_t id = ui.WidgetId(choice.label) ^ 0x7468656D65ULL;
            ui.BeginFlexContainer(FlexDirection::Column, tileWidth, tileHeight, 4.0F * scale,
                                  6.0F * scale, theme.card, theme.radius, 0.0F, {}, theme.border,
                                  theme.borderWidth);
            const Rect tile = ui.LastRect();
            const bool hovered = ui.Hovered(tile);
            const float hover = ui.Animate(id, hovered ? 1.0F : 0.0F, 0.0F);
            const float selection =
                ui.Animate(id ^ 1U, selected ? 1.0F : 0.0F, selected ? 1.0F : 0.0F);
            const float ring = std::max(selection, hover * 0.5F);
            if (ring > 0.0F)
            {
                renderer.DrawRoundedOutline(tile.x, tile.y, tile.width, tile.height, theme.radius,
                                            std::max(1.0F, theme.borderWidth) + 1.5F * scale,
                                            animation::WithOpacity(theme.borderSelected, ring));
            }
            const Rect content = ui.ContainerRect();
            DrawPalettePreview(renderer, {content.x, content.y, content.width, previewHeight},
                               choice.palette, theme.radius * 0.6F, 1.0F);
            ui.Spacer(previewHeight + 4.0F * scale);
            const bool radioClicked =
                ui.RadioButton(choice.label, selected, 0.0F, theme.controlHeight);
            ui.EndContainer();
            if ((radioClicked || ui.Clicked(tile)) && !selected)
            {
                selectedIndex = index;
                changed = true;
            }
        }
        ui.EndContainer();
    }
    return changed;
}
} // namespace gba::components
