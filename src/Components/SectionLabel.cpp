#include "Components/SectionLabel.hpp"

#include "UI/UI.hpp"

namespace gba::components
{
void SectionLabel(UI& ui, std::string_view label, const UITheme& theme)
{
    const Typography type = ui.Type();
    const float scale = theme.componentScale;
    const Rect row = ui.Reserve(ui.ContainerRect().width, type.LineHeight(TextRole::Title));
    auto& renderer = ui.Renderer();
    const float barHeight = type.Height(TextRole::Title);
    renderer.DrawRoundedQuad(row.x, row.y + (row.height - barHeight) * 0.5F, 4.0F * scale,
                             barHeight, 2.0F * scale, theme.accent);
    type.DrawCentered(renderer, row.x + 12.0F * scale, row.y, row.height,
                      type.Fit(label, TextRole::Title, row.width - 12.0F * scale), TextRole::Title,
                      theme.text);
}
} // namespace gba::components
