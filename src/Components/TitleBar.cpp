#include "Components/TitleBar.hpp"

#include "UI/Renderer2D.hpp"
#include "UI/UI.hpp"

#include <algorithm>
#include <cmath>

namespace gba::components
{
namespace
{
enum class TitleBarButton : int
{
    Minimize,
    Maximize,
    Close
};

[[nodiscard]] ResizeEdge GetResizeEdge(float x, float y, float width, float height)
{
    const float border = static_cast<float>(Window::resizeBorderWidth);
    const bool left = x < border;
    const bool right = x >= width - border;
    const bool top = y < border;
    const bool bottom = y >= height - border;
    if (top && left)
    {
        return ResizeEdge::TopLeft;
    }
    if (top && right)
    {
        return ResizeEdge::TopRight;
    }
    if (bottom && left)
    {
        return ResizeEdge::BottomLeft;
    }
    if (bottom && right)
    {
        return ResizeEdge::BottomRight;
    }
    if (top)
    {
        return ResizeEdge::Top;
    }
    if (right)
    {
        return ResizeEdge::Right;
    }
    if (bottom)
    {
        return ResizeEdge::Bottom;
    }
    if (left)
    {
        return ResizeEdge::Left;
    }
    return ResizeEdge::NoEdge;
}

[[nodiscard]] float ControlRight(float width, float scaleX, bool isWindows)
{
    return isWindows ? width : width - static_cast<float>(Window::resizeBorderWidth) * scaleX;
}

[[nodiscard]] int ButtonAt(float x, float y, float width, float height, float scaleX,
                           bool isWindows)
{
    if (y < 0.0F || y >= height)
    {
        return -1;
    }
    const float buttonWidth = static_cast<float>(Window::titleBarButtonWidth) * scaleX;
    const float buttonGroupWidth = static_cast<float>(Window::titleBarButtonCount) * buttonWidth;
    const float firstButton = ControlRight(width, scaleX, isWindows) - buttonGroupWidth;
    if (x < firstButton || x >= firstButton + buttonGroupWidth)
    {
        return -1;
    }
    return static_cast<int>((x - firstButton) / buttonWidth);
}
} // namespace

float BadgeSize(const UITheme& theme, const TitleBarInput& input)
{
    return std::round(theme.titleBarBadgeSize * std::min(input.scaleX, input.scaleY));
}

TitleBarResult DrawTitleBar(Renderer2D& renderer, const UITheme& theme, std::string_view title,
                            GLuint badge, const TitleBarInput& input)
{
    TitleBarResult result;
    result.height = static_cast<float>(Window::titleBarHeight) * input.scaleY;
    if (!input.isWindows)
    {
        result.resizeEdge = GetResizeEdge(input.mouseX / input.scaleX, input.mouseY / input.scaleY,
                                          input.width / input.scaleX, input.height / input.scaleY);
    }

    const auto buttonCount = static_cast<float>(Window::titleBarButtonCount);
    const float buttonWidth = static_cast<float>(Window::titleBarButtonWidth) * input.scaleX;
    const float controlRight = ControlRight(input.width, input.scaleX, input.isWindows);
    const float lineWidth =
        std::max(theme.minimumDrawLineWidth, std::min(input.scaleX, input.scaleY));
    const float iconScale = std::min(input.scaleX, input.scaleY);
    const float centerY = result.height * 0.5F;

    renderer.DrawQuad(0.0F, 0.0F, input.width, result.height, theme.panel);
    renderer.DrawQuad(0.0F, result.height - lineWidth, input.width, lineWidth, theme.border);
    if (badge != 0)
    {
        // Whole-pixel size and position keep the unsmoothed icon texture crisp.
        const float badgeSize = BadgeSize(theme, input);
        renderer.DrawImage(badge, std::round(theme.titleBarBadgeLeftInset * input.scaleX),
                           std::round(centerY - badgeSize * 0.5F), badgeSize, badgeSize);
    }
    const float textWidth = std::max(0.0F, controlRight - buttonCount * buttonWidth -
                                               theme.titleBarTextRightReserve * input.scaleX);
    // The title bar follows the display's DPI scale, not the chosen text size.
    const Typography type{iconScale};
    const float textX = theme.titleBarTextLeftInset * input.scaleX;
    type.DrawCentered(renderer, textX, 0.0F, result.height,
                      type.Fit(title, TextRole::Label, std::max(0.0F, textWidth - textX)),
                      TextRole::Label, theme.text);

    for (int button = 0; button < Window::titleBarButtonCount; ++button)
    {
        const float x =
            controlRight - static_cast<float>(Window::titleBarButtonCount - button) * buttonWidth;
        const bool hovered = input.mouseX >= x && input.mouseX < x + buttonWidth &&
                             input.mouseY >= 0.0F && input.mouseY < result.height;
        const auto titleBarButton = static_cast<TitleBarButton>(button);
        const Color hoverColor =
            titleBarButton == TitleBarButton::Close ? theme.borderSelected : theme.cardSelected;
        if (hovered)
        {
            renderer.DrawQuad(x, 0.0F, buttonWidth, result.height, hoverColor);
        }
        const Color iconColor =
            hovered && titleBarButton == TitleBarButton::Close ? theme.accentText : theme.text;
        const float centerX = x + buttonWidth * 0.5F;
        const float iconRadius = theme.titleBarIconRadius * iconScale;
        const float thickness =
            std::max(theme.minimumDrawLineWidth, theme.titleBarIconThickness * iconScale);
        if (titleBarButton == TitleBarButton::Minimize)
        {
            renderer.DrawLine(centerX - iconRadius, centerY + iconRadius, centerX + iconRadius,
                              centerY + iconRadius, thickness, iconColor);
        }
        else if (titleBarButton == TitleBarButton::Maximize)
        {
            const float offset = input.maximized ? theme.titleBarMaximizeOffset * iconScale : 0.0F;
            renderer.DrawLine(centerX - iconRadius + offset, centerY - iconRadius + offset,
                              centerX + iconRadius + offset, centerY - iconRadius + offset,
                              thickness, iconColor);
            renderer.DrawLine(centerX + iconRadius + offset, centerY - iconRadius + offset,
                              centerX + iconRadius + offset, centerY + iconRadius + offset,
                              thickness, iconColor);
            renderer.DrawLine(centerX + iconRadius + offset, centerY + iconRadius + offset,
                              centerX - iconRadius + offset, centerY + iconRadius + offset,
                              thickness, iconColor);
            renderer.DrawLine(centerX - iconRadius + offset, centerY + iconRadius + offset,
                              centerX - iconRadius + offset, centerY - iconRadius + offset,
                              thickness, iconColor);
            if (input.maximized)
            {
                renderer.DrawLine(centerX - iconRadius, centerY - iconRadius,
                                  centerX + iconRadius - theme.titleBarMaximizeOffset * iconScale,
                                  centerY - iconRadius, thickness, iconColor);
                renderer.DrawLine(centerX - iconRadius, centerY - iconRadius, centerX - iconRadius,
                                  centerY + iconRadius - theme.titleBarMaximizeOffset * iconScale,
                                  thickness, iconColor);
            }
        }
        else
        {
            renderer.DrawLine(centerX - iconRadius, centerY - iconRadius, centerX + iconRadius,
                              centerY + iconRadius, thickness, iconColor);
            renderer.DrawLine(centerX + iconRadius, centerY - iconRadius, centerX - iconRadius,
                              centerY + iconRadius, thickness, iconColor);
        }
    }

    if (input.mouseClicked && !input.isWindows && result.resizeEdge != ResizeEdge::NoEdge)
    {
        result.action = TitleBarAction::Resize;
    }
    else if (input.mouseClicked && input.mouseY >= 0.0F && input.mouseY < result.height)
    {
        const int button = ButtonAt(input.mouseX, input.mouseY, input.width, result.height,
                                    input.scaleX, input.isWindows);
        result.action =
            button == static_cast<int>(TitleBarButton::Minimize)   ? TitleBarAction::Minimize
            : button == static_cast<int>(TitleBarButton::Maximize) ? TitleBarAction::ToggleMaximize
            : button == static_cast<int>(TitleBarButton::Close)    ? TitleBarAction::Close
                                                                   : TitleBarAction::Move;
    }
    return result;
}
} // namespace gba::components
