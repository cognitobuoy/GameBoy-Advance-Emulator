#include "UI.hpp"

#include <algorithm>
#include <cmath>

namespace gba
{
UITheme ThemeForDisplay(UITheme theme, float displayScale)
{
    const float scale = std::max(0.5F, std::isfinite(displayScale) ? displayScale : 1.0F);
    theme.componentScale = scale;
    theme.textScale = std::clamp(std::isfinite(theme.textScale) ? theme.textScale : 1.0F,
                                 minimumTextScale, maximumTextScale);
    theme.componentSpacing *= scale;
    theme.componentPadding *= scale;
    theme.margin *= scale;
    theme.radius *= scale;
    theme.borderWidth *= scale;
    // Leave room above and below a button's label however large the text is.
    const float labelHeight = Typography{scale * theme.textScale}.Height(TextRole::Label);
    theme.controlHeight = std::max(theme.controlHeight * scale, labelHeight + 20.0F * scale);
    return theme;
}

void UI::BeginFrame(float mouseX, float mouseY, bool mousePressed, float viewportWidth,
                    float viewportHeight, float deltaSeconds, bool animationsEnabled)
{
    deltaSeconds_ = std::clamp(deltaSeconds, 0.0F, 0.25F);
    time_ += static_cast<double>(deltaSeconds_);
    animations_.BeginFrame(deltaSeconds_, animationsEnabled);
    widgetCounts_.clear();
    pointerCaptured_ = false;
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
    lastRect_ = {boxX, boxY, boxWidth, boxHeight};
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
            lastScrollContentHeight_ =
                std::max(0.0F, container.cursorY - container.contentStartY - container.gap);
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
                      viewportWidth, contentY});
    lastRect_ = {x, y, viewportWidth, height};
    return contentWidth;
}

float UI::ScrollBarGutter() const
{
    // The track, its inset from the right edge, and the gap between it and the content.
    const float scale = std::max(0.5F, theme_.componentScale);
    return (8.0F + 4.0F + theme_.scrollBarGap) * scale;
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
    geometry.contentGutter = std::min(width, ScrollBarGutter());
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
    lastRect_ = {x, y, resolvedWidth, resolvedHeight};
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
    lastRect_ = {x, y, resolvedWidth, resolvedHeight};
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
    lastRect_ = {x, y, width, height};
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

void UI::WrapText(std::string_view value, std::size_t columns) const
{
    columns = std::max<std::size_t>(1U, columns);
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
}

float UI::TextBlockHeight(std::string_view value, TextRole role, float width) const
{
    const Typography type = Type();
    WrapText(value, type.Columns(width, role));
    const auto lines = static_cast<float>(std::max<std::size_t>(1U, textLines_.size()));
    return (lines - 1.0F) * type.LineHeight(role) + type.Height(role);
}

void UI::Text(std::string_view value, TextRole role, Color color, Insets margin)
{
    if (stack_.empty())
    {
        return;
    }
    const float width = std::max(0.0F, stack_.back().width - margin.left - margin.right);
    const float height = TextBlockHeight(value, role, width);
    float x = 0.0F, y = 0.0F;
    if (!NextRect(width, height, margin, x, y))
    {
        return;
    }
    const Typography type = Type();
    const float lineHeight = type.LineHeight(role);
    float lineY = y;
    for (const auto line : textLines_)
    {
        type.Draw(renderer_, x, lineY, line, role, color);
        lineY += lineHeight;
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
    const bool hovered = Hovered({x, y, width, height});
    renderer_.DrawRoundedQuad(x, y, width, height, theme_.buttonRadius * theme_.componentScale,
                              AnimatedFill(WidgetId(value), color, hovered));
    const Typography type = Type();
    const float textWidth = type.Width(value, TextRole::Label);
    type.DrawCentered(renderer_,
                      x + std::max(7.0F * theme_.componentScale, (width - textWidth) * 0.5F), y,
                      height, value, TextRole::Label, textColor);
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
    const bool hovered = Hovered({x, y, width, resolvedHeight});
    renderer_.DrawRoundedQuad(x, y, width, resolvedHeight,
                              theme_.buttonRadius * theme_.componentScale,
                              AnimatedFill(WidgetId(value), color, hovered));
    const Typography type = Type();
    const float textWidth = type.Width(value, TextRole::Label);
    const float chevronSize =
        showChevron ? std::min(resolvedHeight * 0.48F, 16.0F * theme_.componentScale) : 0.0F;
    const float chevronPadding = showChevron ? 10.0F * theme_.componentScale : 0.0F;
    const float textAreaWidth = std::max(0.0F, width - chevronSize - chevronPadding);
    type.DrawCentered(renderer_, x + std::max(7.0F, (textAreaWidth - textWidth) * 0.5F), y,
                      resolvedHeight, value, TextRole::Label, textColor);
    if (showChevron)
    {
        const float iconX = x + width - chevronPadding - chevronSize;
        const float iconY = y + (resolvedHeight - chevronSize) * 0.5F;
        renderer_.DrawBitmapIcon(chevronUp ? BitmapIcon::ChevronUp : BitmapIcon::ChevronDown, iconX,
                                 iconY, chevronSize, textColor);
    }
    return hovered && mouseClicked_;
}

std::uint64_t UI::WidgetId(std::string_view value)
{
    const std::uint64_t base = animation::Hash(value);
    const std::uint32_t occurrence = widgetCounts_[base]++;
    return base ^ (static_cast<std::uint64_t>(occurrence) * 0x9E3779B97F4A7C15ULL);
}

float UI::Animate(std::uint64_t id, float target, float initial)
{
    return animations_.Animate(id, target, theme_.animationRate, initial);
}

float UI::Animate(std::uint64_t id, float target)
{
    return animations_.Animate(id, target, theme_.animationRate);
}

Rect UI::ContainerRect() const
{
    if (stack_.empty())
    {
        return {0.0F, 0.0F, viewportWidth_, viewportHeight_};
    }
    const auto& container = stack_.back();
    return {container.x, container.y, container.width, container.height};
}

bool UI::PointerInClip() const
{
    for (const auto& container : stack_)
    {
        if (container.scrollArea &&
            !Rect{container.x, container.scrollViewportY, container.scrollViewportWidth,
                  container.scrollViewportHeight}
                 .Contains(mouseX_, mouseY_))
        {
            return false;
        }
    }
    return true;
}

void UI::CapturePointer()
{
    if (pointerCaptured_)
    {
        return;
    }
    pointerCaptured_ = true;
    capturedMouseX_ = mouseX_;
    capturedMouseY_ = mouseY_;
    capturedMousePressed_ = mousePressed_;
    capturedMouseClicked_ = mouseClicked_;
    // Far outside any widget, and never pressed.
    mouseX_ = -1.0e9F;
    mouseY_ = -1.0e9F;
    mousePressed_ = false;
    mouseClicked_ = false;
}

void UI::ReleasePointer()
{
    if (!pointerCaptured_)
    {
        return;
    }
    pointerCaptured_ = false;
    mouseX_ = capturedMouseX_;
    mouseY_ = capturedMouseY_;
    mousePressed_ = capturedMousePressed_;
    mouseClicked_ = capturedMouseClicked_;
}

bool UI::Hovered(const Rect& rect) const
{
    return !scrollBarDragging_ && rect.Contains(mouseX_, mouseY_) && PointerInClip();
}

bool UI::Clicked(const Rect& rect) const
{
    return mouseClicked_ && Hovered(rect);
}

void UI::Spacer(float size)
{
    if (stack_.empty())
    {
        return;
    }
    auto& parent = stack_.back();
    if (parent.direction == FlexDirection::Column)
    {
        parent.cursorY += size;
    }
    else
    {
        parent.cursorX += size;
    }
}

Rect UI::Reserve(float width, float height, Insets margin)
{
    float x = 0.0F, y = 0.0F;
    if (!NextRect(width, height, margin, x, y))
    {
        return {};
    }
    return {x, y, width, height};
}

float UI::CursorY() const
{
    return stack_.empty() ? 0.0F : stack_.back().cursorY;
}

Rect UI::RectSince(float startY) const
{
    if (stack_.empty())
    {
        return {};
    }
    const auto& container = stack_.back();
    return {container.x, startY, container.width,
            std::max(0.0F, container.cursorY - container.gap - startY)};
}

float UI::RemainingSpace() const
{
    if (stack_.empty())
    {
        return 0.0F;
    }
    const auto& parent = stack_.back();
    return std::max(0.0F, parent.direction == FlexDirection::Column
                              ? parent.y + parent.height - parent.cursorY
                              : parent.x + parent.width - parent.cursorX);
}

Color UI::AnimatedFill(std::uint64_t id, Color color, bool hovered)
{
    const float hover = Animate(id, hovered ? 1.0F : 0.0F, 0.0F);
    const float press = Animate(id ^ 0x5bd1e995ULL, hovered && mousePressed_ ? 1.0F : 0.0F, 0.0F);
    const Color hoverColor{std::min(1.0F, color.r + theme_.hoverBrightness),
                           std::min(1.0F, color.g + theme_.hoverBrightness),
                           std::min(1.0F, color.b + theme_.hoverBrightness), color.a};
    return animation::Brighten(animation::Lerp(color, hoverColor, hover), -0.12F * press);
}

bool UI::RadioButton(std::string_view label, bool selected, float basis, float height,
                     float flexGrow, Insets margin)
{
    float x = 0.0F, y = 0.0F, width = basis, resolvedHeight = height;
    if (!NextFlexRect(basis, height, flexGrow, margin, x, y, width, resolvedHeight))
    {
        return false;
    }
    const Rect rect{x, y, width, resolvedHeight};
    const bool hovered = Hovered(rect);
    const std::uint64_t id = WidgetId(label);
    const float hover = Animate(id, hovered ? 1.0F : 0.0F, 0.0F);
    const float selection =
        Animate(id ^ 0x2545F4914F6CDD1DULL, selected ? 1.0F : 0.0F, selected ? 1.0F : 0.0F);
    const float scale = theme_.componentScale;
    const float radius = theme_.buttonRadius * scale;
    if (hover > 0.0F)
    {
        renderer_.DrawRoundedQuad(x, y, width, resolvedHeight, radius,
                                  animation::WithOpacity(theme_.cardSelected, hover));
    }
    const Typography type = Type();
    // The dot grows with large text so it stays in proportion to its label.
    const float size = std::min(std::max(theme_.radioSize * scale, type.Height(TextRole::Body)),
                                resolvedHeight * 0.8F);
    const float padding = 10.0F * scale;
    const float circleX = x + padding;
    const float circleY = y + (resolvedHeight - size) * 0.5F;
    const Color ringColor =
        animation::Lerp(animation::Lerp(theme_.border, theme_.borderSelected, hover * 0.5F),
                        theme_.accent, selection);
    renderer_.DrawRoundedQuad(circleX, circleY, size, size, size * 0.5F, theme_.card);
    renderer_.DrawRoundedOutline(circleX, circleY, size, size, size * 0.5F,
                                 std::max(1.5F, 2.0F * scale), ringColor);
    const float dot = size * 0.5F * animation::EaseOutBack(selection);
    if (dot > 0.0F)
    {
        renderer_.DrawRoundedQuad(circleX + (size - dot) * 0.5F, circleY + (size - dot) * 0.5F, dot,
                                  dot, dot * 0.5F, theme_.accent);
    }
    const float textX = circleX + size + padding;
    const auto visible =
        type.Fit(label, TextRole::Body, std::max(0.0F, x + width - padding - textX));
    type.DrawCentered(renderer_, textX, y, resolvedHeight, visible, TextRole::Body,
                      animation::Lerp(theme_.mutedText, theme_.text, std::max(selection, hover)));
    return hovered && mouseClicked_;
}

TextInputEvent UI::TextInput(std::string_view idLabel, TextEdit& edit, std::string_view placeholder,
                             bool focused, float basis, float height, float flexGrow, Insets margin)
{
    float x = 0.0F, y = 0.0F, width = basis, resolvedHeight = height;
    if (!NextFlexRect(basis, height, flexGrow, margin, x, y, width, resolvedHeight))
    {
        return TextInputEvent::None;
    }
    const Rect rect{x, y, width, resolvedHeight};
    const bool hovered = Hovered(rect);
    const std::uint64_t id = WidgetId(idLabel);
    const float hover = Animate(id, hovered ? 1.0F : 0.0F, 0.0F);
    const float focus = Animate(id ^ 0x2545F4914F6CDD1DULL, focused ? 1.0F : 0.0F, 0.0F);
    const float scale = theme_.componentScale;
    const float radius = std::min(theme_.buttonRadius * scale, resolvedHeight * 0.5F);
    const float borderWidth = std::max(1.0F, theme_.borderWidth) + focus * scale;
    if (focus > 0.0F)
    {
        renderer_.DrawShadow(x, y, width, resolvedHeight, radius, 8.0F * scale,
                             animation::WithOpacity(theme_.accent, 0.35F * focus));
    }
    renderer_.DrawRoundedQuad(x, y, width, resolvedHeight, radius, theme_.card);
    renderer_.DrawRoundedOutline(
        x, y, width, resolvedHeight, radius, borderWidth,
        animation::Lerp(theme_.border, theme_.borderSelected, std::max(hover * 0.5F, focus)));

    // The bitmap font is ASCII only, so show other code points as '?' with one column each.
    memory::String display;
    display.reserve(edit.Text().size());
    for (const char character : edit.Text())
    {
        const auto byte = static_cast<unsigned char>(character);
        if ((byte & 0xC0U) == 0x80U)
        {
            continue;
        }
        display.push_back(byte < 0x80U ? character : '?');
    }
    const Typography type = Type();
    const float textScale = type.GlyphScale(TextRole::Body);
    const float advance = 6.0F * textScale;
    const float padding = 12.0F * scale;
    const float textY = y + (resolvedHeight - type.Height(TextRole::Body)) * 0.5F;
    const float textWidth = std::max(0.0F, width - 2.0F * padding);
    const auto visibleColumns = static_cast<std::size_t>(std::max(1.0F, textWidth / advance));
    const std::size_t cursorColumn = edit.CursorColumn();
    auto& firstColumn = textScrollColumns_[id];
    if (cursorColumn < firstColumn)
    {
        firstColumn = cursorColumn;
    }
    else if (cursorColumn >= firstColumn + visibleColumns)
    {
        firstColumn = cursorColumn - visibleColumns + 1U;
    }
    if (display.size() < firstColumn + visibleColumns)
    {
        firstColumn = display.size() >= visibleColumns ? display.size() - visibleColumns + 1U : 0U;
        firstColumn = std::min(firstColumn, cursorColumn);
    }
    if (display.empty())
    {
        const auto shownPlaceholder = placeholder.substr(0, visibleColumns);
        // Same size as typed text so the field does not change size when typing starts.
        type.Draw(renderer_, x + padding, textY, shownPlaceholder, TextRole::Body,
                  animation::WithOpacity(theme_.text, 0.55F - 0.2F * focus));
    }
    else
    {
        type.Draw(renderer_, x + padding, textY,
                  std::string_view(display).substr(firstColumn, visibleColumns), TextRole::Body,
                  theme_.text);
    }
    if (focused)
    {
        // Solid for the first half of each blink period, then a quick fade.
        const float period = std::max(0.1F, theme_.caretBlinkPeriod);
        const float phase =
            static_cast<float>(std::fmod(time_, static_cast<double>(period))) / period;
        const float caretOpacity =
            phase < 0.5F ? 1.0F : std::max(0.0F, 1.0F - (phase - 0.5F) * 6.0F);
        const float caretX =
            x + padding + static_cast<float>(cursorColumn - firstColumn) * advance - textScale;
        const float caretHeight = 10.0F * textScale;
        renderer_.DrawQuad(caretX, y + (resolvedHeight - caretHeight) * 0.5F,
                           std::max(1.0F, 1.5F * scale), caretHeight,
                           animation::WithOpacity(theme_.accent, caretOpacity * focus));
    }

    if (mouseClicked_ && hovered)
    {
        if (!focused)
        {
            return TextInputEvent::Focus;
        }
        const float column = std::max(0.0F, (mouseX_ - x - padding) / advance + 0.5F);
        edit.SetCursorColumn(firstColumn + static_cast<std::size_t>(column));
        return TextInputEvent::None;
    }
    if (mouseClicked_ && focused)
    {
        return TextInputEvent::Blur;
    }
    return TextInputEvent::None;
}
} // namespace gba
