#include "UI.hpp"

#include <algorithm>

namespace gba
{
void UI::BeginFrame(float mouseX, float mouseY, bool mousePressed, float viewportWidth,
                    float viewportHeight)
{
    mouseX_ = mouseX;
    mouseY_ = mouseY;
    mousePressed_ = mousePressed;
    mouseClicked_ = mousePressed && !previousMousePressed_;
    previousMousePressed_ = mousePressed;
    if (!mousePressed_)
    {
        scrollBarDragging_ = false;
    }
    viewportWidth_ = viewportWidth;
    viewportHeight_ = viewportHeight;
    stack_.clear();
}

void UI::BeginRoot(FlexDirection direction, float padding, float gap, Color background,
                   float margin, float radius)
{
    const float width = std::max(0.0F, viewportWidth_ - 2.0F * margin);
    const float height = std::max(0.0F, viewportHeight_ - 2.0F * margin);
    BeginContainer(margin, margin, width, height, direction, gap, padding, background, radius);
}

void UI::BeginContainer(float x, float y, float width, float height, FlexDirection direction,
                        float gap, float padding, Color background, float radius, Insets margin,
                        Color borderColor, float borderWidth)
{
    float boxX = x + margin.left;
    float boxY = y + margin.top;
    float boxWidth = std::max(0.0F, width - margin.left - margin.right);
    float boxHeight = std::max(0.0F, height - margin.top - margin.bottom);
    if (!stack_.empty())
    {
        [[maybe_unused]] const bool hasSpace = NextRect(width, height, margin, boxX, boxY);
    }
    if (borderWidth > 0.0F && borderColor.a > 0.0F)
    {
        renderer_.DrawRoundedQuad(boxX, boxY, boxWidth, boxHeight, radius, borderColor);
    }
    if (background.a > 0.0F)
    {
        renderer_.DrawRoundedQuad(boxX + borderWidth, boxY + borderWidth,
                                  std::max(0.0F, boxWidth - 2.0F * borderWidth),
                                  std::max(0.0F, boxHeight - 2.0F * borderWidth),
                                  std::max(0.0F, radius - borderWidth), background);
    }
    const float contentX = boxX + borderWidth + padding;
    const float contentY = boxY + borderWidth + padding;
    stack_.push_back({contentX, contentY, std::max(0.0F, boxWidth - 2.0F * (padding + borderWidth)),
                      std::max(0.0F, boxHeight - 2.0F * (padding + borderWidth)), contentX,
                      contentY, gap, padding, direction});
}

void UI::EndContainer()
{
    if (!stack_.empty())
    {
        const auto container = stack_.back();
        stack_.pop_back();
        if (container.scrollArea)
        {
            const auto scrollBar = CalculateScrollBar(
                container.x, container.scrollViewportY, container.scrollViewportWidth,
                container.scrollViewportHeight, container.contentHeight, container.scrollOffset);
            if (scrollBar.visible)
            {
                auto trackColor = theme_.border;
                trackColor.a *= 0.35F;
                renderer_.DrawRoundedQuad(scrollBar.trackX, scrollBar.trackY, scrollBar.trackWidth,
                                          scrollBar.trackHeight, scrollBar.trackWidth * 0.5F,
                                          trackColor);
                renderer_.DrawRoundedQuad(scrollBar.trackX, scrollBar.thumbY, scrollBar.trackWidth,
                                          scrollBar.thumbHeight, scrollBar.trackWidth * 0.5F,
                                          theme_.accent);
            }
            renderer_.Flush();
            glDisable(GL_SCISSOR_TEST);
        }
    }
}

float UI::BeginScrollArea(float height, float contentHeight, float& scrollOffset)
{
    if (stack_.empty())
    {
        return 0.0F;
    }
    auto& parent = stack_.back();
    float x = parent.cursorX;
    float y = parent.cursorY;
    const float viewportWidth = parent.width;
    parent.cursorY += height + parent.gap;
    const auto scrollBar =
        CalculateScrollBar(x, y, viewportWidth, height, contentHeight, scrollOffset);
    if (!scrollBar.visible)
    {
        scrollBarDragging_ = false;
    }
    else
    {
        const bool pointerOverTrack =
            mouseX_ >= scrollBar.trackX && mouseX_ <= scrollBar.trackX + scrollBar.trackWidth &&
            mouseY_ >= scrollBar.trackY && mouseY_ <= scrollBar.trackY + scrollBar.trackHeight;
        if (mouseClicked_ && pointerOverTrack)
        {
            scrollBarDragging_ = true;
            const bool pointerOverThumb =
                mouseY_ >= scrollBar.thumbY && mouseY_ <= scrollBar.thumbY + scrollBar.thumbHeight;
            scrollBarDragOffset_ =
                pointerOverThumb ? mouseY_ - scrollBar.thumbY : scrollBar.thumbHeight * 0.5F;
        }
        if (scrollBarDragging_ && mousePressed_)
        {
            const float thumbY = std::clamp(mouseY_ - scrollBarDragOffset_, scrollBar.trackY,
                                            scrollBar.trackY + scrollBar.thumbTravel);
            scrollOffset =
                ((thumbY - scrollBar.trackY) / scrollBar.thumbTravel) * scrollBar.maxOffset;
        }
        if (scrollBarDragging_ || (mouseClicked_ && pointerOverTrack))
        {
            mousePressed_ = false;
            mouseClicked_ = false;
        }
    }
    const int scissorX = static_cast<int>(std::max(0.0F, x));
    const int scissorY = static_cast<int>(std::max(0.0F, viewportHeight_ - y - height));
    const int scissorWidth =
        static_cast<int>(std::max(0.0F, std::min(viewportWidth, viewportWidth_ - x)));
    const int scissorHeight =
        static_cast<int>(std::max(0.0F, std::min(height, viewportHeight_ - y)));
    renderer_.Flush();
    glEnable(GL_SCISSOR_TEST);
    glScissor(scissorX, scissorY, scissorWidth, scissorHeight);
    scrollOffset = std::clamp(scrollOffset, 0.0F, std::max(0.0F, contentHeight - height));
    const float boundedScrollOffset = scrollOffset;
    const float contentY = y - boundedScrollOffset;
    const float contentWidth = std::max(0.0F, viewportWidth - scrollBar.contentGutter);
    stack_.push_back({x, contentY, contentWidth, contentHeight, x, contentY, parent.gap, 0.0F,
                      FlexDirection::Column, true, y, height, contentHeight, boundedScrollOffset,
                      viewportWidth});
    return contentWidth;
}

UI::ScrollBarGeometry UI::CalculateScrollBar(float x, float y, float width, float viewportHeight,
                                             float contentHeight, float scrollOffset) const
{
    ScrollBarGeometry geometry;
    if (contentHeight <= viewportHeight || viewportHeight <= 0.0F || width <= 0.0F)
    {
        return geometry;
    }

    const float scale = std::max(0.5F, theme_.componentScale);
    geometry.trackWidth = std::min(width, 8.0F * scale);
    const float trackInset = 4.0F * scale;
    geometry.contentGutter = geometry.trackWidth + trackInset;
    geometry.trackX = std::max(x, x + width - geometry.trackWidth - trackInset);
    geometry.trackY = y;
    geometry.trackHeight = viewportHeight;
    geometry.maxOffset = contentHeight - viewportHeight;
    const float minimumThumbHeight = std::min(viewportHeight * 0.8F, 24.0F * scale);
    geometry.thumbHeight =
        std::min(viewportHeight,
                 std::max(minimumThumbHeight, viewportHeight * viewportHeight / contentHeight));
    geometry.thumbTravel = viewportHeight - geometry.thumbHeight;
    const float boundedOffset = std::clamp(scrollOffset, 0.0F, geometry.maxOffset);
    geometry.thumbY =
        y + (geometry.maxOffset > 0.0F ? boundedOffset / geometry.maxOffset * geometry.thumbTravel
                                       : 0.0F);
    geometry.visible = true;
    return geometry;
}

bool UI::NextFlexRect(float width, float height, float grow, Insets margin, float& x, float& y,
                      float& resolvedWidth, float& resolvedHeight)
{
    if (stack_.empty())
    {
        return false;
    }
    auto& parent = stack_.back();
    const bool column = parent.direction == FlexDirection::Column;
    const float mainAvailable = column ? parent.y + parent.height - parent.cursorY
                                       : parent.x + parent.width - parent.cursorX;
    if (column)
    {
        resolvedHeight =
            height == 0.0F ? std::max(0.0F, mainAvailable - margin.top - margin.bottom) : height;
        resolvedWidth =
            width == 0.0F ? std::max(0.0F, parent.width - margin.left - margin.right) : width;
    }
    else
    {
        resolvedWidth =
            width == 0.0F ? std::max(0.0F, mainAvailable - margin.left - margin.right) : width;
        resolvedHeight =
            height == 0.0F ? std::max(0.0F, parent.height - margin.top - margin.bottom) : height;
    }
    if (grow > 0.0F)
    {
        const float mainBasis = column ? resolvedHeight : resolvedWidth;
        const float extra =
            std::max(0.0F, mainAvailable - mainBasis -
                               (column ? margin.top + margin.bottom : margin.left + margin.right));
        if (column)
        {
            resolvedHeight += extra * grow;
        }
        else
        {
            resolvedWidth += extra * grow;
        }
    }
    x = parent.cursorX + margin.left;
    y = parent.cursorY + margin.top;
    if (column)
    {
        parent.cursorY += margin.top + resolvedHeight + margin.bottom + parent.gap;
    }
    else
    {
        parent.cursorX += margin.left + resolvedWidth + margin.right + parent.gap;
    }
    return true;
}

void UI::BeginFlexContainer(FlexDirection direction, float width, float height, float gap,
                            float padding, Color background, float radius, float flexGrow,
                            Insets margin, Color borderColor, float borderWidth)
{
    float x = 0.0F, y = 0.0F, resolvedWidth = width, resolvedHeight = height;
    if (!NextFlexRect(width, height, flexGrow, margin, x, y, resolvedWidth, resolvedHeight))
    {
        return;
    }
    if (borderWidth > 0.0F && borderColor.a > 0.0F)
    {
        renderer_.DrawRoundedQuad(x, y, resolvedWidth, resolvedHeight, radius, borderColor);
    }
    if (background.a > 0.0F)
    {
        renderer_.DrawRoundedQuad(x + borderWidth, y + borderWidth,
                                  std::max(0.0F, resolvedWidth - 2.0F * borderWidth),
                                  std::max(0.0F, resolvedHeight - 2.0F * borderWidth),
                                  std::max(0.0F, radius - borderWidth), background);
    }
    const float contentX = x + borderWidth + padding;
    const float contentY = y + borderWidth + padding;
    stack_.push_back({contentX, contentY,
                      std::max(0.0F, resolvedWidth - 2.0F * (padding + borderWidth)),
                      std::max(0.0F, resolvedHeight - 2.0F * (padding + borderWidth)), contentX,
                      contentY, gap, padding, direction});
}

void UI::Image(GLuint texture, float width, float height, Insets margin)
{
    float x = 0.0F, y = 0.0F;
    if (NextRect(width, height, margin, x, y))
    {
        renderer_.DrawImage(texture, x, y, width, height);
    }
}

bool UI::NextRect(float width, float height, Insets margin, float& x, float& y)
{
    if (stack_.empty())
    {
        return false;
    }
    auto& parent = stack_.back();
    x = parent.cursorX + margin.left;
    y = parent.cursorY + margin.top;
    if (parent.direction == FlexDirection::Column)
    {
        parent.cursorY += margin.top + height + margin.bottom + parent.gap;
    }
    else
    {
        parent.cursorX += margin.left + width + margin.right + parent.gap;
    }
    return true;
}

void UI::Text(std::string_view value, float height, float scale, Color color, Insets margin)
{
    if (stack_.empty())
    {
        return;
    }
    float x = 0.0F, y = 0.0F;
    auto& parent = stack_.back();
    if (!NextRect(parent.width - margin.left - margin.right, height, margin, x, y))
    {
        return;
    }

    const float maxChars =
        std::max(1.0F, (parent.width - margin.left - margin.right) / (6.0F * scale));
    const std::size_t columns = static_cast<std::size_t>(maxChars);
    textLines_.clear();
    std::size_t paragraphStart = 0;
    while (paragraphStart <= value.size())
    {
        const auto newline = value.find('\n', paragraphStart);
        const std::size_t paragraphEnd = newline == std::string_view::npos ? value.size() : newline;
        std::size_t cursor = paragraphStart;
        while (cursor < paragraphEnd)
        {
            while (cursor < paragraphEnd && value[cursor] == ' ')
            {
                ++cursor;
            }
            if (cursor == paragraphEnd)
            {
                break;
            }
            const std::size_t lineBegin = cursor;
            std::size_t lineEnd = lineBegin;
            while (cursor < paragraphEnd)
            {
                const auto wordEndPos = value.find(' ', cursor);
                const std::size_t wordEnd = std::min(
                    paragraphEnd, wordEndPos == std::string_view::npos ? paragraphEnd : wordEndPos);
                const std::size_t wordLength = wordEnd - cursor;
                const std::size_t currentLength = lineEnd - lineBegin;
                if (currentLength != 0 && currentLength + 1 + wordLength > columns)
                {
                    break;
                }
                if (wordLength > columns && currentLength == 0)
                {
                    lineEnd = cursor + columns;
                    cursor = lineEnd;
                    break;
                }
                lineEnd = wordEnd;
                cursor = wordEnd;
                if (cursor < paragraphEnd && value[cursor] == ' ')
                {
                    ++cursor;
                }
                if (lineEnd - lineBegin >= columns)
                {
                    break;
                }
            }
            if (lineEnd == lineBegin)
            {
                lineEnd = std::min(paragraphEnd, lineBegin + columns);
            }
            textLines_.push_back(value.substr(lineBegin, lineEnd - lineBegin));
        }
        if (newline == std::string_view::npos)
        {
            break;
        }
        paragraphStart = newline + 1;
        if (paragraphStart == value.size())
        {
            textLines_.emplace_back();
        }
    }

    const float lineHeight = 8.0F * scale;
    const std::size_t maxLines = static_cast<std::size_t>(
        std::max(0.0F, (height - margin.top - margin.bottom) / lineHeight));
    std::size_t lineIndex = 0;
    for (const auto line : textLines_)
    {
        if (lineIndex >= maxLines)
        {
            break;
        }
        renderer_.DrawText(x, y + static_cast<float>(lineIndex) * lineHeight, scale, line, color);
        ++lineIndex;
    }
}

bool UI::Button(std::string_view value, float width, float height, Color color, Color textColor,
                Insets margin)
{
    float x = 0.0F, y = 0.0F;
    if (!NextRect(width, height, margin, x, y))
    {
        return false;
    }
    const bool hovered =
        mouseX_ >= x && mouseX_ <= x + width && mouseY_ >= y && mouseY_ <= y + height;
    renderer_.DrawRoundedQuad(x, y, width, height, theme_.buttonRadius * theme_.componentScale,
                              hovered
                                  ? Color{std::min(1.0F, color.r + theme_.hoverBrightness),
                                          std::min(1.0F, color.g + theme_.hoverBrightness),
                                          std::min(1.0F, color.b + theme_.hoverBrightness), color.a}
                                  : color);
    const float textWidth = static_cast<float>(value.size()) * 6.0F * 1.4F * theme_.textScale;
    renderer_.DrawText(x + std::max(7.0F * theme_.componentScale, (width - textWidth) * 0.5F),
                       y + (height - 10.0F * theme_.textScale) * 0.5F, 1.4F * theme_.textScale,
                       value, textColor);
    return hovered && mouseClicked_;
}

bool UI::FlexButton(std::string_view value, float basis, float height, float flexGrow, Color color,
                    Color textColor, Insets margin)
{
    return FlexButtonImpl(value, basis, height, flexGrow, color, textColor, margin, false, false);
}

bool UI::FlexButtonWithChevron(std::string_view value, float basis, float height, float flexGrow,
                               Color color, Color textColor, bool chevronUp, Insets margin)
{
    return FlexButtonImpl(value, basis, height, flexGrow, color, textColor, margin, true,
                          chevronUp);
}

bool UI::FlexButtonImpl(std::string_view value, float basis, float height, float flexGrow,
                        Color color, Color textColor, Insets margin, bool showChevron,
                        bool chevronUp)
{
    float x = 0.0F, y = 0.0F, width = basis, resolvedHeight = height;
    if (!NextFlexRect(basis, height, flexGrow, margin, x, y, width, resolvedHeight))
    {
        return false;
    }
    const bool hovered =
        mouseX_ >= x && mouseX_ <= x + width && mouseY_ >= y && mouseY_ <= y + resolvedHeight;
    renderer_.DrawRoundedQuad(
        x, y, width, resolvedHeight, theme_.buttonRadius * theme_.componentScale,
        hovered ? Color{std::min(1.0F, color.r + theme_.hoverBrightness),
                        std::min(1.0F, color.g + theme_.hoverBrightness),
                        std::min(1.0F, color.b + theme_.hoverBrightness), color.a}
                : color);
    const float textWidth = static_cast<float>(value.size()) * 6.0F * 1.4F * theme_.textScale;
    const float chevronSize =
        showChevron ? std::min(resolvedHeight * 0.48F, 16.0F * theme_.componentScale) : 0.0F;
    const float chevronPadding = showChevron ? 10.0F * theme_.componentScale : 0.0F;
    const float textAreaWidth = std::max(0.0F, width - chevronSize - chevronPadding);
    renderer_.DrawText(x + std::max(7.0F, (textAreaWidth - textWidth) * 0.5F),
                       y + (resolvedHeight - 10.0F * theme_.textScale) * 0.5F,
                       1.4F * theme_.textScale, value, textColor);
    if (showChevron)
    {
        const float iconX = x + width - chevronPadding - chevronSize;
        const float iconY = y + (resolvedHeight - chevronSize) * 0.5F;
        renderer_.DrawBitmapIcon(chevronUp ? BitmapIcon::ChevronUp : BitmapIcon::ChevronDown, iconX,
                                 iconY, chevronSize, textColor);
    }
    return hovered && mouseClicked_;
}
} // namespace gba
