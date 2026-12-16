#pragma once

#include "MemoryArena.hpp"
#include "Renderer2D.hpp"
#include "UI/Animation.hpp"
#include "UI/TextEdit.hpp"
#include "UI/Typography.hpp"

#include <cstdint>
#include <string_view>
#include <vector>

namespace gba
{
enum class FlexDirection
{
    Row,
    Column
};
enum class UIColorTheme
{
    Light,
    CatppuccinMocha,
    Matrix,
    Nightly,
    Xbox
};

struct Rect
{
    float x{0.0F};
    float y{0.0F};
    float width{0.0F};
    float height{0.0F};

    [[nodiscard]] bool Contains(float pointX, float pointY) const
    {
        return pointX >= x && pointX <= x + width && pointY >= y && pointY <= y + height;
    }
};

enum class TextInputEvent
{
    None,
    // The field was clicked while unfocused.
    Focus,
    // The pointer was pressed outside the focused field.
    Blur
};

struct Insets
{
    float top{0.0F};
    float right{0.0F};
    float bottom{0.0F};
    float left{0.0F};
};

struct UITheme
{
    UIColorTheme colorTheme{UIColorTheme::Light};
    Color canvas{244.0F / 255.0F, 246.0F / 255.0F, 250.0F / 255.0F, 1.0F};
    Color panel{1.0F, 1.0F, 1.0F, 1.0F};
    Color card{1.0F, 1.0F, 1.0F, 1.0F};
    Color cardSelected{232.0F / 255.0F, 237.0F / 255.0F, 252.0F / 255.0F, 1.0F};
    Color border{217.0F / 255.0F, 223.0F / 255.0F, 234.0F / 255.0F, 1.0F};
    Color borderSelected{82.0F / 255.0F, 109.0F / 255.0F, 206.0F / 255.0F, 1.0F};
    Color text{32.0F / 255.0F, 40.0F / 255.0F, 58.0F / 255.0F, 1.0F};
    Color mutedText{101.0F / 255.0F, 112.0F / 255.0F, 135.0F / 255.0F, 1.0F};
    Color accent{79.0F / 255.0F, 70.0F / 255.0F, 229.0F / 255.0F, 1.0F};
    Color accentText{1.0F, 1.0F, 1.0F, 1.0F};
    // The current UI scale: the display's pixel density, set by ThemeForDisplay. It never
    // follows the window's size, so a larger window shows more content, not larger controls.
    float componentScale{1.0F};
    // Multiplies the size of every text role; chosen on the Settings page or with font_scale.
    float textScale{1.0F};
    float componentSpacing{16.0F};
    float componentPadding{20.0F};
    // The window's size when the app opens.
    float baseWindowWidth{960.0F};
    float baseWindowHeight{700.0F};
    float margin{24.0F};
    float radius{8.0F};
    float borderWidth{1.0F};
    float controlHeight{40.0F};
    float buttonRadius{8.0F};
    float hoverBrightness{0.05F};
    float scrollWheelStep{48.0F};
    // Space between scrolled content and the scroll bar, at a component scale of 1.
    float scrollBarGap{10.0F};
    float cardGapFactor{0.5F};
    float cardPaddingFactor{0.5F};
    float dropdownPaddingFactor{0.25F};
    float dropdownGapFactor{0.15F};
    float dropdownOuterPaddingFactor{2.0F};
    float titleBarBadgeSize{22.0F};
    float titleBarBadgeLeftInset{10.0F};
    float titleBarTextLeftInset{40.0F};
    float titleBarTextRightReserve{48.0F};
    float titleBarIconRadius{6.0F};
    float titleBarIconThickness{1.5F};
    float titleBarMaximizeOffset{2.0F};
    float minimumDrawLineWidth{1.0F};
    // How quickly hover, focus, and selection transitions settle; larger is faster.
    float animationRate{14.0F};
    float radioSize{18.0F};
    float caretBlinkPeriod{1.06F};
};

inline constexpr UITheme defaultUITheme{};
inline constexpr float minimumTextScale{0.75F};
inline constexpr float maximumTextScale{2.0F};

// Sizes theme for a display whose framebuffer has displayScale pixels per window unit: lengths
// grow with the display's density and text also with theme.textScale. The window's size plays
// no part, so resizing changes how much fits, never how large text and controls are. Controls
// grow just enough to hold their label at large text sizes.
[[nodiscard]] UITheme ThemeForDisplay(UITheme theme, float displayScale);

class UI
{
  public:
    explicit UI(Renderer2D& renderer, UITheme theme = defaultUITheme)
        : renderer_(renderer), theme_(theme)
    {
    }
    UI() = delete;
    UI(const UI&) = delete;
    UI& operator=(const UI&) = delete;

    [[nodiscard]] const UITheme& Theme() const
    {
        return theme_;
    }
    void SetTheme(UITheme theme)
    {
        theme_ = theme;
    }
    // deltaSeconds advances animations; animationsEnabled false makes every transition instant.
    void BeginFrame(float mouseX, float mouseY, bool mousePressed, float viewportWidth = 0.0F,
                    float viewportHeight = 0.0F, float deltaSeconds = 1.0F / 60.0F,
                    bool animationsEnabled = true);
    [[nodiscard]] Renderer2D& Renderer()
    {
        return renderer_;
    }
    // Text metrics and drawing at the current UI scale and text size.
    [[nodiscard]] Typography Type() const
    {
        return {theme_.componentScale * theme_.textScale};
    }
    // Seconds since the UI was created, advanced by each BeginFrame.
    [[nodiscard]] double Time() const
    {
        return time_;
    }
    [[nodiscard]] float DeltaSeconds() const
    {
        return deltaSeconds_;
    }
    [[nodiscard]] AnimationStore& Animations()
    {
        return animations_;
    }
    // True when an animation is still moving, so the caller can keep drawing frames.
    [[nodiscard]] bool Animating() const
    {
        return animations_.Active();
    }
    // A stable identifier for a widget labelled value: repeated labels in one frame get
    // distinct identifiers in call order.
    [[nodiscard]] std::uint64_t WidgetId(std::string_view value);
    // Steps the value for id toward target at the theme's animation rate.
    [[nodiscard]] float Animate(std::uint64_t id, float target, float initial);
    [[nodiscard]] float Animate(std::uint64_t id, float target);
    // The rectangle given to the most recently placed widget or container.
    [[nodiscard]] Rect LastRect() const
    {
        return lastRect_;
    }
    // The content rectangle of the innermost open container.
    [[nodiscard]] Rect ContainerRect() const;
    // True when the pointer is over rect and inside every enclosing scroll viewport.
    [[nodiscard]] bool Hovered(const Rect& rect) const;
    [[nodiscard]] bool Clicked(const Rect& rect) const;
    [[nodiscard]] bool MousePressed() const
    {
        return mousePressed_;
    }
    [[nodiscard]] bool MouseClicked() const
    {
        return mouseClicked_;
    }
    // Hides the pointer from widgets drawn until ReleasePointer, so a dialog drawn on top of
    // them afterward is the only thing that reacts to it. The page underneath stays drawn but
    // does not hover, click, or drag.
    void CapturePointer();
    void ReleasePointer();
    // Width a scroll area keeps free on its right for the scroll bar and the gap before it.
    [[nodiscard]] float ScrollBarGutter() const;
    // Content height measured for the most recently closed scroll area.
    [[nodiscard]] float LastScrollContentHeight() const
    {
        return lastScrollContentHeight_;
    }
    // Advances the layout cursor without drawing.
    void Spacer(float size);
    // Places an empty widget of the given size and returns its rectangle for custom drawing.
    [[nodiscard]] Rect Reserve(float width, float height, Insets margin = {});
    // Space left along the innermost container's main axis.
    [[nodiscard]] float RemainingSpace() const;
    // Where the next widget goes along a column container.
    [[nodiscard]] float CursorY() const;
    // The full-width band of a column container that widgets have filled since its cursor was
    // at startY, for treating several widgets, such as a radio group, as one.
    [[nodiscard]] Rect RectSince(float startY) const;
    void BeginRoot(FlexDirection direction, float padding, float gap, Color background,
                   float margin = 0.0F, float radius = 0.0F);
    void BeginContainer(float x, float y, float width, float height, FlexDirection direction,
                        float gap, float padding, Color background, float radius = 8.0F,
                        Insets margin = {}, Color borderColor = {0, 0, 0, 0},
                        float borderWidth = 0.0F);
    // Places a child at the current flex cursor. A zero cross-axis size stretches
    // to the parent; a zero main-axis size consumes the remaining parent space.
    void BeginFlexContainer(FlexDirection direction, float width, float height, float gap,
                            float padding, Color background, float radius = 8.0F,
                            float flexGrow = 0.0F, Insets margin = {},
                            Color borderColor = {0, 0, 0, 0}, float borderWidth = 0.0F);
    [[nodiscard]] float BeginScrollArea(float height, float contentHeight, float& scrollOffset);
    void EndContainer();
    // Wrapped text in the given role; the widget is as tall as its lines.
    void Text(std::string_view value, TextRole role, Color color, Insets margin = {});
    // The height Text would use for value at width.
    [[nodiscard]] float TextBlockHeight(std::string_view value, TextRole role, float width) const;
    [[nodiscard]] bool Button(std::string_view value, float width, float height, Color color,
                              Color textColor = {0.94F, 0.97F, 1.0F, 1.0F}, Insets margin = {});
    [[nodiscard]] bool FlexButton(std::string_view value, float basis, float height, float flexGrow,
                                  Color color, Color textColor = {0.94F, 0.97F, 1.0F, 1.0F},
                                  Insets margin = {});
    [[nodiscard]] bool FlexButtonWithChevron(std::string_view value, float basis, float height,
                                             float flexGrow, Color color, Color textColor,
                                             bool chevronUp, Insets margin = {});
    void Image(GLuint texture, float width, float height, Insets margin = {});
    // A radio button with its label. Returns true when clicked; the caller owns the selection.
    [[nodiscard]] bool RadioButton(std::string_view label, bool selected, float basis, float height,
                                   float flexGrow = 0.0F, Insets margin = {});
    // A single-line text field editing edit. The caller decides focus from the returned event
    // and feeds keyboard input into edit while the field is focused.
    [[nodiscard]] TextInputEvent TextInput(std::string_view id, TextEdit& edit,
                                           std::string_view placeholder, bool focused, float basis,
                                           float height, float flexGrow = 0.0F, Insets margin = {});

  private:
    struct Container
    {
        float x, y, width, height, cursorX, cursorY, gap, padding;
        FlexDirection direction;
        bool scrollArea{false};
        float scrollViewportY{0.0F};
        float scrollViewportHeight{0.0F};
        float contentHeight{0.0F};
        float scrollOffset{0.0F};
        float scrollViewportWidth{0.0F};
        float contentStartY{0.0F};
    };
    struct ScrollBarGeometry
    {
        float trackX{0.0F};
        float trackY{0.0F};
        float trackWidth{0.0F};
        float trackHeight{0.0F};
        float contentGutter{0.0F};
        float thumbY{0.0F};
        float thumbHeight{0.0F};
        float thumbTravel{0.0F};
        float maxOffset{0.0F};
        bool visible{false};
    };
    [[nodiscard]] ScrollBarGeometry CalculateScrollBar(float x, float y, float width,
                                                       float viewportHeight, float contentHeight,
                                                       float scrollOffset) const;
    [[nodiscard]] bool NextRect(float width, float height, Insets margin, float& x, float& y);
    [[nodiscard]] bool NextFlexRect(float width, float height, float grow, Insets margin, float& x,
                                    float& y, float& resolvedWidth, float& resolvedHeight);
    [[nodiscard]] bool FlexButtonImpl(std::string_view value, float basis, float height,
                                      float flexGrow, Color color, Color textColor, Insets margin,
                                      bool showChevron, bool chevronUp);
    [[nodiscard]] Color AnimatedFill(std::uint64_t id, Color color, bool hovered);
    // Splits value into lines of at most columns characters, breaking at spaces, into textLines_.
    void WrapText(std::string_view value, std::size_t columns) const;
    [[nodiscard]] bool PointerInClip() const;

    Renderer2D& renderer_;
    UITheme theme_;
    AnimationStore animations_;
    memory::UnorderedMap<std::uint64_t, std::uint32_t> widgetCounts_;
    // First visible column of each text field, so the view scrolls only when the caret leaves it.
    memory::UnorderedMap<std::uint64_t, std::size_t> textScrollColumns_;
    Rect lastRect_;
    double time_{0.0};
    float deltaSeconds_{0.0F};
    float lastScrollContentHeight_{0.0F};
    memory::Vector<Container> stack_;
    // Scratch space reused by WrapText; holds no state between calls.
    mutable memory::Vector<std::string_view> textLines_;
    float mouseX_{0.0F};
    float mouseY_{0.0F};
    bool mousePressed_{false};
    bool mouseClicked_{false};
    bool previousMousePressed_{false};
    // The real pointer while CapturePointer hides it.
    bool pointerCaptured_{false};
    float capturedMouseX_{0.0F};
    float capturedMouseY_{0.0F};
    bool capturedMousePressed_{false};
    bool capturedMouseClicked_{false};
    bool scrollBarDragging_{false};
    float scrollBarDragOffset_{0.0F};
    float viewportWidth_{0.0F};
    float viewportHeight_{0.0F};
};
} // namespace gba
