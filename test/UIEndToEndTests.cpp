// End-to-end tests for the UI toolkit. Each test opens a real OpenGL 4.6 window, drives the
// immediate-mode UI with a simulated pointer frame by frame, and checks both what the widgets
// report and the pixels they draw. Frames render into an offscreen framebuffer, so the results
// do not depend on the window being visible. Without an OpenGL 4.6 driver the tests are skipped.

#include "Components/AppIconCache.hpp"
#include "Components/Card.hpp"
#include "Components/ChoiceDialog.hpp"
#include "Components/ControllerDiagram.hpp"
#include "Components/Dropdown.hpp"
#include "Components/KeyCap.hpp"
#include "Components/PrimaryButton.hpp"
#include "Components/RadioGroup.hpp"
#include "Components/SectionLabel.hpp"
#include "Components/ThemePicker.hpp"
#include "Components/TitleBar.hpp"
#include "Components/TonalButton.hpp"
#include "Config.hpp"
#include "MemoryArena.hpp"
#include "UI/Focus.hpp"
#include "UI/TextEdit.hpp"
#include "UI/UI.hpp"
#include "Window.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <exception>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

namespace
{
using Catch::Approx;

constexpr int frameWidth = 800;
constexpr int frameHeight = 600;
constexpr float rootPadding = 16.0F;
constexpr gba::Color transparent{0.0F, 0.0F, 0.0F, 0.0F};

struct Pixel
{
    int r{0};
    int g{0};
    int b{0};
};

[[nodiscard]] int ToByte(float value)
{
    return static_cast<int>(std::lround(std::clamp(value, 0.0F, 1.0F) * 255.0F));
}

// The largest per-channel difference between a pixel and a color.
[[nodiscard]] int Distance(Pixel pixel, gba::Color color)
{
    return std::max({std::abs(pixel.r - ToByte(color.r)), std::abs(pixel.g - ToByte(color.g)),
                     std::abs(pixel.b - ToByte(color.b))});
}

[[nodiscard]] bool Near(Pixel pixel, gba::Color color, int tolerance = 4)
{
    return Distance(pixel, color) <= tolerance;
}

[[nodiscard]] int Brightness(Pixel pixel)
{
    return pixel.r + pixel.g + pixel.b;
}

// color drawn at opacity over background, as the renderer's blending produces it.
[[nodiscard]] gba::Color Over(gba::Color color, float opacity, gba::Color background)
{
    return gba::animation::Lerp(background, color, opacity);
}

[[nodiscard]] gba::Color Hovered(gba::Color color, float brightness)
{
    return {std::min(1.0F, color.r + brightness), std::min(1.0F, color.g + brightness),
            std::min(1.0F, color.b + brightness), color.a};
}

[[nodiscard]] gba::Rect Center(const gba::Rect& rect)
{
    return {rect.x + rect.width * 0.5F, rect.y + rect.height * 0.5F, 0.0F, 0.0F};
}

[[nodiscard]] gba::UITheme ThemeFor(gba::UIColorTheme colorTheme)
{
    gba::UITheme theme;
    gba::SetColorTheme(theme, colorTheme);
    return theme;
}

// A window, renderer, and UI that draw into an offscreen framebuffer, with a simulated pointer.
class UIHarness
{
  public:
    UIHarness()
        : window_(frameWidth, frameHeight, "UI end-to-end tests"),
          ui_(renderer_, ThemeFor(gba::UIColorTheme::Xbox))
    {
        window_.Minimize();
        glGenFramebuffers(1, &framebuffer_);
        glGenRenderbuffers(1, &colorBuffer_);
        glBindRenderbuffer(GL_RENDERBUFFER, colorBuffer_);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, frameWidth, frameHeight);
        glBindFramebuffer(GL_FRAMEBUFFER, framebuffer_);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER,
                                  colorBuffer_);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        {
            ReleaseFramebuffer();
            throw std::runtime_error("Could not create the offscreen framebuffer");
        }
        pixels_.resize(static_cast<std::size_t>(frameWidth) * frameHeight * 4U);
    }
    UIHarness(const UIHarness&) = delete;
    UIHarness& operator=(const UIHarness&) = delete;
    ~UIHarness()
    {
        ReleaseFramebuffer();
    }

    [[nodiscard]] gba::UI& UI()
    {
        return ui_;
    }
    [[nodiscard]] gba::Renderer2D& Renderer()
    {
        return renderer_;
    }
    [[nodiscard]] const gba::UITheme& Theme() const
    {
        return ui_.Theme();
    }
    void SetAnimations(bool enabled)
    {
        animations_ = enabled;
    }
    void MoveTo(float x, float y)
    {
        mouseX_ = x;
        mouseY_ = y;
    }
    void MoveTo(const gba::Rect& point)
    {
        MoveTo(point.x, point.y);
    }
    void SetPressed(bool pressed)
    {
        pressed_ = pressed;
    }

    // Draws one frame: draw places widgets inside a root column, then the frame is read back.
    template <typename Draw> void Frame(const Draw& draw)
    {
        window_.PollEvents();
        glBindFramebuffer(GL_FRAMEBUFFER, framebuffer_);
        const gba::UITheme& theme = ui_.Theme();
        renderer_.BeginFrame(frameWidth, frameHeight, theme.canvas);
        ui_.BeginFrame(mouseX_, mouseY_, pressed_, static_cast<float>(frameWidth),
                       static_cast<float>(frameHeight), 1.0F / 60.0F, animations_);
        ui_.BeginRoot(gba::FlexDirection::Column, rootPadding, theme.componentSpacing,
                      theme.canvas);
        draw(ui_);
        ui_.EndContainer();
        renderer_.EndFrame();
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadPixels(0, 0, frameWidth, frameHeight, GL_RGBA, GL_UNSIGNED_BYTE, pixels_.data());
    }

    // Moves to point, then presses and releases over three frames.
    template <typename Draw> void Click(const gba::Rect& point, const Draw& draw)
    {
        MoveTo(point);
        Frame(draw);
        pressed_ = true;
        Frame(draw);
        pressed_ = false;
        Frame(draw);
    }

    // The pixel at UI coordinates from the last frame.
    [[nodiscard]] Pixel At(float x, float y) const
    {
        const int column = std::clamp(static_cast<int>(std::floor(x)), 0, frameWidth - 1);
        const int row =
            frameHeight - 1 - std::clamp(static_cast<int>(std::floor(y)), 0, frameHeight - 1);
        const std::size_t offset =
            (static_cast<std::size_t>(row) * frameWidth + static_cast<std::size_t>(column)) * 4U;
        return {pixels_[offset], pixels_[offset + 1U], pixels_[offset + 2U]};
    }
    [[nodiscard]] Pixel At(const gba::Rect& point) const
    {
        return At(point.x, point.y);
    }

    // How many pixels inside rect are within tolerance of color.
    [[nodiscard]] int CountNear(const gba::Rect& rect, gba::Color color, int tolerance = 4) const
    {
        int count = 0;
        const int left = std::max(0, static_cast<int>(std::ceil(rect.x)));
        const int top = std::max(0, static_cast<int>(std::ceil(rect.y)));
        const int right = std::min(frameWidth, static_cast<int>(std::floor(rect.x + rect.width)));
        const int bottom =
            std::min(frameHeight, static_cast<int>(std::floor(rect.y + rect.height)));
        for (int y = top; y < bottom; ++y)
        {
            for (int x = left; x < right; ++x)
            {
                if (Near(At(static_cast<float>(x), static_cast<float>(y)), color, tolerance))
                {
                    ++count;
                }
            }
        }
        return count;
    }

    // How many rows inside rect hold at least one pixel near color: the height of drawn text.
    [[nodiscard]] int InkRows(const gba::Rect& rect, gba::Color color, int tolerance = 4) const
    {
        int rows = 0;
        const auto top = static_cast<int>(std::ceil(rect.y));
        const auto bottom = static_cast<int>(std::ceil(rect.y + rect.height));
        for (int row = top; row < bottom; ++row)
        {
            if (CountNear({rect.x, static_cast<float>(row), rect.width, 1.0F}, color, tolerance) >
                0)
            {
                ++rows;
            }
        }
        return rows;
    }

  private:
    void ReleaseFramebuffer()
    {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glDeleteRenderbuffers(1, &colorBuffer_);
        glDeleteFramebuffers(1, &framebuffer_);
        colorBuffer_ = 0;
        framebuffer_ = 0;
    }

    gba::Window window_;
    gba::Renderer2D renderer_;
    gba::UI ui_;
    GLuint framebuffer_{0};
    GLuint colorBuffer_{0};
    gba::memory::Vector<std::uint8_t> pixels_;
    float mouseX_{-100.0F};
    float mouseY_{-100.0F};
    bool pressed_{false};
    bool animations_{false};
};

// The harness, or null with error set when this machine cannot open an OpenGL 4.6 window.
[[nodiscard]] gba::memory::UniquePtr<UIHarness> CreateHarness(gba::memory::String& error)
{
    try
    {
        return gba::memory::MakeUnique<UIHarness>();
    }
    catch (const std::exception& exception)
    {
        error = exception.what();
        return nullptr;
    }
}

// The y coordinate of the root column's first widget.
constexpr float contentTop = rootPadding;
} // namespace

TEST_CASE("Buttons click once per press and show hover and press feedback", "[ui-e2e]")
{
    gba::memory::String error;
    const auto harness = CreateHarness(error);
    if (!harness)
    {
        SKIP("Needs an OpenGL 4.6 window: " << error);
    }
    const gba::UITheme theme = harness->Theme();
    int primaryClicks = 0;
    int tonalClicks = 0;
    gba::Rect primary;
    gba::Rect tonal;
    const auto draw = [&](gba::UI& ui)
    {
        if (gba::components::PrimaryButton(ui, "PLAY", theme))
        {
            ++primaryClicks;
        }
        primary = ui.LastRect();
        if (gba::components::TonalButton(ui, "OPTIONS", theme, true))
        {
            ++tonalClicks;
        }
        tonal = ui.LastRect();
    };
    harness->Frame(draw);

    // Buttons stretch across the column at the theme's control height.
    CHECK(primary.y == Approx(contentTop));
    CHECK(primary.width == Approx(frameWidth - 2.0F * rootPadding));
    CHECK(primary.height == Approx(theme.controlHeight));
    CHECK(tonal.y == Approx(primary.y + primary.height + theme.componentSpacing));

    // Sample the fill left of the centered label.
    const auto fillPoint = [](const gba::Rect& rect)
    { return gba::Rect{rect.x + 8.0F, rect.y + rect.height * 0.5F, 0.0F, 0.0F}; };
    const Pixel idle = harness->At(fillPoint(primary));
    CHECK(Near(idle, theme.accent));
    CHECK(Near(harness->At(fillPoint(tonal)), theme.cardSelected));

    harness->MoveTo(Center(primary));
    harness->Frame(draw);
    const Pixel hover = harness->At(fillPoint(primary));
    CHECK(Near(hover, Hovered(theme.accent, theme.hoverBrightness)));
    CHECK(Brightness(hover) > Brightness(idle));
    CHECK(primaryClicks == 0);

    // The click is reported on the frame the button goes down, and only once while it is held.
    harness->SetPressed(true);
    harness->Frame(draw);
    CHECK(primaryClicks == 1);
    CHECK(Brightness(harness->At(fillPoint(primary))) < Brightness(hover));
    harness->Frame(draw);
    harness->Frame(draw);
    CHECK(primaryClicks == 1);
    harness->SetPressed(false);
    harness->Frame(draw);
    CHECK(primaryClicks == 1);

    // A press that starts outside and slides onto the button is not a click.
    harness->MoveTo(primary.x + 20.0F, tonal.y + tonal.height + 60.0F);
    harness->SetPressed(true);
    harness->Frame(draw);
    harness->MoveTo(Center(primary));
    harness->Frame(draw);
    harness->SetPressed(false);
    harness->Frame(draw);
    CHECK(primaryClicks == 1);

    harness->Click(Center(tonal), draw);
    CHECK(tonalClicks == 1);
    CHECK(primaryClicks == 1);
}

TEST_CASE("Cards draw their fill and border and pad their children", "[ui-e2e]")
{
    gba::memory::String error;
    const auto harness = CreateHarness(error);
    if (!harness)
    {
        SKIP("Needs an OpenGL 4.6 window: " << error);
    }
    const gba::UITheme theme = harness->Theme();
    gba::Rect plain;
    gba::Rect selected;
    gba::Rect child;
    const auto draw = [&](gba::UI& ui)
    {
        gba::components::BeginCard(ui, 300.0F, 120.0F, theme, false);
        plain = ui.LastRect();
        [[maybe_unused]] const bool clicked =
            ui.FlexButton("INSIDE", 0.0F, 40.0F, 1.0F, theme.accent, theme.accentText);
        child = ui.LastRect();
        ui.EndContainer();
        gba::components::BeginCard(ui, 300.0F, 120.0F, theme, true);
        selected = ui.LastRect();
        ui.EndContainer();
    };
    harness->Frame(draw);

    CHECK(plain.width == Approx(300.0F));
    CHECK(plain.height == Approx(120.0F));
    const float inset = theme.borderWidth + theme.componentPadding * theme.cardPaddingFactor;
    CHECK(child.x == Approx(plain.x + inset));
    CHECK(child.y == Approx(plain.y + inset));
    CHECK(child.width == Approx(plain.width - 2.0F * inset));
    CHECK(child.height == Approx(40.0F));

    const gba::Rect plainFill{plain.x + plain.width * 0.5F, plain.y + plain.height - 15.0F, 0, 0};
    const gba::Rect selectedFill{selected.x + selected.width * 0.5F,
                                 selected.y + selected.height * 0.5F, 0, 0};
    CHECK(Near(harness->At(plainFill), theme.card));
    CHECK(Near(harness->At(selectedFill), theme.cardSelected));
    // The selected card's outline is drawn in the selection color; sample the middle of it.
    const Pixel edge =
        harness->At(selected.x + selected.width * 0.5F, selected.y + theme.borderWidth * 0.5F);
    CHECK(Distance(edge, theme.borderSelected) < Distance(edge, theme.cardSelected));
    // Nothing is drawn outside the card.
    CHECK(Near(harness->At(plain.x + plain.width + 10.0F, plain.y + 10.0F), theme.canvas));
}

TEST_CASE("Text wraps to its container and each role has its own size and opacity", "[ui-e2e]")
{
    gba::memory::String error;
    const auto harness = CreateHarness(error);
    if (!harness)
    {
        SKIP("Needs an OpenGL 4.6 window: " << error);
    }
    const gba::UITheme theme = harness->Theme();
    constexpr std::string_view paragraph =
        "THE QUICK BROWN FOX JUMPS OVER THE LAZY DOG AND THEN JUMPS BACK AGAIN";
    constexpr float columnWidth = 240.0F;
    gba::Rect section;
    gba::Rect body;
    gba::Rect heading;
    gba::Rect caption;
    float expectedBodyHeight = 0.0F;
    const auto draw = [&](gba::UI& ui)
    {
        gba::components::SectionLabel(ui, "SECTION", theme);
        section = ui.LastRect();
        ui.BeginFlexContainer(gba::FlexDirection::Column, columnWidth, 400.0F, 8.0F, 0.0F,
                              transparent, 0.0F);
        ui.Text(paragraph, gba::TextRole::Body, theme.text);
        body = ui.LastRect();
        expectedBodyHeight = ui.TextBlockHeight(paragraph, gba::TextRole::Body, columnWidth);
        ui.Text("HEADING", gba::TextRole::Heading1, theme.text);
        heading = ui.LastRect();
        ui.Text("CAPTION", gba::TextRole::Caption, theme.text);
        caption = ui.LastRect();
        ui.EndContainer();
    };
    harness->Frame(draw);
    const gba::Typography type = harness->UI().Type();

    // The paragraph wraps onto several lines and the widget grows to fit them.
    CHECK(body.height == Approx(expectedBodyHeight));
    // At least two lines: one glyph height plus a line step for each extra line.
    CHECK(body.height >= type.Height(gba::TextRole::Body) + type.LineHeight(gba::TextRole::Body));
    CHECK(heading.height > caption.height);

    // Body text is drawn at its role's opacity, and never past the column.
    const gba::Color bodyColor =
        Over(theme.text, gba::StyleFor(gba::TextRole::Body).opacity, theme.canvas);
    CHECK(harness->CountNear(body, bodyColor) > 50);
    const gba::Rect pastColumn{rootPadding + columnWidth + 1.0F, body.y, 200.0F, body.height};
    CHECK(harness->CountNear(pastColumn, bodyColor, 40) == 0);
    // Captions are dimmer than body text.
    const gba::Color captionColor =
        Over(theme.text, gba::StyleFor(gba::TextRole::Caption).opacity, theme.canvas);
    CHECK(harness->CountNear(caption, captionColor) > 10);
    CHECK(harness->CountNear(caption, bodyColor, 2) == 0);

    // A section label has an accent bar beside its title.
    CHECK(Near(harness->At(section.x + 2.0F, section.y + section.height * 0.5F), theme.accent));
    const gba::Rect title{section.x + 12.0F, section.y, 200.0F, section.height};
    CHECK(harness->CountNear(title, theme.text) > 20);
}

TEST_CASE("Radio groups change selection only when another option is clicked", "[ui-e2e]")
{
    gba::memory::String error;
    const auto harness = CreateHarness(error);
    if (!harness)
    {
        SKIP("Needs an OpenGL 4.6 window: " << error);
    }
    const gba::UITheme theme = harness->Theme();
    constexpr std::array<std::string_view, 3> options{"ONE", "TWO", "THREE"};
    std::size_t selected = 0;
    int changes = 0;
    gba::Rect last;
    const auto draw = [&](gba::UI& ui)
    {
        if (gba::components::RadioGroup(ui, options, selected, theme))
        {
            ++changes;
        }
        last = ui.LastRect();
    };
    harness->Frame(draw);

    // Options share the row equally; locate each from the last one.
    const float gap = theme.componentSpacing * 0.25F;
    const auto option = [&](std::size_t index)
    {
        const float offset = static_cast<float>(options.size() - 1U - index);
        return gba::Rect{last.x - offset * (last.width + gap), last.y, last.width, last.height};
    };
    const auto dotCenter = [&](std::size_t index)
    {
        const gba::Rect rect = option(index);
        const float size = std::min(theme.radioSize, rect.height * 0.8F);
        return gba::Rect{rect.x + 10.0F + size * 0.5F, rect.y + rect.height * 0.5F, 0, 0};
    };
    CHECK(option(0).x == Approx(rootPadding));
    CHECK(Near(harness->At(dotCenter(0)), theme.accent));
    CHECK(Near(harness->At(dotCenter(1)), theme.card));

    harness->Click(Center(option(1)), draw);
    CHECK(selected == 1U);
    CHECK(changes == 1);
    harness->MoveTo(-100.0F, -100.0F);
    harness->Frame(draw);
    CHECK(Near(harness->At(dotCenter(1)), theme.accent));
    CHECK(Near(harness->At(dotCenter(0)), theme.card));

    // Clicking the option that is already selected is not a change.
    harness->Click(Center(option(1)), draw);
    CHECK(selected == 1U);
    CHECK(changes == 1);
}

TEST_CASE("Dropdowns open, pick an item, and close", "[ui-e2e]")
{
    gba::memory::String error;
    const auto harness = CreateHarness(error);
    if (!harness)
    {
        SKIP("Needs an OpenGL 4.6 window: " << error);
    }
    const gba::UITheme theme = harness->Theme();
    constexpr std::array<std::string_view, 3> options{"ENGLISH", "SPANISH", "FRENCH"};
    std::size_t selected = 0;
    bool expanded = false;
    int changes = 0;
    gba::Rect last;
    const auto draw = [&](gba::UI& ui)
    {
        if (gba::components::Dropdown(ui, options, selected, expanded, theme))
        {
            ++changes;
        }
        last = ui.LastRect();
    };
    harness->Frame(draw);
    const gba::Rect header = last;
    CHECK(header.height == Approx(theme.controlHeight));
    // Closed, nothing is drawn under the header.
    const gba::Rect belowHeader{header.x + 40.0F, header.y + header.height + 30.0F, 0, 0};
    CHECK(Near(harness->At(belowHeader), theme.canvas));

    harness->Click(Center(header), draw);
    REQUIRE(expanded);
    CHECK(changes == 0);
    harness->MoveTo(-100.0F, -100.0F);
    harness->Frame(draw);
    // While open, the last placed widget is the menu's last item.
    const gba::Rect lastItem = last;
    const float itemStep = theme.controlHeight + theme.componentSpacing * theme.dropdownGapFactor;
    const auto item = [&](std::size_t index)
    {
        const float offset = static_cast<float>(options.size() - 1U - index);
        return gba::Rect{lastItem.x, lastItem.y - offset * itemStep, lastItem.width,
                         lastItem.height};
    };
    CHECK(item(0).y > header.y + header.height);
    // The current choice is highlighted in the menu.
    CHECK(Near(harness->At(item(0).x + 8.0F, Center(item(0)).y), theme.cardSelected));
    CHECK(Near(harness->At(item(1).x + 8.0F, Center(item(1)).y), theme.card));

    harness->Click(Center(item(2)), draw);
    CHECK(selected == 2U);
    CHECK(changes == 1);
    CHECK(!expanded);
    CHECK(last.y == Approx(header.y));

    // Picking the current item closes the menu without a change.
    harness->Click(Center(header), draw);
    REQUIRE(expanded);
    harness->Click(Center(item(2)), draw);
    CHECK(!expanded);
    CHECK(changes == 1);

    // Clicking the header again closes an open menu.
    harness->Click(Center(header), draw);
    REQUIRE(expanded);
    harness->Click(Center(header), draw);
    CHECK(!expanded);
    CHECK(selected == 2U);
}

TEST_CASE("Choice dialogs follow the pointer, report clicks, and block the page beneath",
          "[ui-e2e]")
{
    gba::memory::String error;
    const auto harness = CreateHarness(error);
    if (!harness)
    {
        SKIP("Needs an OpenGL 4.6 window: " << error);
    }
    const gba::UITheme theme = harness->Theme();
    constexpr std::array<std::string_view, 3> labels{"CONTINUE", "START OVER", "CANCEL"};
    const gba::Rect area{0.0F, 0.0F, static_cast<float>(frameWidth),
                         static_cast<float>(frameHeight)};
    std::size_t selection = 0U;
    std::optional<std::size_t> chosen;
    int pageClicks = 0;
    bool dialogOpen = true;
    gba::Rect pageButton;
    const auto draw = [&](gba::UI& ui)
    {
        if (dialogOpen)
        {
            ui.CapturePointer();
        }
        if (gba::components::PrimaryButton(ui, "PAGE", theme))
        {
            ++pageClicks;
        }
        pageButton = ui.LastRect();
        if (dialogOpen)
        {
            ui.ReleasePointer();
            const auto clicked = gba::components::ChoiceDialog(ui, area, "SAVED STATE", "PICK ONE",
                                                               labels, selection, 1.0F);
            if (clicked.has_value())
            {
                chosen = clicked;
            }
        }
    };
    harness->Frame(draw);
    const auto layout = gba::components::LayoutChoiceDialog(harness->UI(), area, "SAVED STATE",
                                                            "PICK ONE", labels, 1.0F);
    // The card is centered, and its buttons sit inside it, one under another.
    CHECK(layout.card.x + layout.card.width * 0.5F == Approx(frameWidth * 0.5F));
    CHECK(layout.card.y + layout.card.height * 0.5F == Approx(frameHeight * 0.5F));
    CHECK(layout.Item(0).y > layout.card.y);
    CHECK(layout.Item(2).y + layout.Item(2).height < layout.card.y + layout.card.height);
    CHECK(layout.Item(1).y == Approx(layout.Item(0).y + layout.itemStep));
    REQUIRE(pageButton.y + pageButton.height < layout.card.y);

    // The highlighted item is filled with the accent, the others with the card color.
    const auto fillPoint = [](const gba::Rect& rect)
    { return gba::Rect{rect.x + 6.0F, rect.y + rect.height * 0.5F, 0.0F, 0.0F}; };
    CHECK(Near(harness->At(fillPoint(layout.Item(0))), theme.accent));
    CHECK(Near(harness->At(fillPoint(layout.Item(1))), theme.card));
    // The page beneath is dimmed.
    CHECK(!Near(harness->At(fillPoint(pageButton)), theme.accent));

    // Pointing at an item selects it.
    harness->MoveTo(Center(layout.Item(1)));
    harness->Frame(draw);
    CHECK(selection == 1U);
    CHECK(!chosen.has_value());
    harness->Frame(draw);
    CHECK(Near(harness->At(fillPoint(layout.Item(1))), theme.accent));
    CHECK(Near(harness->At(fillPoint(layout.Item(0))), theme.card));

    // Clicking the page beneath does nothing while the dialog is open.
    harness->Click(Center(pageButton), draw);
    CHECK(pageClicks == 0);
    CHECK(!chosen.has_value());
    CHECK(selection == 1U);

    harness->Click(Center(layout.Item(2)), draw);
    REQUIRE(chosen.has_value());
    CHECK(*chosen == 2U);
    CHECK(selection == 2U);

    // Once the dialog closes, the page gets the pointer back.
    dialogOpen = false;
    harness->Click(Center(pageButton), draw);
    CHECK(pageClicks == 1);
}

TEST_CASE("Text inputs focus, show typed text inside the field, and blur", "[ui-e2e]")
{
    gba::memory::String error;
    const auto harness = CreateHarness(error);
    if (!harness)
    {
        SKIP("Needs an OpenGL 4.6 window: " << error);
    }
    const gba::UITheme theme = harness->Theme();
    gba::TextEdit edit(256);
    bool focused = false;
    int focusEvents = 0;
    int blurEvents = 0;
    gba::Rect field;
    const auto draw = [&](gba::UI& ui)
    {
        ui.BeginFlexContainer(gba::FlexDirection::Row, 0.0F, theme.controlHeight, 0.0F, 0.0F,
                              transparent, 0.0F);
        const auto event =
            ui.TextInput("name", edit, "YOUR NAME", focused, 300.0F, theme.controlHeight);
        field = ui.LastRect();
        ui.EndContainer();
        if (event == gba::TextInputEvent::Focus)
        {
            ++focusEvents;
            focused = true;
        }
        else if (event == gba::TextInputEvent::Blur)
        {
            ++blurEvents;
            focused = false;
        }
    };
    harness->Frame(draw);
    CHECK(field.width == Approx(300.0F));

    // An empty field shows only the dim placeholder: the field's 0.55 on top of Body opacity.
    const float bodyOpacity = gba::StyleFor(gba::TextRole::Body).opacity;
    const gba::Color typedColor = Over(theme.text, bodyOpacity, theme.card);
    CHECK(harness->CountNear(field, Over(theme.text, 0.55F * bodyOpacity, theme.card)) > 20);
    CHECK(harness->CountNear(field, typedColor, 2) == 0);

    harness->Click(Center(field), draw);
    CHECK(focusEvents == 1);
    REQUIRE(focused);
    for (const char character : std::string_view("HELLO"))
    {
        REQUIRE(edit.Insert(static_cast<char32_t>(character)));
    }
    harness->Frame(draw);
    CHECK(edit.Text() == "HELLO");
    CHECK(harness->CountNear(field, typedColor) > 30);

    // Clicking inside a focused field keeps focus without another event.
    harness->Click(Center(field), draw);
    CHECK(focusEvents == 1);
    CHECK(blurEvents == 0);

    // Long text scrolls inside the field instead of drawing past its edge.
    for (int index = 0; index < 80; ++index)
    {
        REQUIRE(edit.Insert(U'W'));
    }
    harness->Frame(draw);
    const gba::Rect pastField{field.x + field.width + 2.0F, field.y, 200.0F, field.height};
    CHECK(harness->CountNear(pastField, typedColor, 40) == 0);
    CHECK(harness->CountNear(field, typedColor) > 30);

    // Pressing anywhere else blurs it.
    harness->Click({field.x + field.width + 100.0F, field.y + 200.0F, 0, 0}, draw);
    CHECK(blurEvents == 1);
    CHECK(!focused);
}

TEST_CASE("Scroll areas clip their content, scroll, and drag with the scroll bar", "[ui-e2e]")
{
    gba::memory::String error;
    const auto harness = CreateHarness(error);
    if (!harness)
    {
        SKIP("Needs an OpenGL 4.6 window: " << error);
    }
    const gba::UITheme theme = harness->Theme();
    constexpr std::array<std::string_view, 10> rows{"ROW 0", "ROW 1", "ROW 2", "ROW 3", "ROW 4",
                                                    "ROW 5", "ROW 6", "ROW 7", "ROW 8", "ROW 9"};
    constexpr float viewportHeight = 200.0F;
    constexpr float rowHeight = 60.0F;
    const float rowStep = rowHeight + theme.componentSpacing;
    const float contentHeight = static_cast<float>(rows.size()) * rowStep - theme.componentSpacing;
    float scrollOffset = 0.0F;
    float contentWidth = 0.0F;
    std::array<int, rows.size()> clicks{};
    gba::Rect area;
    const auto draw = [&](gba::UI& ui)
    {
        contentWidth = ui.BeginScrollArea(viewportHeight, contentHeight, scrollOffset);
        area = ui.LastRect();
        for (std::size_t index = 0; index < rows.size(); ++index)
        {
            if (ui.FlexButton(rows[index], 0.0F, rowHeight, 0.0F, theme.card, theme.text))
            {
                ++clicks[index];
            }
        }
        ui.EndContainer();
    };
    harness->Frame(draw);
    CHECK(area.height == Approx(viewportHeight));
    CHECK(harness->UI().LastScrollContentHeight() == Approx(contentHeight));
    // Room is kept for the scroll bar.
    CHECK(contentWidth < area.width);
    CHECK(area.width - contentWidth == Approx(harness->UI().ScrollBarGutter()));
    // Rows stop short of the scroll bar, leaving the theme's gap between them.
    const float trackLeft = area.x + area.width - 8.0F - 4.0F;
    CHECK(trackLeft - (area.x + contentWidth) == Approx(theme.scrollBarGap));
    CHECK(Near(harness->At(trackLeft - theme.scrollBarGap * 0.5F, area.y + 30.0F), theme.canvas));

    // Rows past the viewport are neither drawn nor clickable.
    const gba::Rect belowArea{area.x + 20.0F, area.y + area.height + 6.0F, 0, 0};
    CHECK(Near(harness->At(belowArea), theme.canvas));
    harness->Click({area.x + 40.0F, area.y + 3.0F * rowStep + rowHeight * 0.5F, 0, 0}, draw);
    CHECK(clicks == std::array<int, rows.size()>{});

    harness->Click({area.x + 40.0F, area.y + rowStep + rowHeight * 0.5F, 0, 0}, draw);
    CHECK(clicks[1] == 1);

    // Offsets are clamped, and scrolled content moves under the pointer.
    scrollOffset = 10000.0F;
    harness->MoveTo(-100.0F, -100.0F);
    harness->Frame(draw);
    const float maxOffset = contentHeight - viewportHeight;
    CHECK(scrollOffset == Approx(maxOffset));
    harness->Click({area.x + 40.0F, area.y + area.height - rowHeight * 0.5F, 0, 0}, draw);
    CHECK(clicks[9] == 1);

    // The thumb sits at the bottom of the track.
    const float trackX = area.x + area.width - 8.0F - 4.0F;
    CHECK(Near(harness->At(trackX + 4.0F, area.y + area.height - 4.0F), theme.accent));

    // Pressing the top of the track jumps there; dragging past the end scrolls to the bottom.
    harness->MoveTo(trackX + 4.0F, area.y + 2.0F);
    harness->SetPressed(true);
    harness->Frame(draw);
    CHECK(scrollOffset == Approx(0.0F));
    harness->MoveTo(trackX + 4.0F, area.y + area.height + 100.0F);
    harness->Frame(draw);
    CHECK(scrollOffset == Approx(maxOffset));
    harness->SetPressed(false);
    harness->Frame(draw);
    // Using the scroll bar never clicks the rows beneath the pointer.
    CHECK(clicks[0] == 0);
    CHECK(clicks[9] == 1);
}

TEST_CASE("Theme pickers preview each palette and select a clicked tile", "[ui-e2e]")
{
    gba::memory::String error;
    const auto harness = CreateHarness(error);
    if (!harness)
    {
        SKIP("Needs an OpenGL 4.6 window: " << error);
    }
    const gba::UITheme theme = harness->Theme();
    const std::array<gba::components::ThemeChoice, 3> choices{
        {{"LIGHT", ThemeFor(gba::UIColorTheme::Light)},
         {"MATRIX", ThemeFor(gba::UIColorTheme::Matrix)},
         {"XBOX", ThemeFor(gba::UIColorTheme::Xbox)}}};
    std::size_t selected = 0;
    int changes = 0;
    gba::Rect content;
    const auto draw = [&](gba::UI& ui)
    {
        content = ui.ContainerRect();
        if (gba::components::ThemePicker(ui, choices, selected, theme))
        {
            ++changes;
        }
    };
    harness->Frame(draw);

    // Three tiles fit side by side in an 800 pixel window.
    const float gap = theme.componentSpacing * 0.5F;
    const float tileWidth = (content.width - 2.0F * gap) / 3.0F;
    const float tileHeight = 58.0F + theme.controlHeight + 12.0F;
    const auto tile = [&](std::size_t index)
    {
        return gba::Rect{content.x + static_cast<float>(index) * (tileWidth + gap), content.y,
                         tileWidth, tileHeight};
    };
    for (std::size_t index = 0; index < choices.size(); ++index)
    {
        const gba::Rect previewTop{tile(index).x + tileWidth * 0.5F, tile(index).y + 11.0F, 0, 0};
        CHECK(Near(harness->At(previewTop), choices[index].palette.canvas));
    }

    harness->Click(Center(tile(2)), draw);
    CHECK(selected == 2U);
    CHECK(changes == 1);
    harness->Click(Center(tile(2)), draw);
    CHECK(changes == 1);
    harness->Click(Center(tile(1)), draw);
    CHECK(selected == 1U);
    CHECK(changes == 2);
}

TEST_CASE("Key caps highlight toward the accent and images draw their texels", "[ui-e2e]")
{
    gba::memory::String error;
    const auto harness = CreateHarness(error);
    if (!harness)
    {
        SKIP("Needs an OpenGL 4.6 window: " << error);
    }
    const gba::UITheme theme = harness->Theme();
    // Blue, green, red, and alpha bytes for a 2x2 image: red, green / blue, white.
    constexpr std::array<std::uint8_t, 16> texels{0,   0, 255, 255, 0,   255, 0,   255,
                                                  255, 0, 0,   255, 255, 255, 255, 255};
    const GLuint image = harness->Renderer().CreateImage(2, 2, texels.data());
    constexpr float capHeight = 40.0F;
    float narrowWidth = 0.0F;
    float wideWidth = 0.0F;
    gba::Rect idleCap;
    gba::Rect litCap;
    gba::Rect picture;
    const auto draw = [&](gba::UI& ui)
    {
        narrowWidth = gba::components::KeyCapWidth(ui, "Z", capHeight);
        wideWidth = gba::components::KeyCapWidth(ui, "BACKSPACE", capHeight);
        const gba::Rect row = ui.Reserve(ui.ContainerRect().width, capHeight);
        idleCap = {row.x, row.y, narrowWidth, capHeight};
        litCap = {row.x + 100.0F, row.y, narrowWidth, capHeight};
        gba::components::DrawKeyCap(ui, idleCap, "Z", 0.0F);
        gba::components::DrawKeyCap(ui, litCap, "Z", 1.0F);
        ui.Image(image, 100.0F, 100.0F);
        picture = ui.LastRect();
    };
    harness->Frame(draw);
    harness->Renderer().DeleteImage(image);

    // Caps are at least square and grow with their label.
    CHECK(narrowWidth == Approx(capHeight));
    CHECK(wideWidth > capHeight);

    // The base shows below the face; both blend to the accent when highlighted.
    const auto base = [&](const gba::Rect& cap)
    { return gba::Rect{cap.x + cap.width * 0.5F, cap.y + cap.height - 1.5F, 0, 0}; };
    const auto face = [&](const gba::Rect& cap)
    { return gba::Rect{cap.x + 4.0F, cap.y + cap.height * 0.5F, 0, 0}; };
    CHECK(Near(harness->At(base(idleCap)), theme.border, 8));
    CHECK(Near(harness->At(base(litCap)), theme.accent, 8));
    CHECK(Near(harness->At(face(idleCap)), theme.cardSelected));
    CHECK(Near(harness->At(face(litCap)), gba::animation::Lerp(theme.card, theme.accent, 0.35F)));

    CHECK(picture.width == Approx(100.0F));
    const auto quadrant = [&](float column, float row)
    {
        return harness->At(picture.x + picture.width * (0.25F + 0.5F * column),
                           picture.y + picture.height * (0.25F + 0.5F * row));
    };
    CHECK(Near(quadrant(0, 0), {1, 0, 0, 1}));
    CHECK(Near(quadrant(1, 0), {0, 1, 0, 1}));
    CHECK(Near(quadrant(0, 1), {0, 0, 1, 1}));
    CHECK(Near(quadrant(1, 1), {1, 1, 1, 1}));
}

TEST_CASE("Controller diagrams light the held buttons in the accent", "[ui-e2e]")
{
    gba::memory::String error;
    const auto harness = CreateHarness(error);
    if (!harness)
    {
        SKIP("Needs an OpenGL 4.6 window: " << error);
    }
    const gba::UITheme theme = harness->Theme();
    using gba::GamepadButton;
    using gba::GamepadLayout;
    gba::components::ControllerDiagramInput xbox;
    xbox.layout = GamepadLayout::Xbox;
    xbox.reading.buttons =
        gba::GamepadMask(GamepadButton::South) | gba::GamepadMask(GamepadButton::DPadUp);
    gba::components::ControllerDiagramInput playStation;
    playStation.layout = GamepadLayout::PlayStation;
    playStation.reading.buttons = gba::GamepadMask(GamepadButton::East);
    // One grid unit per pixel, so a face button is 12.5 pixels across its radius.
    gba::Rect left;
    gba::Rect right;
    const auto draw = [&](gba::UI& ui)
    {
        const gba::Rect row = ui.Reserve(ui.ContainerRect().width, 250.0F);
        left = {row.x, row.y, 400.0F, 250.0F};
        right = {row.x + 400.0F, row.y, 360.0F, 250.0F};
        gba::components::DrawControllerDiagram(ui, left, xbox);
        gba::components::DrawControllerDiagram(ui, right, playStation);
    };
    harness->Frame(draw);

    // The drawing keeps its proportions inside a narrower area.
    const gba::Rect fitted = gba::components::ControllerDiagramBounds(right);
    CHECK(fitted.width == Approx(360.0F));
    CHECK(fitted.height == Approx(225.0F));
    CHECK(fitted.y == Approx(right.y + 12.5F));

    // Beside the label, held buttons fill with the accent and the rest do not.
    const auto beside = [](const gba::Rect& center, float dx, float dy)
    { return gba::Rect{center.x + dx, center.y + dy, 0.0F, 0.0F}; };
    const auto xboxCenter = [&](GamepadButton button)
    { return gba::components::ControllerButtonCenter(left, GamepadLayout::Xbox, button); };
    CHECK(Near(harness->At(beside(xboxCenter(GamepadButton::South), -9.0F, 0.0F)), theme.accent));
    CHECK(
        !Near(harness->At(beside(xboxCenter(GamepadButton::East), -9.0F, 0.0F)), theme.accent, 24));
    CHECK(Near(harness->At(beside(xboxCenter(GamepadButton::DPadUp), 5.0F, 0.0F)), theme.accent));
    CHECK(!Near(harness->At(beside(xboxCenter(GamepadButton::DPadDown), 5.0F, 0.0F)), theme.accent,
                24));

    const auto playStationCenter = [&](GamepadButton button)
    { return gba::components::ControllerButtonCenter(right, GamepadLayout::PlayStation, button); };
    CHECK(Near(harness->At(beside(playStationCenter(GamepadButton::East), -9.0F, 0.0F)),
               theme.accent, 8));
    CHECK(!Near(harness->At(beside(playStationCenter(GamepadButton::South), -9.0F, 0.0F)),
                theme.accent, 24));

    // A highlighted button gets a ring just outside its edge.
    xbox.reading = {};
    xbox.highlighted = gba::GamepadMask(GamepadButton::North);
    harness->Frame(draw);
    const gba::Rect north = xboxCenter(GamepadButton::North);
    int ringPixels = 0;
    for (int dx = -2; dx <= 2; ++dx)
    {
        if (Distance(harness->At(north.x + static_cast<float>(dx), north.y - 15.5F),
                     theme.accent) <= 90)
        {
            ++ringPixels;
        }
    }
    CHECK(ringPixels > 0);
    CHECK(!Near(harness->At(beside(north, -9.0F, 0.0F)), theme.accent, 24));
}

TEST_CASE("Focused controls show a ring and receive key and controller choices", "[ui-e2e]")
{
    gba::memory::String error;
    const auto harness = CreateHarness(error);
    if (!harness)
    {
        SKIP("Needs an OpenGL 4.6 window: " << error);
    }
    const gba::UITheme theme = harness->Theme();
    gba::FocusNavigation focus;
    std::array<gba::Rect, 3> rects{};
    std::array<gba::FocusItem, 3> items{};
    std::size_t choice = 0U;
    const auto draw = [&](gba::UI& ui)
    {
        gba::BeginFocusFrame(focus);
        for (std::size_t index = 0; index < rects.size(); ++index)
        {
            rects[index] = ui.Reserve(200.0F, 40.0F);
            items[index] = gba::FocusControl(ui, focus, rects[index]);
        }
        [[maybe_unused]] const bool changed = gba::StepChoice(items[1], 3U, choice);
        gba::EndFocusFrame(focus);
    };
    // A strip just left of a control, where its ring is drawn.
    const auto ringInk = [&](std::size_t index)
    {
        const gba::Rect& rect = rects[index];
        // Whole pixels, so the strip holds exactly 50 of them.
        const gba::Rect strip{std::floor(rect.x) - 6.0F,
                              std::floor(rect.y + rect.height * 0.5F) - 5.0F, 5.0F, 10.0F};
        return 50 - harness->CountNear(strip, theme.canvas, 12);
    };

    harness->MoveTo(-100.0F, -100.0F);
    harness->Frame(draw);
    CHECK(focus.count == 3U);
    CHECK(ringInk(0) == 0);
    CHECK(!items[0].focused);

    // The first request shows the ring without moving or acting.
    focus.move = 1;
    harness->Frame(draw);
    CHECK(items[0].focused);
    CHECK(!items[0].activated);
    CHECK(ringInk(0) > 5);
    CHECK(ringInk(1) == 0);

    focus.move = 1;
    harness->Frame(draw);
    CHECK(items[1].focused);
    CHECK(!items[0].focused);
    CHECK(ringInk(1) > 5);
    CHECK(ringInk(0) == 0);

    focus.adjust = 1;
    harness->Frame(draw);
    CHECK(choice == 1U);
    focus.activate = true;
    harness->Frame(draw);
    CHECK(items[1].activated);
    CHECK(choice == 2U);
    harness->Frame(draw);
    CHECK(!items[1].activated);
    CHECK(choice == 2U);

    focus.visible = false;
    harness->Frame(draw);
    CHECK(ringInk(1) == 0);
    CHECK(!items[1].focused);
}

TEST_CASE("The title bar reports its buttons, moves, and resizes", "[ui-e2e]")
{
    gba::memory::String error;
    const auto harness = CreateHarness(error);
    if (!harness)
    {
        SKIP("Needs an OpenGL 4.6 window: " << error);
    }
    const gba::UITheme theme = harness->Theme();
    const float buttonWidth = static_cast<float>(gba::Window::titleBarButtonWidth);
    const float width = static_cast<float>(frameWidth);
    const float height = static_cast<float>(frameHeight);
    const float closeX = width - buttonWidth * 0.5F;
    const float maximizeX = closeX - buttonWidth;
    const float minimizeX = maximizeX - buttonWidth;
    gba::components::TitleBarResult result;
    const auto at = [&](float x, float y, bool clicked, bool isWindows)
    {
        const gba::components::TitleBarInput input{.width = width,
                                                   .height = height,
                                                   .scaleX = 1.0F,
                                                   .scaleY = 1.0F,
                                                   .mouseX = x,
                                                   .mouseY = y,
                                                   .mouseClicked = clicked,
                                                   .maximized = false,
                                                   .isWindows = isWindows};
        harness->Frame(
            [&](gba::UI& ui)
            { result = gba::components::DrawTitleBar(ui.Renderer(), theme, "TITLE", 0, input); });
        return result;
    };
    using gba::components::TitleBarAction;

    CHECK(at(closeX, 20.0F, true, true).action == TitleBarAction::Close);
    CHECK(result.height == Approx(static_cast<float>(gba::Window::titleBarHeight)));
    CHECK(at(maximizeX, 20.0F, true, true).action == TitleBarAction::ToggleMaximize);
    CHECK(at(minimizeX, 20.0F, true, true).action == TitleBarAction::Minimize);
    CHECK(at(width * 0.5F, 20.0F, true, true).action == TitleBarAction::Move);
    CHECK(at(width * 0.5F, 100.0F, true, true).action == TitleBarAction::None);
    CHECK(at(closeX, 20.0F, false, true).action == TitleBarAction::None);

    // Hovering the close button paints it in the selection color; others use the card color.
    CHECK(Near(harness->At(width - buttonWidth + 3.0F, 3.0F), theme.borderSelected));
    CHECK(Near(harness->At(width * 0.5F, 3.0F), theme.panel));
    [[maybe_unused]] const auto minimizeHover = at(minimizeX, 20.0F, false, true);
    CHECK(Near(harness->At(width - 3.0F * buttonWidth + 3.0F, 3.0F), theme.cardSelected));
    CHECK(harness->CountNear({0.0F, 0.0F, 200.0F, result.height}, theme.text, 8) > 20);

    // Without native frames, the window edges resize it.
    const auto left = at(2.0F, height * 0.5F, true, false);
    CHECK(left.action == TitleBarAction::Resize);
    CHECK(left.resizeEdge == gba::ResizeEdge::Left);
    const auto corner = at(width - 2.0F, height - 2.0F, true, false);
    CHECK(corner.action == TitleBarAction::Resize);
    CHECK(corner.resizeEdge == gba::ResizeEdge::BottomRight);
}

TEST_CASE("Flex containers share space and place widgets in order", "[ui-e2e]")
{
    gba::memory::String error;
    const auto harness = CreateHarness(error);
    if (!harness)
    {
        SKIP("Needs an OpenGL 4.6 window: " << error);
    }
    const gba::UITheme theme = harness->Theme();
    constexpr float gap = 10.0F;
    gba::Rect row;
    gba::Rect fixed;
    gba::Rect half;
    gba::Rect rest;
    float remaining = -1.0F;
    gba::Rect before;
    gba::Rect after;
    const auto draw = [&](gba::UI& ui)
    {
        ui.BeginFlexContainer(gba::FlexDirection::Row, 0.0F, 50.0F, gap, 0.0F, transparent, 0.0F);
        row = ui.LastRect();
        [[maybe_unused]] const bool fixedClicked =
            ui.FlexButton("FIXED", 100.0F, 0.0F, 0.0F, theme.card, theme.text);
        fixed = ui.LastRect();
        [[maybe_unused]] const bool halfClicked =
            ui.FlexButton("HALF", 50.0F, 0.0F, 0.5F, theme.card, theme.text);
        half = ui.LastRect();
        [[maybe_unused]] const bool restClicked =
            ui.FlexButton("REST", 0.0F, 0.0F, 0.0F, theme.accent, theme.accentText);
        rest = ui.LastRect();
        remaining = ui.RemainingSpace();
        ui.EndContainer();
        before = ui.Reserve(10.0F, 10.0F);
        ui.Spacer(30.0F);
        after = ui.Reserve(10.0F, 10.0F);
    };
    harness->Frame(draw);

    // A zero cross size stretches; a zero main size takes what is left.
    CHECK(row.width == Approx(frameWidth - 2.0F * rootPadding));
    CHECK(fixed.width == Approx(100.0F));
    CHECK(fixed.height == Approx(50.0F));
    // Grow adds that share of the space left after the basis.
    const float afterFixed = row.width - fixed.width - gap;
    CHECK(half.x == Approx(fixed.x + fixed.width + gap));
    CHECK(half.width == Approx(50.0F + 0.5F * (afterFixed - 50.0F)));
    CHECK(rest.x == Approx(half.x + half.width + gap));
    CHECK(rest.x + rest.width == Approx(row.x + row.width));
    CHECK(remaining == Approx(0.0F));
    CHECK(Near(harness->At(rest.x + 8.0F, Center(rest).y), theme.accent));

    // Widgets in a column are separated by the gap, and a spacer adds to it.
    CHECK(after.y == Approx(before.y + before.height + theme.componentSpacing + 30.0F));
}

TEST_CASE("Animations ease hover feedback over frames and then settle", "[ui-e2e]")
{
    gba::memory::String error;
    const auto harness = CreateHarness(error);
    if (!harness)
    {
        SKIP("Needs an OpenGL 4.6 window: " << error);
    }
    const gba::UITheme theme = harness->Theme();
    harness->SetAnimations(true);
    gba::Rect button;
    const auto draw = [&](gba::UI& ui)
    {
        [[maybe_unused]] const bool clicked = gba::components::PrimaryButton(ui, "PLAY", theme);
        button = ui.LastRect();
    };
    harness->Frame(draw);
    const gba::Rect sample{button.x + 8.0F, button.y + button.height * 0.5F, 0, 0};
    const Pixel idle = harness->At(sample);
    const gba::Color hoverColor = Hovered(theme.accent, theme.hoverBrightness);

    harness->MoveTo(Center(button));
    harness->Frame(draw);
    const Pixel firstFrame = harness->At(sample);
    // One frame in, the fill is partway between idle and hovered.
    CHECK(Brightness(firstFrame) > Brightness(idle));
    CHECK(!Near(firstFrame, hoverColor, 2));
    // Animating reports whether the previous frame still had values moving.
    harness->Frame(draw);
    CHECK(harness->UI().Animating());

    for (int frame = 0; frame < 90; ++frame)
    {
        harness->Frame(draw);
    }
    CHECK(Near(harness->At(sample), hoverColor));
    CHECK(!harness->UI().Animating());
}

TEST_CASE("Drawing the same screen for many frames does not grow memory", "[ui-e2e]")
{
    gba::memory::String error;
    const auto harness = CreateHarness(error);
    if (!harness)
    {
        SKIP("Needs an OpenGL 4.6 window: " << error);
    }
    const gba::UITheme theme = harness->Theme();
    constexpr std::array<std::string_view, 3> options{"NAME", "SIZE", "RECENT"};
    std::size_t sort = 0;
    bool menuOpen = false;
    float scrollOffset = 0.0F;
    gba::TextEdit search(64);
    // A screen like the library: strings built every frame, a scroll area, and many widgets.
    const auto draw = [&](gba::UI& ui)
    {
        gba::components::SectionLabel(ui, "GAME LIBRARY", theme);
        ui.Text(gba::memory::String("HEADER") + "  " + "BATMANBEGINS", gba::TextRole::Caption,
                theme.text);
        ui.Text(gba::memory::String("MAKER") + "  " + "69" + "   " +
                    gba::memory::String("REVISION") + "  " + std::to_string(0).c_str(),
                gba::TextRole::Caption, theme.text);
        [[maybe_unused]] const auto event =
            ui.TextInput("search", search, "SEARCH GAMES", false, 0.0F, theme.controlHeight);
        [[maybe_unused]] const bool sorted = gba::components::RadioGroup(ui, options, sort, theme);
        [[maybe_unused]] const bool picked =
            gba::components::Dropdown(ui, options, sort, menuOpen, theme);
        [[maybe_unused]] const float width = ui.BeginScrollArea(200.0F, 900.0F, scrollOffset);
        for (int row = 0; row < 12; ++row)
        {
            const auto label = gba::memory::String("GAME ") + std::to_string(row).c_str();
            [[maybe_unused]] const bool clicked =
                ui.FlexButton(label, 0.0F, 60.0F, 0.0F, theme.card, theme.text);
        }
        ui.EndContainer();
    };
    harness->MoveTo(200.0F, 300.0F);
    for (int frame = 0; frame < 120; ++frame)
    {
        harness->Frame(draw);
    }
    const auto settled = gba::memory::GetUsage();
    for (int frame = 0; frame < 3000; ++frame)
    {
        harness->Frame(draw);
    }
    const auto after = gba::memory::GetUsage();
    // The same widgets are live every frame, so neither live nor committed memory may creep.
    CHECK(after.liveAllocations == settled.liveAllocations);
    CHECK(after.inUseBytes == settled.inUseBytes);
    CHECK(after.committedBytes <= settled.committedBytes + 64U * 1024U);
}

TEST_CASE("The app icon is drawn in the current theme and rebuilt when it changes", "[ui-e2e]")
{
    gba::memory::String error;
    const auto harness = CreateHarness(error);
    if (!harness)
    {
        SKIP("Needs an OpenGL 4.6 window: " << error);
    }
    gba::components::AppIconCache icons(harness->Renderer());
    CHECK(icons.Texture(32) == 0U);

    const gba::UITheme xbox = ThemeFor(gba::UIColorTheme::Xbox);
    const gba::UITheme light = ThemeFor(gba::UIColorTheme::Light);
    icons.SetColors(gba::AppIconColorsFor(xbox));
    const GLuint xboxTexture = icons.Texture(32);
    REQUIRE(xboxTexture != 0U);
    CHECK(icons.Texture(32) == xboxTexture);
    CHECK(icons.Texture(48) != xboxTexture);

    gba::Rect image;
    GLuint texture = xboxTexture;
    const auto draw = [&](gba::UI& ui)
    {
        ui.Image(texture, 32.0F, 32.0F);
        image = ui.LastRect();
    };
    // A point on the console body, which takes the theme's text color.
    const auto body = [&] { return harness->At(image.x + 7.5F, image.y + 20.5F); };
    harness->Frame(draw);
    CHECK(Near(body(), gba::AppIconColorsFor(xbox).body));
    CHECK(Near(harness->At(image.x + 0.5F, image.y + 0.5F), harness->Theme().canvas));

    // Changing colors replaces the textures; the same colors keep them.
    icons.SetColors(gba::AppIconColorsFor(light));
    texture = icons.Texture(32);
    REQUIRE(texture != 0U);
    harness->Frame(draw);
    CHECK(Near(body(), gba::AppIconColorsFor(light).body));
    icons.SetColors(gba::AppIconColorsFor(light));
    CHECK(icons.Texture(32) == texture);
}

TEST_CASE("Text keeps its pixel size while buttons follow the space they are given", "[ui-e2e]")
{
    gba::memory::String error;
    const auto harness = CreateHarness(error);
    if (!harness)
    {
        SKIP("Needs an OpenGL 4.6 window: " << error);
    }
    gba::UITheme base = ThemeFor(gba::UIColorTheme::Xbox);
    harness->UI().SetTheme(gba::ThemeForDisplay(base, 1.0F));
    gba::Rect narrow;
    gba::Rect wide;
    const auto draw = [&](gba::UI& ui)
    {
        const gba::UITheme& theme = ui.Theme();
        // The same button in a narrow and a wide row, as in a small and a large window.
        for (const float rowWidth : {240.0F, 640.0F})
        {
            ui.BeginFlexContainer(gba::FlexDirection::Row, rowWidth, theme.controlHeight, 0.0F,
                                  0.0F, transparent, 0.0F);
            [[maybe_unused]] const bool clicked = ui.FlexButton(
                "PLAY", 0.0F, theme.controlHeight, 1.0F, theme.accent, theme.accentText);
            (rowWidth < 300.0F ? narrow : wide) = ui.LastRect();
            ui.EndContainer();
        }
    };
    harness->Frame(draw);
    const gba::UITheme& theme = harness->Theme();
    const gba::Typography type = harness->UI().Type();

    // Buttons stretch with the room they are given, but their height and text do not change.
    CHECK(narrow.width == Approx(240.0F));
    CHECK(wide.width == Approx(640.0F));
    CHECK(narrow.height == Approx(wide.height));
    const int narrowText = harness->InkRows(narrow, theme.accentText);
    CHECK(narrowText == static_cast<int>(type.Height(gba::TextRole::Label)));
    CHECK(harness->InkRows(wide, theme.accentText) == narrowText);

    // A larger text size draws taller glyphs, and controls grow to hold them.
    base.textScale = 2.0F;
    harness->UI().SetTheme(gba::ThemeForDisplay(base, 1.0F));
    harness->Frame(draw);
    const gba::Typography largeType = harness->UI().Type();
    const int largeText = harness->InkRows(narrow, theme.accentText);
    CHECK(largeText == static_cast<int>(largeType.Height(gba::TextRole::Label)));
    CHECK(largeText > narrowText);
    CHECK(narrow.height >= static_cast<float>(largeText) + 20.0F);
    CHECK(harness->InkRows(wide, theme.accentText) == largeText);
}
