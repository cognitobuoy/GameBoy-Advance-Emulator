#pragma once

#include "MemoryArena.hpp"
#include "UI/Color.hpp"

#include <cstdint>

namespace gba
{
struct UITheme;

// The colors of each part of the app icon: a handheld console on a rounded tile.
struct AppIconColors
{
    Color tile;
    Color outline;
    Color body;
    Color bezel;
    Color screen;
    Color farHill;
    Color nearHill;
    Color sun;
    Color pad;
    Color buttonA;
    Color buttonB;
    Color detail;

    [[nodiscard]] bool operator==(const AppIconColors&) const = default;
};

// The icon colors for a theme, so the icon matches the rest of the interface.
[[nodiscard]] AppIconColors AppIconColorsFor(const UITheme& theme);

enum class PixelOrder : std::uint8_t
{
    // Red, green, blue, alpha: GLFW window icons.
    Rgba,
    // Blue, green, red, alpha: Renderer2D textures and Win32 icons.
    Bgra
};

// Draws the icon at size x size pixels, anti-aliased, with straight alpha and the top row
// first. Pixels outside the tile's rounded corners are transparent.
[[nodiscard]] memory::Vector<std::uint8_t> RenderAppIcon(int size, const AppIconColors& colors,
                                                         PixelOrder order = PixelOrder::Rgba);
} // namespace gba
