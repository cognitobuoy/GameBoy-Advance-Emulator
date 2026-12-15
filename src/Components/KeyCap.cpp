#include "Components/KeyCap.hpp"

#include <algorithm>
#include <cmath>

namespace gba::components
{
float KeyCapWidth(const UI& ui, std::string_view label, float height)
{
    return std::max(height, ui.Type().Width(label, TextRole::Label) + height * 0.8F);
}

void DrawKeyCap(UI& ui, const Rect& rect, std::string_view label, float highlight)
{
    const UITheme& theme = ui.Theme();
    const Typography type = ui.Type();
    auto& renderer = ui.Renderer();
    const float scale = theme.componentScale;
    const float radius = std::min(rect.height * 0.3F, 6.0F * scale);
    // The darker base peeking out below the top face gives the cap some depth.
    const float depth = std::max(1.0F, std::round(3.0F * scale));
    renderer.DrawRoundedQuad(rect.x, rect.y, rect.width, rect.height, radius,
                             animation::Lerp(theme.border, theme.accent, highlight));
    const Color face = animation::Lerp(theme.cardSelected,
                                       animation::Lerp(theme.card, theme.accent, 0.35F), highlight);
    renderer.DrawRoundedQuad(rect.x + 1.0F, rect.y + 1.0F, rect.width - 2.0F,
                             rect.height - depth - 1.0F, std::max(0.0F, radius - 1.0F), face);
    const Color textColor = animation::Lerp(theme.text, theme.accentText, highlight);
    const auto fitted = type.Fit(label, TextRole::Label, rect.width - rect.height * 0.4F);
    type.Draw(renderer, rect.x + (rect.width - type.Width(fitted, TextRole::Label)) * 0.5F,
              rect.y + (rect.height - depth - type.Height(TextRole::Label)) * 0.5F, fitted,
              TextRole::Label, textColor);
}
} // namespace gba::components
