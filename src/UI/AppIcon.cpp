#include "UI/AppIcon.hpp"

#include "UI/Animation.hpp"
#include "UI/UI.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace gba
{
namespace
{
// The design is laid out on a 64 x 64 grid and scaled to the requested size.
constexpr float designSize = 64.0F;
// Samples per pixel along each axis; the coverage of each shape is their average.
constexpr int samplesPerAxis = 4;
// Below this size the speaker grille, power light, sun, and Start and Select buttons would
// blur into noise, so they are left out.
constexpr int detailedMinimumSize = 28;

struct Point
{
    float x;
    float y;
};

[[nodiscard]] bool InRoundedRect(Point point, float x, float y, float width, float height,
                                 float radius)
{
    if (point.x < x || point.y < y || point.x > x + width || point.y > y + height)
    {
        return false;
    }
    const float nearestX = std::clamp(point.x, x + radius, x + width - radius);
    const float nearestY = std::clamp(point.y, y + radius, y + height - radius);
    const float dx = point.x - nearestX;
    const float dy = point.y - nearestY;
    return dx * dx + dy * dy <= radius * radius;
}

[[nodiscard]] bool InCircle(Point point, float x, float y, float radius)
{
    const float dx = point.x - x;
    const float dy = point.y - y;
    return dx * dx + dy * dy <= radius * radius;
}

[[nodiscard]] float Cross(Point a, Point b, Point point)
{
    return (b.x - a.x) * (point.y - a.y) - (b.y - a.y) * (point.x - a.x);
}

[[nodiscard]] bool InTriangle(Point point, Point a, Point b, Point c)
{
    const float ab = Cross(a, b, point);
    const float bc = Cross(b, c, point);
    const float ca = Cross(c, a, point);
    return (ab >= 0.0F && bc >= 0.0F && ca >= 0.0F) || (ab <= 0.0F && bc <= 0.0F && ca <= 0.0F);
}

// The color of the topmost part at a point on the design grid, or nullptr outside the tile.
[[nodiscard]] const Color* PaintAt(Point point, const AppIconColors& colors, bool detailed)
{
    if (!InRoundedRect(point, 0.0F, 0.0F, designSize, designSize, 13.0F))
    {
        return nullptr;
    }
    const Color* paint = &colors.outline;
    if (InRoundedRect(point, 1.5F, 1.5F, designSize - 3.0F, designSize - 3.0F, 11.5F))
    {
        paint = &colors.tile;
    }
    if (!InRoundedRect(point, 11.0F, 5.0F, 42.0F, 54.0F, 6.5F))
    {
        return paint;
    }
    paint = &colors.body;
    // Power light and speaker grille above the screen.
    if (detailed && InRoundedRect(point, 15.0F, 9.5F, 2.6F, 2.6F, 0.8F))
    {
        return &colors.buttonB;
    }
    if (detailed && (InRoundedRect(point, 27.5F, 9.0F, 9.0F, 1.4F, 0.7F) ||
                     InRoundedRect(point, 27.5F, 11.6F, 9.0F, 1.4F, 0.7F)))
    {
        return &colors.detail;
    }
    if (InRoundedRect(point, 17.5F, 15.0F, 29.0F, 20.0F, 3.0F))
    {
        paint = &colors.bezel;
        if (InRoundedRect(point, 20.0F, 17.5F, 24.0F, 15.0F, 1.5F))
        {
            paint = &colors.screen;
            if (detailed && InCircle(point, 25.0F, 22.0F, 2.3F))
            {
                paint = &colors.sun;
            }
            if (InTriangle(point, {19.0F, 33.0F}, {28.5F, 24.0F}, {38.0F, 33.0F}))
            {
                paint = &colors.farHill;
            }
            if (InTriangle(point, {26.0F, 33.0F}, {36.5F, 21.5F}, {47.0F, 33.0F}))
            {
                paint = &colors.nearHill;
            }
        }
        return paint;
    }
    // Direction pad, the A and B buttons, and Start and Select.
    if (InRoundedRect(point, 22.5F, 42.8F, 10.4F, 3.6F, 0.9F) ||
        InRoundedRect(point, 25.9F, 39.4F, 3.6F, 10.4F, 0.9F))
    {
        return &colors.pad;
    }
    if (InCircle(point, 40.5F, 41.0F, 2.9F))
    {
        return &colors.buttonA;
    }
    if (InCircle(point, 45.5F, 46.5F, 2.9F))
    {
        return &colors.buttonB;
    }
    if (detailed && (InRoundedRect(point, 27.0F, 53.0F, 6.0F, 1.6F, 0.8F) ||
                     InRoundedRect(point, 35.0F, 53.0F, 6.0F, 1.6F, 0.8F)))
    {
        return &colors.detail;
    }
    return paint;
}

[[nodiscard]] std::uint8_t ToByte(float value)
{
    return static_cast<std::uint8_t>(std::lround(std::clamp(value, 0.0F, 1.0F) * 255.0F));
}
} // namespace

AppIconColors AppIconColorsFor(const UITheme& theme)
{
    using animation::Lerp;
    // The console body uses the text color so it stands out against the theme's canvas, and
    // the screen and buttons use the accent colors.
    const Color body = Lerp(theme.text, theme.panel, 0.12F);
    return {.tile = theme.canvas,
            .outline = theme.border,
            .body = body,
            .bezel = theme.canvas,
            .screen = Lerp(theme.canvas, theme.accent, 0.28F),
            .farHill = Lerp(theme.accent, theme.canvas, 0.35F),
            .nearHill = theme.accent,
            .sun = theme.borderSelected,
            .pad = theme.canvas,
            .buttonA = theme.accent,
            .buttonB = theme.borderSelected,
            .detail = Lerp(body, theme.canvas, 0.45F)};
}

memory::Vector<std::uint8_t> RenderAppIcon(int size, const AppIconColors& colors, PixelOrder order)
{
    const int pixels = std::max(1, size);
    memory::Vector<std::uint8_t> image(
        static_cast<std::size_t>(pixels) * static_cast<std::size_t>(pixels) * 4U, 0U);
    const float step = designSize / static_cast<float>(pixels * samplesPerAxis);
    constexpr float sampleCount = samplesPerAxis * samplesPerAxis;
    const bool detailed = pixels >= detailedMinimumSize;
    for (int y = 0; y < pixels; ++y)
    {
        for (int x = 0; x < pixels; ++x)
        {
            // Average the premultiplied color of every sample in the pixel.
            float red = 0.0F, green = 0.0F, blue = 0.0F, alpha = 0.0F;
            for (int sy = 0; sy < samplesPerAxis; ++sy)
            {
                for (int sx = 0; sx < samplesPerAxis; ++sx)
                {
                    const Point point{(static_cast<float>(x * samplesPerAxis + sx) + 0.5F) * step,
                                      (static_cast<float>(y * samplesPerAxis + sy) + 0.5F) * step};
                    const Color* paint = PaintAt(point, colors, detailed);
                    if (paint != nullptr)
                    {
                        red += paint->r * paint->a;
                        green += paint->g * paint->a;
                        blue += paint->b * paint->a;
                        alpha += paint->a;
                    }
                }
            }
            const std::size_t offset =
                (static_cast<std::size_t>(y) * static_cast<std::size_t>(pixels) +
                 static_cast<std::size_t>(x)) *
                4U;
            if (alpha <= 0.0F)
            {
                continue;
            }
            // Back to straight alpha.
            const std::array<std::uint8_t, 3> rgb{ToByte(red / alpha), ToByte(green / alpha),
                                                  ToByte(blue / alpha)};
            image[offset] = order == PixelOrder::Rgba ? rgb[0] : rgb[2];
            image[offset + 1U] = rgb[1];
            image[offset + 2U] = order == PixelOrder::Rgba ? rgb[2] : rgb[0];
            image[offset + 3U] = ToByte(alpha / sampleCount);
        }
    }
    return image;
}
} // namespace gba
