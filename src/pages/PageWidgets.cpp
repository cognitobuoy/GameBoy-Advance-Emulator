#include "pages/PageWidgets.hpp"

#include <algorithm>

namespace gba::pages
{
void SectionHeader(UI& ui, std::string_view label, float scale, const UITheme& theme)
{
    const Typography type = ui.Type();
    const Rect row = ui.Reserve(ui.ContainerRect().width, type.LineHeight(TextRole::Heading2),
                                {10.0F * scale, 0, 2.0F * scale, 0});
    auto& renderer = ui.Renderer();
    const float barHeight = type.Height(TextRole::Heading2);
    renderer.DrawRoundedQuad(row.x, row.y + (row.height - barHeight) * 0.5F, 4.0F * scale,
                             barHeight, 2.0F * scale, theme.accent);
    const float textX = row.x + 14.0F * scale;
    type.DrawCentered(renderer, textX, row.y, row.height, label, TextRole::Heading2, theme.text);
    const float lineX = textX + type.Width(label, TextRole::Heading2) + 14.0F * scale;
    if (lineX < row.x + row.width)
    {
        renderer.DrawQuad(lineX, row.y + row.height * 0.5F, row.x + row.width - lineX,
                          std::max(1.0F, scale), theme.border);
    }
}

void FieldLabel(UI& ui, std::string_view label, const UITheme& theme)
{
    ui.Text(label, TextRole::Label, theme.mutedText);
}

bool PageHeader(UI& ui, std::string_view heading, std::string_view subtitle,
                std::string_view backLabel, float scale, const UITheme& theme,
                FocusNavigation& focus)
{
    auto& renderer = ui.Renderer();
    const Typography type = ui.Type();
    const Rect page = ui.ContainerRect();
    renderer.DrawGradient(page.x - theme.componentPadding, page.y - theme.componentPadding,
                          page.width + 2.0F * theme.componentPadding, 150.0F * scale, 0.0F,
                          animation::WithOpacity(theme.accent, 0.14F),
                          animation::WithOpacity(theme.accent, 0.0F));

    // Tall enough for the heading, its underline, and the subtitle at any text size.
    const float headerHeight =
        std::max({64.0F * scale, theme.controlHeight,
                  type.Height(TextRole::Heading1) + type.Height(TextRole::Body) + 21.0F * scale});
    bool back = false;
    ui.BeginFlexContainer(FlexDirection::Row, 0.0F, headerHeight, theme.componentSpacing, 0.0F,
                          {0, 0, 0, 0}, 0.0F);
    {
        const float backWidth = type.Width(backLabel, TextRole::Label) + 44.0F * scale;
        const Rect header = ui.ContainerRect();
        const Rect title = ui.Reserve(
            std::max(0.0F, header.width - backWidth - theme.componentSpacing), headerHeight);
        type.Draw(renderer, title.x, title.y + 2.0F * scale, heading, TextRole::Heading1,
                  theme.text);
        const float underlineY =
            title.y + 2.0F * scale + type.Height(TextRole::Heading1) + 5.0F * scale;
        renderer.DrawRoundedQuad(title.x, underlineY, 40.0F * scale, 4.0F * scale, 2.0F * scale,
                                 theme.accent);
        type.Draw(renderer, title.x, underlineY + 10.0F * scale,
                  type.Fit(subtitle, TextRole::Body, title.width), TextRole::Body, theme.mutedText);
        back =
            ui.FlexButton(backLabel, backWidth, theme.controlHeight, 0.0F, theme.card, theme.text,
                          {(headerHeight - theme.controlHeight) * 0.5F, 0.0F, 0.0F, 0.0F});
        back = FocusControl(ui, focus, ui.LastRect()).activated || back;
    }
    ui.EndContainer();
    return back;
}
} // namespace gba::pages
