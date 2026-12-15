#pragma once

#include "Window.hpp"

#include <glad/gl.h>

#include <string_view>

namespace gba
{
class Renderer2D;
struct UITheme;

namespace components
{
enum class TitleBarAction
{
    None,
    Minimize,
    ToggleMaximize,
    Close,
    Move,
    Resize
};

struct TitleBarInput
{
    float width;
    float height;
    float scaleX;
    float scaleY;
    float mouseX;
    float mouseY;
    bool mouseClicked;
    bool maximized;
    bool isWindows;
};

struct TitleBarResult
{
    float height{0.0F};
    ResizeEdge resizeEdge{ResizeEdge::NoEdge};
    TitleBarAction action{TitleBarAction::None};
};

// The badge's size in pixels, so callers can make a texture of exactly that size.
[[nodiscard]] float BadgeSize(const UITheme& theme, const TitleBarInput& input);
[[nodiscard]] TitleBarResult DrawTitleBar(Renderer2D& renderer, const UITheme& theme,
                                          std::string_view title, GLuint badge,
                                          const TitleBarInput& input);
} // namespace components
} // namespace gba
