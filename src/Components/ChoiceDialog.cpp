#include "Components/ChoiceDialog.hpp"

#include "UI/Animation.hpp"

#include <algorithm>

namespace gba::components
{
namespace
{
[[nodiscard]] float DialogPadding(const UITheme& theme)
{
    return 22.0F * theme.componentScale;
}

[[nodiscard]] float HeadingGap(const UITheme& theme)
{
    return 10.0F * theme.componentScale;
}
} // namespace

ChoiceDialogLayout LayoutChoiceDialog(const UI& ui, const Rect& area, std::string_view heading,
                                      std::string_view hint,
                                      std::span<const std::string_view> labels, float reveal)
{
    const UITheme& theme = ui.Theme();
    const float scale = theme.componentScale;
    const Typography type = ui.Type();
    const float padding = DialogPadding(theme);
    const float buttonHeight = theme.controlHeight;
    const float spacing = 10.0F * scale;
    // Wide enough for the heading, the hint, and the longest item, within the area.
    float widest =
        std::max(type.Width(heading, TextRole::Heading2), type.Width(hint, TextRole::Caption));
    for (const auto label : labels)
    {
        widest = std::max(widest, type.Width(label, TextRole::Label) + 40.0F * scale);
    }
    const float width =
        std::min(area.width * 0.86F, std::max(340.0F * scale, widest + 2.0F * padding));
    const float headerHeight = type.Height(TextRole::Heading2) + HeadingGap(theme) +
                               type.Height(TextRole::Caption) + 20.0F * scale;
    const auto count = static_cast<float>(labels.size());
    const float height = 2.0F * padding + headerHeight + count * buttonHeight +
                         std::max(0.0F, count - 1.0F) * spacing;
    const float x = area.x + (area.width - width) * 0.5F;
    const float y = area.y + (area.height - height) * 0.5F + (1.0F - reveal) * 14.0F * scale;
    return {{x, y, width, height},
            {x + padding, y + padding + headerHeight, width - 2.0F * padding, buttonHeight},
            buttonHeight + spacing};
}

std::optional<std::size_t> ChoiceDialog(UI& ui, const Rect& area, std::string_view heading,
                                        std::string_view hint,
                                        std::span<const std::string_view> labels,
                                        std::size_t& selection, float reveal)
{
    std::optional<std::size_t> chosen;
    const UITheme& theme = ui.Theme();
    const float scale = theme.componentScale;
    Renderer2D& renderer = ui.Renderer();
    const Typography type = ui.Type();
    const auto layout = LayoutChoiceDialog(ui, area, heading, hint, labels, reveal);
    const Rect& card = layout.card;
    const float padding = DialogPadding(theme);

    renderer.DrawRoundedQuad(area.x, area.y, area.width, area.height, theme.radius * 0.5F,
                             {0.0F, 0.0F, 0.0F, 0.62F * reveal});
    const float previousOpacity = renderer.Opacity();
    renderer.SetOpacity(previousOpacity * reveal);
    renderer.DrawShadow(card.x, card.y + 10.0F * scale, card.width, card.height, theme.radius,
                        24.0F * scale, {0.0F, 0.0F, 0.0F, 0.5F});
    renderer.DrawRoundedQuad(card.x, card.y, card.width, card.height, theme.radius, theme.panel);
    renderer.DrawRoundedOutline(card.x, card.y, card.width, card.height, theme.radius,
                                std::max(1.0F, theme.borderWidth), theme.border);

    const float textWidth = card.width - 2.0F * padding;
    const auto fittedHeading = type.Fit(heading, TextRole::Heading2, textWidth);
    type.Draw(renderer,
              card.x + (card.width - type.Width(fittedHeading, TextRole::Heading2)) * 0.5F,
              card.y + padding, fittedHeading, TextRole::Heading2, theme.text);
    const auto fittedHint = type.Fit(hint, TextRole::Caption, textWidth);
    type.Draw(renderer, card.x + (card.width - type.Width(fittedHint, TextRole::Caption)) * 0.5F,
              card.y + padding + type.Height(TextRole::Heading2) + HeadingGap(theme), fittedHint,
              TextRole::Caption, theme.text);

    // Pointing at an item selects it before the items are drawn, so the highlight follows the
    // pointer in the same frame.
    for (std::size_t index = 0U; index < labels.size(); ++index)
    {
        if (ui.Hovered(layout.Item(index)))
        {
            selection = index;
            if (ui.MouseClicked())
            {
                chosen = index;
            }
        }
    }
    for (std::size_t index = 0U; index < labels.size(); ++index)
    {
        const Rect item = layout.Item(index);
        const bool selected = index == selection;
        const float focus =
            ui.Animate(ui.WidgetId(labels[index]), selected ? 1.0F : 0.0F, selected ? 1.0F : 0.0F);
        renderer.DrawRoundedQuad(item.x, item.y, item.width, item.height,
                                 theme.buttonRadius * scale,
                                 animation::Lerp(theme.card, theme.accent, focus));
        const auto label = type.Fit(labels[index], TextRole::Label, item.width);
        type.DrawCentered(renderer,
                          item.x + (item.width - type.Width(label, TextRole::Label)) * 0.5F, item.y,
                          item.height, label, TextRole::Label,
                          animation::Lerp(theme.text, theme.accentText, focus));
    }
    renderer.SetOpacity(previousOpacity);
    return chosen;
}
} // namespace gba::components
