#include "Components/ControllerDiagram.hpp"

#include "UI/Animation.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <string_view>
#include <utility>

namespace gba::components
{
namespace
{
// The drawing is laid out on a 400 x 250 grid and scaled to fit.
constexpr float designWidth = 400.0F;
constexpr float designHeight = 250.0F;
constexpr float stickTravel = 7.0F;
constexpr float stickArrowDistance = 36.0F;

// A control's place on the grid: its centre, half size, and corner radius.
struct Part
{
    float x{0.0F};
    float y{0.0F};
    float halfWidth{0.0F};
    float halfHeight{0.0F};
    float radius{0.0F};
};

struct Point
{
    float x{0.0F};
    float y{0.0F};
};

// Where each group of controls sits on a layout.
struct Placement
{
    Point face;
    Point dpad;
    Point leftStick;
    Point rightStick;
    Point back;
    Point start;
    Point guide;
};

[[nodiscard]] Placement PlacementFor(GamepadLayout layout)
{
    if (layout == GamepadLayout::PlayStation)
    {
        // D-pad and face buttons on top, both sticks low in the middle, a touchpad between.
        return {{282.0F, 96.0F}, {118.0F, 96.0F}, {156.0F, 152.0F}, {244.0F, 152.0F},
                {142.0F, 62.0F}, {258.0F, 62.0F}, {200.0F, 140.0F}};
    }
    // Left stick above the D-pad, right stick below the face buttons.
    return {{284.0F, 96.0F}, {160.0F, 152.0F}, {116.0F, 96.0F}, {240.0F, 152.0F},
            {178.0F, 96.0F}, {222.0F, 96.0F},  {200.0F, 64.0F}};
}

[[nodiscard]] std::optional<Part> PartFor(GamepadLayout layout, GamepadButton button)
{
    const Placement place = PlacementFor(layout);
    const bool playStation = layout == GamepadLayout::PlayStation;
    constexpr float faceSpread = 25.0F;
    constexpr float faceRadius = 12.5F;
    constexpr float armOffset = 17.0F;
    const auto round = [](Point center, float radius)
    { return Part{center.x, center.y, radius, radius, radius}; };
    switch (button)
    {
    case GamepadButton::South:
        return round({place.face.x, place.face.y + faceSpread}, faceRadius);
    case GamepadButton::East:
        return round({place.face.x + faceSpread, place.face.y}, faceRadius);
    case GamepadButton::West:
        return round({place.face.x - faceSpread, place.face.y}, faceRadius);
    case GamepadButton::North:
        return round({place.face.x, place.face.y - faceSpread}, faceRadius);
    case GamepadButton::LeftShoulder:
        return Part{122.0F, 33.0F, 46.0F, 11.0F, 11.0F};
    case GamepadButton::RightShoulder:
        return Part{278.0F, 33.0F, 46.0F, 11.0F, 11.0F};
    case GamepadButton::LeftTrigger:
        return Part{122.0F, 13.0F, 32.0F, 12.0F, 11.0F};
    case GamepadButton::RightTrigger:
        return Part{278.0F, 13.0F, 32.0F, 12.0F, 11.0F};
    case GamepadButton::Back:
        return playStation ? Part{place.back.x, place.back.y, 5.0F, 9.0F, 5.0F}
                           : Part{place.back.x, place.back.y, 9.0F, 6.0F, 6.0F};
    case GamepadButton::Start:
        return playStation ? Part{place.start.x, place.start.y, 5.0F, 9.0F, 5.0F}
                           : Part{place.start.x, place.start.y, 9.0F, 6.0F, 6.0F};
    case GamepadButton::Guide:
        return round(place.guide, playStation ? 9.0F : 13.0F);
    case GamepadButton::Touchpad:
        if (!playStation)
        {
            return std::nullopt;
        }
        return Part{200.0F, 76.0F, 42.0F, 24.0F, 9.0F};
    case GamepadButton::LeftStick:
        return round(place.leftStick, 26.0F);
    case GamepadButton::RightStick:
        return round(place.rightStick, 26.0F);
    case GamepadButton::DPadUp:
        return Part{place.dpad.x, place.dpad.y - armOffset, 8.0F, 10.0F, 3.0F};
    case GamepadButton::DPadDown:
        return Part{place.dpad.x, place.dpad.y + armOffset, 8.0F, 10.0F, 3.0F};
    case GamepadButton::DPadLeft:
        return Part{place.dpad.x - armOffset, place.dpad.y, 10.0F, 8.0F, 3.0F};
    case GamepadButton::DPadRight:
        return Part{place.dpad.x + armOffset, place.dpad.y, 10.0F, 8.0F, 3.0F};
    case GamepadButton::LeftStickUp:
        return round({place.leftStick.x, place.leftStick.y - stickArrowDistance}, 6.0F);
    case GamepadButton::LeftStickDown:
        return round({place.leftStick.x, place.leftStick.y + stickArrowDistance}, 6.0F);
    case GamepadButton::LeftStickLeft:
        return round({place.leftStick.x - stickArrowDistance, place.leftStick.y}, 6.0F);
    case GamepadButton::LeftStickRight:
        return round({place.leftStick.x + stickArrowDistance, place.leftStick.y}, 6.0F);
    case GamepadButton::Count:
        break;
    }
    return std::nullopt;
}

// Maps grid units into the drawing's place on screen.
struct Frame
{
    float x{0.0F};
    float y{0.0F};
    float unit{1.0F};

    [[nodiscard]] float X(float gridX) const
    {
        return x + gridX * unit;
    }
    [[nodiscard]] float Y(float gridY) const
    {
        return y + gridY * unit;
    }
    [[nodiscard]] float Size(float grid) const
    {
        return grid * unit;
    }
};

[[nodiscard]] Frame FrameFor(const Rect& area)
{
    const Rect bounds = ControllerDiagramBounds(area);
    return {bounds.x, bounds.y, bounds.width / designWidth};
}

struct Palette
{
    Color edge;
    Color body;
    Color well;
    Color control;
    Color label;
    Color accent;
    Color accentText;
};

// The text and symbol colors printed on each face button, as on the real controllers.
[[nodiscard]] Color FaceColor(GamepadLayout layout, GamepadButton button)
{
    if (layout == GamepadLayout::PlayStation)
    {
        switch (button)
        {
        case GamepadButton::South:
            return {0.45F, 0.62F, 0.98F, 1.0F};
        case GamepadButton::East:
            return {0.96F, 0.36F, 0.38F, 1.0F};
        case GamepadButton::West:
            return {0.92F, 0.50F, 0.78F, 1.0F};
        default:
            return {0.28F, 0.80F, 0.66F, 1.0F};
        }
    }
    switch (button)
    {
    case GamepadButton::South:
        return {0.38F, 0.74F, 0.25F, 1.0F};
    case GamepadButton::East:
        return {0.92F, 0.27F, 0.22F, 1.0F};
    case GamepadButton::West:
        return {0.22F, 0.52F, 0.96F, 1.0F};
    default:
        return {0.96F, 0.74F, 0.10F, 1.0F};
    }
}

class DiagramPainter
{
  public:
    DiagramPainter(UI& ui, const Rect& area, const ControllerDiagramInput& input)
        : ui_(ui), renderer_(ui.Renderer()), frame_(FrameFor(area)), input_(input)
    {
        const UITheme& theme = ui.Theme();
        palette_.edge = theme.border;
        palette_.body = animation::Lerp(theme.card, theme.text, 0.05F);
        palette_.well = animation::Lerp(palette_.body, theme.canvas, 0.55F);
        palette_.control = animation::Lerp(palette_.body, theme.text, 0.10F);
        palette_.label = theme.text;
        palette_.accent = theme.accent;
        palette_.accentText = theme.accentText;
        // Dimming blends colors rather than lowering opacity, which would show where the
        // body's overlapping shapes meet.
        if (input.dimmed)
        {
            constexpr float fade = 0.5F;
            for (Color* color : {&palette_.edge, &palette_.body, &palette_.well, &palette_.control,
                                 &palette_.label})
            {
                *color = animation::Lerp(*color, theme.panel, fade);
            }
            faceFade_ = fade;
            background_ = theme.panel;
        }
    }
    DiagramPainter() = delete;
    DiagramPainter(const DiagramPainter&) = delete;
    DiagramPainter& operator=(const DiagramPainter&) = delete;

    void Draw()
    {
        const GamepadLayout layout = input_.layout;
        DrawPart(GamepadButton::LeftTrigger, palette_.control, Label(layout, "LT", "L2"));
        DrawPart(GamepadButton::RightTrigger, palette_.control, Label(layout, "RT", "R2"));
        DrawPart(GamepadButton::LeftShoulder, palette_.control, Label(layout, "LB", "L1"), -4.0F);
        DrawPart(GamepadButton::RightShoulder, palette_.control, Label(layout, "RB", "R1"), -4.0F);
        DrawBody();
        if (layout == GamepadLayout::PlayStation)
        {
            DrawPart(GamepadButton::Touchpad, palette_.well, {});
        }
        DrawDpad();
        DrawStick(GamepadButton::LeftStick, input_.reading.leftX, input_.reading.leftY);
        DrawStick(GamepadButton::RightStick, input_.reading.rightX, input_.reading.rightY);
        DrawStickArrows();
        DrawPart(GamepadButton::Back, palette_.well, {});
        DrawPart(GamepadButton::Start, palette_.well, {});
        DrawGuide();
        for (const GamepadButton button :
             {GamepadButton::South, GamepadButton::East, GamepadButton::West, GamepadButton::North})
        {
            DrawFaceButton(button);
        }
        DrawHighlights();
    }

  private:
    [[nodiscard]] static std::string_view Label(GamepadLayout layout, std::string_view xbox,
                                                std::string_view playStation)
    {
        return layout == GamepadLayout::PlayStation ? playStation : xbox;
    }

    [[nodiscard]] bool Pressed(GamepadButton button) const
    {
        return input_.reading.Pressed(button);
    }

    void Rounded(float x, float y, float width, float height, float radius, Color color)
    {
        renderer_.DrawRoundedQuad(frame_.X(x), frame_.Y(y), frame_.Size(width), frame_.Size(height),
                                  frame_.Size(radius), color);
    }

    void Circle(float x, float y, float radius, Color color)
    {
        renderer_.DrawCircle(frame_.X(x), frame_.Y(y), frame_.Size(radius), color);
    }

    void Line(Point from, Point to, float thickness, Color color)
    {
        renderer_.DrawLine(frame_.X(from.x), frame_.Y(from.y), frame_.X(to.x), frame_.Y(to.y),
                           std::max(1.0F, frame_.Size(thickness)), color);
    }

    void CenteredText(float x, float y, std::string_view text, Color color)
    {
        const Typography type = ui_.Type();
        const float height = type.Height(TextRole::Caption);
        // Leave labels out when the drawing is too small for them to read.
        if (text.empty() || height > frame_.Size(22.0F))
        {
            return;
        }
        type.Draw(renderer_, std::round(frame_.X(x) - type.Width(text, TextRole::Caption) * 0.5F),
                  std::round(frame_.Y(y) - height * 0.5F), text, TextRole::Caption, color);
    }

    // The shell: an outline drawn by painting every shape slightly larger first.
    void DrawBody()
    {
        const float scale = ui_.Theme().componentScale;
        const float outline = std::max(1.0F, 1.5F * scale) / frame_.unit;
        const Rect shadow = {frame_.X(56.0F), frame_.Y(52.0F), frame_.Size(288.0F),
                             frame_.Size(180.0F)};
        renderer_.DrawShadow(shadow.x, shadow.y + 10.0F * scale, shadow.width, shadow.height,
                             frame_.Size(60.0F), 26.0F * scale, {0.0F, 0.0F, 0.0F, 0.30F});
        for (const auto& [grow, color] : std::array<std::pair<float, Color>, 2>{
                 {{outline, palette_.edge}, {0.0F, palette_.body}}})
        {
            Rounded(48.0F - grow, 42.0F - grow, 304.0F + 2.0F * grow, 120.0F + 2.0F * grow,
                    52.0F + grow, color);
            Rounded(120.0F - grow, 112.0F - grow, 160.0F + 2.0F * grow, 66.0F + 2.0F * grow,
                    30.0F + grow, color);
            // Each grip tapers down and out through a chain of shrinking circles.
            constexpr std::array<std::array<float, 3>, 5> grip{{{98.0F, 140.0F, 56.0F},
                                                                {96.0F, 160.0F, 52.0F},
                                                                {92.0F, 180.0F, 46.0F},
                                                                {88.0F, 198.0F, 40.0F},
                                                                {86.0F, 210.0F, 34.0F}}};
            for (const float side : {-1.0F, 1.0F})
            {
                for (const auto& [offset, y, radius] : grip)
                {
                    Circle(200.0F + side * (200.0F - offset), y, radius + grow, color);
                }
            }
        }
    }

    // Fills a part, in the accent while its button is held, and prints its label.
    void DrawPart(GamepadButton button, Color idle, std::string_view label,
                  float labelOffsetY = 0.0F)
    {
        const auto part = PartFor(input_.layout, button);
        if (!part.has_value())
        {
            return;
        }
        const bool pressed = Pressed(button);
        Rounded(part->x - part->halfWidth, part->y - part->halfHeight, part->halfWidth * 2.0F,
                part->halfHeight * 2.0F, part->radius, pressed ? palette_.accent : idle);
        CenteredText(part->x, part->y + labelOffsetY, label,
                     pressed ? palette_.accentText : palette_.label);
    }

    void DrawDpad()
    {
        const Point center = PlacementFor(input_.layout).dpad;
        constexpr float reach = 27.0F;
        constexpr float half = 8.0F;
        Rounded(center.x - reach, center.y - half, reach * 2.0F, half * 2.0F, 3.0F, palette_.well);
        Rounded(center.x - half, center.y - reach, half * 2.0F, reach * 2.0F, 3.0F, palette_.well);
        struct Arm
        {
            GamepadButton button;
            float dx;
            float dy;
        };
        constexpr std::array<Arm, 4> arms{{{GamepadButton::DPadUp, 0.0F, -1.0F},
                                           {GamepadButton::DPadDown, 0.0F, 1.0F},
                                           {GamepadButton::DPadLeft, -1.0F, 0.0F},
                                           {GamepadButton::DPadRight, 1.0F, 0.0F}}};
        for (const Arm& arm : arms)
        {
            const auto part = PartFor(input_.layout, arm.button);
            const bool pressed = Pressed(arm.button);
            if (pressed && part.has_value())
            {
                Rounded(part->x - part->halfWidth, part->y - part->halfHeight,
                        part->halfWidth * 2.0F, part->halfHeight * 2.0F, part->radius,
                        palette_.accent);
            }
            DrawArrow({center.x + arm.dx * 18.0F, center.y + arm.dy * 18.0F}, arm.dx, arm.dy, 4.5F,
                      pressed ? palette_.accentText
                              : animation::WithOpacity(palette_.label, 0.55F));
        }
    }

    // A small triangle pointing along (dx, dy).
    void DrawArrow(Point center, float dx, float dy, float size, Color color)
    {
        const Point tip{center.x + dx * size, center.y + dy * size};
        const Point left{center.x - dx * size * 0.6F - dy * size,
                         center.y - dy * size * 0.6F + dx * size};
        const Point right{center.x - dx * size * 0.6F + dy * size,
                          center.y - dy * size * 0.6F - dx * size};
        renderer_.DrawTriangle(frame_.X(tip.x), frame_.Y(tip.y), frame_.X(left.x), frame_.Y(left.y),
                               frame_.X(right.x), frame_.Y(right.y), color);
    }

    void DrawStick(GamepadButton button, float x, float y)
    {
        const auto part = PartFor(input_.layout, button);
        if (!part.has_value())
        {
            return;
        }
        Circle(part->x, part->y, part->radius, palette_.well);
        const float capX = part->x + std::clamp(x, -1.0F, 1.0F) * stickTravel;
        const float capY = part->y + std::clamp(y, -1.0F, 1.0F) * stickTravel;
        const bool pressed = Pressed(button);
        Circle(capX, capY, 19.0F, palette_.edge);
        Circle(capX, capY, 18.0F, pressed ? palette_.accent : palette_.control);
        Circle(capX, capY, 12.0F,
               animation::Lerp(pressed ? palette_.accent : palette_.control, palette_.well, 0.25F));
    }

    // Arrows around the left stick light up as it is pushed past halfway.
    void DrawStickArrows()
    {
        const Point center = PlacementFor(input_.layout).leftStick;
        struct Direction
        {
            GamepadButton button;
            float dx;
            float dy;
        };
        constexpr std::array<Direction, 4> directions{
            {{GamepadButton::LeftStickUp, 0.0F, -1.0F},
             {GamepadButton::LeftStickDown, 0.0F, 1.0F},
             {GamepadButton::LeftStickLeft, -1.0F, 0.0F},
             {GamepadButton::LeftStickRight, 1.0F, 0.0F}}};
        for (const Direction& direction : directions)
        {
            const bool lit = Pressed(direction.button) ||
                             (input_.highlighted & GamepadMask(direction.button)) != 0U;
            DrawArrow({center.x + direction.dx * (stickArrowDistance - 3.0F),
                       center.y + direction.dy * (stickArrowDistance - 3.0F)},
                      direction.dx, direction.dy, 4.0F,
                      lit ? palette_.accent : animation::WithOpacity(palette_.label, 0.25F));
        }
    }

    void DrawGuide()
    {
        const auto part = PartFor(input_.layout, GamepadButton::Guide);
        if (!part.has_value())
        {
            return;
        }
        const bool pressed = Pressed(GamepadButton::Guide);
        Circle(part->x, part->y, part->radius + 1.0F, palette_.edge);
        Circle(part->x, part->y, part->radius, pressed ? palette_.accent : palette_.control);
        const Color mark = pressed ? palette_.accentText : palette_.label;
        if (input_.layout == GamepadLayout::Xbox)
        {
            // The sphere's crossing strokes.
            const float reach = part->radius * 0.45F;
            Line({part->x - reach, part->y - reach}, {part->x + reach, part->y + reach}, 2.2F,
                 mark);
            Line({part->x - reach, part->y + reach}, {part->x + reach, part->y - reach}, 2.2F,
                 mark);
        }
        else
        {
            Circle(part->x, part->y, part->radius * 0.35F, mark);
        }
    }

    void DrawFaceButton(GamepadButton button)
    {
        const auto part = PartFor(input_.layout, button);
        if (!part.has_value())
        {
            return;
        }
        const bool pressed = Pressed(button);
        Circle(part->x, part->y, part->radius + 1.0F, palette_.edge);
        Circle(part->x, part->y, part->radius, pressed ? palette_.accent : palette_.well);
        const Color mark =
            pressed ? palette_.accentText
                    : animation::Lerp(FaceColor(input_.layout, button), background_, faceFade_);
        if (input_.layout == GamepadLayout::Xbox)
        {
            constexpr std::array<std::string_view, 4> letters{"A", "B", "X", "Y"};
            CenteredText(part->x, part->y, letters[static_cast<std::size_t>(button)], mark);
            return;
        }
        const float size = part->radius * 0.48F;
        constexpr float stroke = 2.2F;
        const Point center{part->x, part->y};
        switch (button)
        {
        case GamepadButton::South:
            Line({center.x - size, center.y - size}, {center.x + size, center.y + size}, stroke,
                 mark);
            Line({center.x - size, center.y + size}, {center.x + size, center.y - size}, stroke,
                 mark);
            break;
        case GamepadButton::East:
            renderer_.DrawRoundedOutline(frame_.X(center.x - size), frame_.Y(center.y - size),
                                         frame_.Size(size * 2.0F), frame_.Size(size * 2.0F),
                                         frame_.Size(size), std::max(1.0F, frame_.Size(stroke)),
                                         mark);
            break;
        case GamepadButton::West:
            renderer_.DrawRoundedOutline(frame_.X(center.x - size), frame_.Y(center.y - size),
                                         frame_.Size(size * 2.0F), frame_.Size(size * 2.0F),
                                         frame_.Size(1.0F), std::max(1.0F, frame_.Size(stroke)),
                                         mark);
            break;
        default:
        {
            const Point top{center.x, center.y - size * 1.1F};
            const Point left{center.x - size * 1.05F, center.y + size * 0.75F};
            const Point right{center.x + size * 1.05F, center.y + size * 0.75F};
            Line(top, left, stroke, mark);
            Line(left, right, stroke, mark);
            Line(right, top, stroke, mark);
            break;
        }
        }
    }

    // Pulsing rings mark the buttons a GBA button is bound to.
    void DrawHighlights()
    {
        if (input_.highlighted == 0U)
        {
            return;
        }
        const float pulse = 0.55F + 0.45F * animation::Pulse(ui_.Time(), 1.2F);
        const float thickness = std::max(1.5F, 2.0F * ui_.Theme().componentScale);
        for (std::size_t index = 0; index < gamepadButtonCount; ++index)
        {
            const auto button = static_cast<GamepadButton>(index);
            if ((input_.highlighted & GamepadMask(button)) == 0U)
            {
                continue;
            }
            const auto part = PartFor(input_.layout, button);
            if (!part.has_value())
            {
                continue;
            }
            const float gap = 4.0F;
            const float halfWidth = part->halfWidth + gap;
            const float halfHeight = part->halfHeight + gap;
            renderer_.DrawRoundedOutline(
                frame_.X(part->x - halfWidth), frame_.Y(part->y - halfHeight),
                frame_.Size(halfWidth * 2.0F), frame_.Size(halfHeight * 2.0F),
                frame_.Size(part->radius + gap), thickness,
                animation::WithOpacity(palette_.accent, pulse));
        }
    }

    UI& ui_;
    Renderer2D& renderer_;
    Frame frame_;
    const ControllerDiagramInput& input_;
    Palette palette_{};
    float faceFade_{0.0F};
    Color background_{};
};
} // namespace

Rect ControllerDiagramBounds(const Rect& area)
{
    const float unit =
        std::max(0.0F, std::min(area.width / designWidth, area.height / designHeight));
    const float width = designWidth * unit;
    const float height = designHeight * unit;
    return {area.x + (area.width - width) * 0.5F, area.y + (area.height - height) * 0.5F, width,
            height};
}

Rect ControllerButtonCenter(const Rect& area, GamepadLayout layout, GamepadButton button)
{
    const Frame frame = FrameFor(area);
    const auto part = PartFor(layout, button);
    if (!part.has_value())
    {
        return {frame.X(designWidth * 0.5F), frame.Y(designHeight * 0.5F), 0.0F, 0.0F};
    }
    return {frame.X(part->x), frame.Y(part->y), 0.0F, 0.0F};
}

void DrawControllerDiagram(UI& ui, const Rect& area, const ControllerDiagramInput& input)
{
    if (area.width <= 0.0F || area.height <= 0.0F)
    {
        return;
    }
    DiagramPainter painter(ui, area, input);
    painter.Draw();
}
} // namespace gba::components
