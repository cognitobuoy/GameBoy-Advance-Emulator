#include "UI/Typography.hpp"

#include <algorithm>
#include <cmath>

namespace gba
{
TextStyle StyleFor(TextRole role)
{
    switch (role)
    {
    case TextRole::Heading1:
        return {3.0F, FontWeight::Bold, 1.0F, 9.0F};
    case TextRole::Heading2:
        return {2.0F, FontWeight::Bold, 1.0F, 9.0F};
    case TextRole::Title:
        return {1.55F, FontWeight::Bold, 1.0F, 10.0F};
    case TextRole::Body:
        return {1.35F, FontWeight::Regular, 0.92F, 10.0F};
    case TextRole::Label:
        return {1.25F, FontWeight::Bold, 1.0F, 10.0F};
    case TextRole::Caption:
        return {1.1F, FontWeight::Regular, 0.68F, 10.0F};
    }
    return {};
}

float Typography::GlyphScale(TextRole role) const
{
    return std::max(1.0F, std::round(StyleFor(role).size * scale));
}

float Typography::Height(TextRole role) const
{
    return 7.0F * GlyphScale(role);
}

float Typography::LineHeight(TextRole role) const
{
    return StyleFor(role).lineSpacing * GlyphScale(role);
}

float Typography::Width(std::string_view text, TextRole role) const
{
    return Renderer2D::MeasureText(text, GlyphScale(role), StyleFor(role).weight);
}

std::size_t Typography::Columns(float width, TextRole role) const
{
    const float glyphScale = GlyphScale(role);
    const float extra =
        StyleFor(role).weight == FontWeight::Bold ? Renderer2D::BoldOffset(glyphScale) : 0.0F;
    // The last character needs only its 5-pixel glyph, not the full 6-pixel advance.
    return static_cast<std::size_t>(
        std::max(0.0F, (width - extra + glyphScale) / (6.0F * glyphScale)));
}

memory::String Typography::Fit(std::string_view text, TextRole role, float maxWidth) const
{
    const std::size_t columns = Columns(maxWidth, role);
    if (text.size() <= columns)
    {
        return memory::String(text);
    }
    if (columns <= 3U)
    {
        return memory::String(text.substr(0, columns));
    }
    memory::String result(text.substr(0, columns - 3U));
    while (!result.empty() && result.back() == ' ')
    {
        result.pop_back();
    }
    result += "...";
    return result;
}

Color Typography::Tint(TextRole role, Color color) const
{
    color.a *= StyleFor(role).opacity;
    return color;
}

void Typography::Draw(Renderer2D& renderer, float x, float y, std::string_view text, TextRole role,
                      Color color) const
{
    renderer.DrawText(x, y, GlyphScale(role), text, Tint(role, color), StyleFor(role).weight);
}

void Typography::DrawCentered(Renderer2D& renderer, float x, float y, float height,
                              std::string_view text, TextRole role, Color color) const
{
    Draw(renderer, x, y + (height - Height(role)) * 0.5F, text, role, color);
}
} // namespace gba
