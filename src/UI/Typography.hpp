#pragma once

#include "MemoryArena.hpp"
#include "UI/Color.hpp"
#include "UI/Renderer2D.hpp"

#include <cstdint>
#include <string_view>

namespace gba
{
// The text roles every screen draws with, from the largest to the smallest.
enum class TextRole : std::uint8_t
{
    // Page titles.
    Heading1,
    // Section titles and large values.
    Heading2,
    // Names of things: games, panels, dialog titles.
    Title,
    // Running text and field values.
    Body,
    // Buttons, chips, key caps, and field labels.
    Label,
    // Secondary details, hints, and footers.
    Caption
};

// How a role looks: glyph scale at a UI scale of 1, weight, and opacity applied to the color.
struct TextStyle
{
    float size{1.0F};
    FontWeight weight{FontWeight::Regular};
    float opacity{1.0F};
    // Distance between wrapped lines, in glyph pixels.
    float lineSpacing{10.0F};
};

[[nodiscard]] TextStyle StyleFor(TextRole role);

// Text metrics and drawing for one UI scale. Glyph scales are rounded to whole pixels so the
// 5x7 bitmap font stays crisp, with a minimum of one pixel.
struct Typography
{
    float scale{1.0F};

    [[nodiscard]] float GlyphScale(TextRole role) const;
    // Height of a line of capital letters.
    [[nodiscard]] float Height(TextRole role) const;
    // Distance from one wrapped line to the next.
    [[nodiscard]] float LineHeight(TextRole role) const;
    [[nodiscard]] float Width(std::string_view text, TextRole role) const;
    // How many characters fit in width.
    [[nodiscard]] std::size_t Columns(float width, TextRole role) const;
    // text, shortened with "..." when it is wider than maxWidth.
    [[nodiscard]] memory::String Fit(std::string_view text, TextRole role, float maxWidth) const;
    // color with the role's opacity applied.
    [[nodiscard]] Color Tint(TextRole role, Color color) const;
    void Draw(Renderer2D& renderer, float x, float y, std::string_view text, TextRole role,
              Color color) const;
    // Draws text vertically centered in a box of the given height.
    void DrawCentered(Renderer2D& renderer, float x, float y, float height, std::string_view text,
                      TextRole role, Color color) const;
};
} // namespace gba
