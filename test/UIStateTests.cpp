#include "Config.hpp"
#include "KeyBindings.hpp"
#include "KeyCode.hpp"
#include "UI/Animation.hpp"
#include "UI/AppIcon.hpp"
#include "UI/Focus.hpp"
#include "UI/TextEdit.hpp"
#include "UI/Typography.hpp"
#include "UI/UI.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>

TEST_CASE("Approach eases toward a target independent of frame rate")
{
    using gba::animation::Approach;
    REQUIRE(Approach(0.0F, 1.0F, 10.0F, 0.0F) == 0.0F);
    REQUIRE(Approach(0.0F, 1.0F, 0.0F, 0.016F) == 1.0F);

    const float oneStep = Approach(0.0F, 1.0F, 10.0F, 0.1F);
    const float twoHalfSteps = Approach(Approach(0.0F, 1.0F, 10.0F, 0.05F), 1.0F, 10.0F, 0.05F);
    REQUIRE(oneStep == Catch::Approx(twoHalfSteps).margin(1e-5F));
    REQUIRE(oneStep > 0.6F);
    REQUIRE(oneStep < 0.7F);

    float value = 0.0F;
    for (int frame = 0; frame < 120; ++frame)
    {
        value = Approach(value, 1.0F, 14.0F, 1.0F / 60.0F);
    }
    // Close values snap, so animations settle exactly on their target.
    REQUIRE(value == 1.0F);
}

TEST_CASE("Easing curves start at zero, end at one, and stay in shape")
{
    using namespace gba::animation;
    REQUIRE(EaseOutCubic(0.0F) == 0.0F);
    REQUIRE(EaseOutCubic(1.0F) == 1.0F);
    REQUIRE(EaseOutCubic(0.5F) > 0.5F);
    REQUIRE(EaseOutCubic(2.0F) == 1.0F);
    REQUIRE(EaseInOutCubic(0.0F) == 0.0F);
    REQUIRE(EaseInOutCubic(0.5F) == Catch::Approx(0.5F));
    REQUIRE(EaseInOutCubic(1.0F) == Catch::Approx(1.0F));
    REQUIRE(EaseOutBack(0.0F) == Catch::Approx(0.0F).margin(1e-6F));
    REQUIRE(EaseOutBack(1.0F) == Catch::Approx(1.0F));
    REQUIRE(EaseOutBack(0.7F) > 1.0F);
    for (int step = 0; step <= 40; ++step)
    {
        const float pulse = Pulse(static_cast<double>(step) * 0.05, 0.6F);
        REQUIRE(pulse >= 0.0F);
        REQUIRE(pulse <= 1.0F);
    }
    REQUIRE(Pulse(0.0, 1.0F) == Catch::Approx(0.0F).margin(1e-6F));
    REQUIRE(Pulse(0.5, 1.0F) == Catch::Approx(1.0F));
}

TEST_CASE("Color helpers blend, fade, and brighten")
{
    using namespace gba::animation;
    const gba::Color black{0.0F, 0.0F, 0.0F, 1.0F};
    const gba::Color white{1.0F, 1.0F, 1.0F, 0.5F};
    const auto middle = Lerp(black, white, 0.5F);
    REQUIRE(middle.r == Catch::Approx(0.5F));
    REQUIRE(middle.a == Catch::Approx(0.75F));
    REQUIRE(WithOpacity(black, 0.25F).a == Catch::Approx(0.25F));
    REQUIRE(WithOpacity(black, 2.0F).a == Catch::Approx(1.0F));
    const gba::Color grey{0.5F, 0.5F, 0.5F, 1.0F};
    REQUIRE(Brighten(grey, 0.5F).g == Catch::Approx(0.75F));
    REQUIRE(Brighten(grey, -0.5F).g == Catch::Approx(0.25F));
    REQUIRE(Brighten(grey, 0.5F).a == Catch::Approx(1.0F));
}

TEST_CASE("Widget hashes are stable and distinguish labels")
{
    using gba::animation::Hash;
    REQUIRE(Hash("PLAY") == Hash("PLAY"));
    REQUIRE(Hash("PLAY") != Hash("PLAY "));
    REQUIRE(Hash("PLAY", 1U) != Hash("PLAY", 2U));
}

TEST_CASE("Animation store remembers, resets, and forgets values")
{
    gba::AnimationStore store;
    store.BeginFrame(1.0F / 60.0F, true);
    const float first = store.Animate(1U, 1.0F, 10.0F, 0.0F);
    REQUIRE(first > 0.0F);
    REQUIRE(first < 1.0F);
    REQUIRE(store.Animate(2U, 5.0F, 10.0F) == 5.0F);

    store.BeginFrame(1.0F / 60.0F, true);
    REQUIRE(store.Active());
    const float second = store.Animate(1U, 1.0F, 10.0F, 0.0F);
    REQUIRE(second > first);

    store.Reset(1U, 0.25F);
    store.BeginFrame(0.0F, true);
    REQUIRE(store.Animate(1U, 1.0F, 10.0F, 0.0F) == Catch::Approx(0.25F));

    // Disabled animations jump straight to their targets.
    store.BeginFrame(1.0F / 60.0F, false);
    REQUIRE_FALSE(store.Enabled());
    REQUIRE(store.Animate(1U, 0.0F, 10.0F, 1.0F) == 0.0F);
    REQUIRE(store.Animate(3U, 0.75F, 10.0F, 0.0F) == 0.75F);

    // Values that stop being requested are dropped and restart from their initial value.
    for (int frame = 0; frame < 120; ++frame)
    {
        store.BeginFrame(1.0F / 60.0F, true);
        [[maybe_unused]] const float kept = store.Animate(3U, 0.75F, 10.0F, 0.0F);
    }
    REQUIRE(store.Size() == 1U);
    store.BeginFrame(1.0F / 60.0F, true);
    REQUIRE_FALSE(store.Active());
    REQUIRE(store.Animate(1U, 1.0F, 10.0F, 0.0F) < 0.5F);
}

TEST_CASE("Focus navigation shows the highlight first, then moves within the controls")
{
    gba::FocusNavigation focus;
    const auto drawFrame = [&focus](std::size_t controls)
    {
        gba::BeginFocusFrame(focus);
        focus.next = controls;
        gba::EndFocusFrame(focus);
    };
    drawFrame(3U);
    CHECK(!focus.visible);
    CHECK(focus.count == 3U);

    // The first press only shows where the highlight is.
    focus.move = 1;
    gba::BeginFocusFrame(focus);
    CHECK(focus.visible);
    CHECK(focus.focused == 0U);
    CHECK(focus.reveal);
    CHECK(focus.frameAdjust == 0);
    focus.next = 3U;
    gba::EndFocusFrame(focus);

    focus.move = 1;
    drawFrame(3U);
    CHECK(focus.focused == 1U);
    // Moves stop at either end instead of wrapping.
    focus.move = 1;
    drawFrame(3U);
    focus.move = 1;
    drawFrame(3U);
    CHECK(focus.focused == 2U);
    focus.move = -1;
    drawFrame(3U);
    CHECK(focus.focused == 1U);

    // Adjust and activate reach the focused control for one frame only.
    focus.adjust = -1;
    focus.activate = true;
    gba::BeginFocusFrame(focus);
    CHECK(focus.frameAdjust == -1);
    CHECK(focus.frameActivate);
    CHECK(focus.adjust == 0);
    CHECK(!focus.activate);
    focus.next = 3U;
    gba::EndFocusFrame(focus);
    CHECK(focus.frameAdjust == 0);
    CHECK(!focus.frameActivate);

    // A page that loses controls keeps the highlight on its last one.
    drawFrame(1U);
    drawFrame(1U);
    CHECK(focus.focused == 0U);

    gba::ResetFocus(focus);
    CHECK(!focus.visible);
    CHECK(focus.focused == 0U);
}

TEST_CASE("Focus navigation scrolls the focused control into view")
{
    gba::FocusNavigation focus;
    const gba::Rect viewport{0.0F, 100.0F, 400.0F, 300.0F};
    float scrollOffset = 50.0F;

    // Nothing scrolls without a move to reveal.
    focus.focusedRect = gba::Rect{0.0F, 500.0F, 100.0F, 40.0F};
    gba::RevealFocus(focus, viewport, scrollOffset, 10.0F);
    CHECK(scrollOffset == Catch::Approx(50.0F));

    focus.reveal = true;
    gba::RevealFocus(focus, viewport, scrollOffset, 10.0F);
    CHECK(scrollOffset == Catch::Approx(50.0F + 500.0F + 40.0F - (100.0F + 300.0F - 10.0F)));
    CHECK(!focus.reveal);

    focus.reveal = true;
    focus.focusedRect = gba::Rect{0.0F, 80.0F, 100.0F, 40.0F};
    scrollOffset = 200.0F;
    gba::RevealFocus(focus, viewport, scrollOffset, 10.0F);
    CHECK(scrollOffset == Catch::Approx(200.0F - 30.0F));

    // A control above the content's start scrolls to the top and no further.
    focus.reveal = true;
    focus.focusedRect = gba::Rect{0.0F, -500.0F, 100.0F, 40.0F};
    gba::RevealFocus(focus, viewport, scrollOffset, 10.0F);
    CHECK(scrollOffset == Catch::Approx(0.0F));
}

TEST_CASE("Focused choice groups step with left and right and cycle when chosen")
{
    std::size_t selected = 1U;
    CHECK(!gba::StepChoice({}, 3U, selected));
    CHECK(gba::StepChoice({true, false, -1}, 3U, selected));
    CHECK(selected == 0U);
    CHECK(!gba::StepChoice({true, false, -1}, 3U, selected));
    CHECK(selected == 0U);
    CHECK(gba::StepChoice({true, false, 1}, 3U, selected));
    CHECK(gba::StepChoice({true, false, 1}, 3U, selected));
    CHECK(selected == 2U);
    CHECK(!gba::StepChoice({true, false, 1}, 3U, selected));
    CHECK(gba::StepChoice({true, true, 0}, 3U, selected));
    CHECK(selected == 0U);
    CHECK(!gba::StepChoice({true, true, 0}, 0U, selected));
}

TEST_CASE("Text edits insert and delete at the cursor")
{
    gba::TextEdit edit;
    REQUIRE(edit.Empty());
    REQUIRE(edit.Insert(U'a'));
    REQUIRE(edit.Insert(U'c'));
    REQUIRE(edit.Apply(gba::TextEditKey::Left));
    REQUIRE(edit.Insert(U'b'));
    REQUIRE(edit.Text() == "abc");
    REQUIRE(edit.Cursor() == 2U);

    REQUIRE(edit.Apply(gba::TextEditKey::Home));
    REQUIRE_FALSE(edit.Apply(gba::TextEditKey::Home));
    REQUIRE_FALSE(edit.Apply(gba::TextEditKey::Backspace));
    REQUIRE(edit.Apply(gba::TextEditKey::Delete));
    REQUIRE(edit.Text() == "bc");
    REQUIRE(edit.Apply(gba::TextEditKey::End));
    REQUIRE_FALSE(edit.Apply(gba::TextEditKey::Delete));
    REQUIRE_FALSE(edit.Apply(gba::TextEditKey::Right));
    REQUIRE(edit.Apply(gba::TextEditKey::Backspace));
    REQUIRE(edit.Text() == "b");

    // Control characters, surrogates, and out-of-range code points are rejected.
    REQUIRE_FALSE(edit.Insert(U'\n'));
    REQUIRE_FALSE(edit.Insert(U'\t'));
    REQUIRE_FALSE(edit.Insert(0x7FU));
    REQUIRE_FALSE(edit.Insert(0xD800U));
    REQUIRE_FALSE(edit.Insert(0x110000U));
    REQUIRE(edit.Text() == "b");

    edit.Clear();
    REQUIRE(edit.Empty());
    REQUIRE(edit.Cursor() == 0U);
}

TEST_CASE("Text edits treat multi-byte characters as one column")
{
    gba::TextEdit edit;
    REQUIRE(edit.Insert(U'n'));
    REQUIRE(edit.Insert(char32_t{0xF1U}));    // two bytes
    REQUIRE(edit.Insert(char32_t{0x20ACU}));  // three bytes
    REQUIRE(edit.Insert(char32_t{0x1F3AEU})); // four bytes
    REQUIRE(edit.Text().size() == 10U);
    REQUIRE(edit.Columns() == 4U);
    REQUIRE(edit.CursorColumn() == 4U);

    REQUIRE(edit.Apply(gba::TextEditKey::Left));
    REQUIRE(edit.Cursor() == 6U);
    REQUIRE(edit.CursorColumn() == 3U);
    REQUIRE(edit.Apply(gba::TextEditKey::Backspace));
    REQUIRE(edit.Text() == "n\xC3\xB1\xF0\x9F\x8E\xAE");
    REQUIRE(edit.CursorColumn() == 2U);
    REQUIRE(edit.Apply(gba::TextEditKey::Delete));
    REQUIRE(edit.Text() == "n\xC3\xB1");

    edit.SetCursorColumn(1U);
    REQUIRE(edit.Cursor() == 1U);
    edit.SetCursorColumn(99U);
    REQUIRE(edit.Cursor() == edit.Text().size());
}

TEST_CASE("Text edits respect their size limit")
{
    gba::TextEdit edit(4U);
    REQUIRE(edit.Insert(U'a'));
    REQUIRE(edit.Insert(U'b'));
    REQUIRE(edit.Insert(U'c'));
    REQUIRE_FALSE(edit.Insert(char32_t{0xF1U}));
    REQUIRE(edit.Insert(U'd'));
    REQUIRE_FALSE(edit.Insert(U'e'));
    REQUIRE(edit.Text() == "abcd");

    // SetText trims to the limit without splitting a character.
    edit.SetText("ab\xC3\xB1x");
    REQUIRE(edit.Text() == "ab\xC3\xB1");
    edit.SetText("abc\xC3\xB1");
    REQUIRE(edit.Text() == "abc");
    REQUIRE(edit.Cursor() == 3U);
}

TEST_CASE("Xbox theme config selects the green dashboard palette")
{
    std::istringstream config("color_theme = xbox\n");
    const auto settings = gba::ParseConfig(config);
    REQUIRE(settings.uiTheme.colorTheme == gba::UIColorTheme::Xbox);
    REQUIRE(settings.uiTheme.accent.r == Catch::Approx(0x10 / 255.0F));
    REQUIRE(settings.uiTheme.accent.g == Catch::Approx(0x7C / 255.0F));
    REQUIRE(settings.uiTheme.accent.b == Catch::Approx(0x10 / 255.0F));
    REQUIRE(settings.uiTheme.canvas.r == Catch::Approx(0x0A / 255.0F));
    REQUIRE(settings.uiTheme.text.r == Catch::Approx(0xF2 / 255.0F));
}

TEST_CASE("Bundled Xbox theme config loads its palette and the shared layout")
{
    const auto settings =
        gba::LoadConfig(gba::memory::String(GBA_SOURCE_DIR) + "/config/xbox.conf");
    REQUIRE(settings.uiTheme.colorTheme == gba::UIColorTheme::Xbox);
    REQUIRE(settings.animations);
    REQUIRE(settings.uiTheme.radius == Catch::Approx(gba::defaultUITheme.radius));
    REQUIRE(settings.uiTheme.buttonRadius == Catch::Approx(gba::defaultUITheme.buttonRadius));
    REQUIRE(settings.uiTheme.borderSelected.g == Catch::Approx(0xC2 / 255.0F));
}

TEST_CASE("Animation preference parses, validates, and saves")
{
    std::istringstream off("animations = off\n");
    REQUIRE_FALSE(gba::ParseConfig(off).animations);
    std::istringstream on("animations = on\n");
    REQUIRE(gba::ParseConfig(on).animations);
    std::istringstream invalid("animations = sometimes\n");
    REQUIRE_THROWS_AS(gba::ParseConfig(invalid), std::runtime_error);

    const auto path =
        std::filesystem::temp_directory_path() / "gameboy-advance-emulator-animation-config.conf";
    gba::AppConfig config;
    config.animations = false;
    gba::SetColorTheme(config.uiTheme, gba::UIColorTheme::Xbox);
    gba::SaveConfig(path.string(), config);
    const auto loaded = gba::LoadConfig(path.string());
    REQUIRE_FALSE(loaded.animations);
    REQUIRE(loaded.uiTheme.colorTheme == gba::UIColorTheme::Xbox);
    std::filesystem::remove(path);
}

TEST_CASE("Font scale parses, validates, and saves")
{
    std::istringstream unset("animations = on\n");
    REQUIRE(gba::ParseConfig(unset).uiTheme.textScale == Catch::Approx(1.0F));
    std::istringstream large("font_scale = 1.5\n");
    REQUIRE(gba::ParseConfig(large).uiTheme.textScale == Catch::Approx(1.5F));
    for (const char* invalid :
         {"font_scale = 0.5\n", "font_scale = 2.5\n", "font_scale = big\n", "font_scale = 1.5x\n"})
    {
        std::istringstream input(invalid);
        REQUIRE_THROWS_AS(gba::ParseConfig(input), std::runtime_error);
    }
    // Changing the color theme keeps the chosen text size.
    std::istringstream themed("font_scale = 1.25\ncolor_theme = matrix\n");
    REQUIRE(gba::ParseConfig(themed).uiTheme.textScale == Catch::Approx(1.25F));

    const auto path =
        std::filesystem::temp_directory_path() / "gameboy-advance-emulator-font-scale.conf";
    gba::AppConfig config;
    config.uiTheme.textScale = 1.25F;
    gba::SaveConfig(path.string(), config);
    REQUIRE(gba::LoadConfig(path.string()).uiTheme.textScale == Catch::Approx(1.25F));
    config.uiTheme.textScale = 3.0F;
    REQUIRE_THROWS_AS(gba::SaveConfig(path.string(), config), std::runtime_error);
    std::filesystem::remove(path);
}

TEST_CASE("Display themes size text and controls by density and text size, not window size")
{
    gba::UITheme base;
    gba::SetColorTheme(base, gba::UIColorTheme::Xbox);

    // At the usual density and text size, the theme keeps its own lengths.
    const gba::UITheme normal = gba::ThemeForDisplay(base, 1.0F);
    REQUIRE(normal.componentScale == Catch::Approx(1.0F));
    REQUIRE(normal.textScale == Catch::Approx(1.0F));
    REQUIRE(normal.margin == Catch::Approx(base.margin));
    REQUIRE(normal.componentSpacing == Catch::Approx(base.componentSpacing));
    REQUIRE(normal.controlHeight == Catch::Approx(base.controlHeight));

    // A high-density display doubles every length, so things look the same size on screen.
    const gba::UITheme dense = gba::ThemeForDisplay(base, 2.0F);
    REQUIRE(dense.componentScale == Catch::Approx(2.0F));
    REQUIRE(dense.margin == Catch::Approx(2.0F * base.margin));
    REQUIRE(dense.controlHeight == Catch::Approx(2.0F * base.controlHeight));

    // A larger text size enlarges glyphs but not spacing; controls grow only to fit labels.
    base.textScale = 2.0F;
    const gba::UITheme large = gba::ThemeForDisplay(base, 1.0F);
    const gba::Typography normalType{normal.componentScale * normal.textScale};
    const gba::Typography largeType{large.componentScale * large.textScale};
    REQUIRE(largeType.Height(gba::TextRole::Body) > normalType.Height(gba::TextRole::Body));
    REQUIRE(large.margin == Catch::Approx(normal.margin));
    REQUIRE(large.componentSpacing == Catch::Approx(normal.componentSpacing));
    REQUIRE(large.controlHeight >= largeType.Height(gba::TextRole::Label) + 20.0F);

    // Out-of-range text sizes are clamped.
    base.textScale = 9.0F;
    REQUIRE(gba::ThemeForDisplay(base, 1.0F).textScale == Catch::Approx(gba::maximumTextScale));
    base.textScale = 0.1F;
    REQUIRE(gba::ThemeForDisplay(base, 1.0F).textScale == Catch::Approx(gba::minimumTextScale));
}

TEST_CASE("Thumbnail cache directory sits beside the default save directory")
{
    const std::filesystem::path saves(gba::DefaultSaveDataDirectory());
    const std::filesystem::path thumbnails(gba::DefaultThumbnailCacheDirectory());
    REQUIRE(thumbnails.parent_path() == saves.parent_path());
    REQUIRE(thumbnails.filename() == "thumbnails");
}

TEST_CASE("Text roles step down in size and keep bitmap glyphs on whole pixels")
{
    const gba::Typography type{1.35F};
    using gba::TextRole;
    REQUIRE(type.GlyphScale(TextRole::Heading1) > type.GlyphScale(TextRole::Heading2));
    REQUIRE(type.GlyphScale(TextRole::Heading2) > type.GlyphScale(TextRole::Body));
    REQUIRE(type.GlyphScale(TextRole::Title) >= type.GlyphScale(TextRole::Body));
    for (const auto role : {TextRole::Heading1, TextRole::Heading2, TextRole::Title, TextRole::Body,
                            TextRole::Label, TextRole::Caption})
    {
        const float glyph = type.GlyphScale(role);
        REQUIRE(glyph >= 1.0F);
        REQUIRE(glyph == Catch::Approx(std::round(glyph)));
        REQUIRE(type.Height(role) == Catch::Approx(7.0F * glyph));
    }
    REQUIRE(gba::StyleFor(TextRole::Heading1).weight == gba::FontWeight::Bold);
    REQUIRE(gba::StyleFor(TextRole::Body).weight == gba::FontWeight::Regular);
    REQUIRE(gba::StyleFor(TextRole::Caption).opacity < gba::StyleFor(TextRole::Body).opacity);
    REQUIRE(type.Tint(TextRole::Caption, {1.0F, 1.0F, 1.0F, 1.0F}).a ==
            Catch::Approx(gba::StyleFor(TextRole::Caption).opacity));

    // Bold text is wider by its offset; fitting adds an ellipsis only when needed.
    REQUIRE(type.Width("AB", TextRole::Label) >
            gba::Renderer2D::MeasureText("AB", type.GlyphScale(TextRole::Label)));
    const float width = type.Width("LIBRARY", TextRole::Body);
    REQUIRE(type.Fit("LIBRARY", TextRole::Body, width) == "LIBRARY");
    const auto shortened = type.Fit("GAME BOY ADVANCE", TextRole::Body, width);
    REQUIRE(shortened.ends_with("..."));
    REQUIRE(type.Width(shortened, TextRole::Body) <= width);
}

TEST_CASE("Key names round-trip and ignore case")
{
    for (int index = 1; index < static_cast<int>(gba::KeyCode::Count); ++index)
    {
        const auto key = static_cast<gba::KeyCode>(index);
        REQUIRE(gba::ParseKeyName(gba::KeyName(key)) == key);
    }
    REQUIRE(gba::ParseKeyName("pageup") == gba::KeyCode::PageUp);
    REQUIRE(gba::KeyOffset(gba::KeyCode::A, 25) == gba::KeyCode::Z);
    REQUIRE(gba::KeyOffset(gba::KeyCode::F1, 11) == gba::KeyCode::F12);
    REQUIRE_FALSE(gba::ParseKeyName("").has_value());
    REQUIRE_FALSE(gba::ParseKeyName("Hyper").has_value());
}

TEST_CASE("Key bindings swap on conflict and map keys to KEYINPUT bits")
{
    gba::KeyBindings bindings;
    REQUIRE(gba::ButtonsForKey(bindings, gba::KeyCode::Z) == gba::ButtonMask(gba::GbaButton::A));
    REQUIRE(gba::ButtonsForKey(bindings, gba::KeyCode::S) == (1U << 8U));
    REQUIRE(gba::ButtonsForKey(bindings, gba::KeyCode::A) == (1U << 9U));
    REQUIRE(gba::ButtonsForKey(bindings, gba::KeyCode::Q) == 0U);

    // X already presses B, so binding it to A gives B the old A key.
    gba::BindKey(bindings, gba::GbaButton::A, gba::KeyCode::X);
    REQUIRE(bindings.Key(gba::GbaButton::A) == gba::KeyCode::X);
    REQUIRE(bindings.Key(gba::GbaButton::B) == gba::KeyCode::Z);

    // Escape is reserved for the pause menu.
    gba::BindKey(bindings, gba::GbaButton::Start, gba::KeyCode::Escape);
    REQUIRE(bindings.Key(gba::GbaButton::Start) == gba::KeyCode::Enter);
    REQUIRE_FALSE(gba::IsBindableKey(gba::KeyCode::Escape));
    REQUIRE_FALSE(gba::IsBindableKey(gba::KeyCode::Other));

    REQUIRE(gba::ButtonFromConfigKey("key_select") == gba::GbaButton::Select);
    REQUIRE_FALSE(gba::ButtonFromConfigKey("key_turbo").has_value());
}

TEST_CASE("Control bindings parse from config and reject unknown or reserved keys")
{
    std::istringstream config("key_a = space\nkey_start = Numpad5\n");
    const auto settings = gba::ParseConfig(config);
    REQUIRE(settings.controls.Key(gba::GbaButton::A) == gba::KeyCode::Space);
    REQUIRE(settings.controls.Key(gba::GbaButton::Start) == gba::KeyCode::Numpad5);
    REQUIRE(settings.controls.Key(gba::GbaButton::B) == gba::KeyCode::X);
    std::istringstream unknown("key_a = Hyper\n");
    REQUIRE_THROWS_AS(gba::ParseConfig(unknown), std::runtime_error);
    std::istringstream reserved("key_b = Escape\n");
    REQUIRE_THROWS_AS(gba::ParseConfig(reserved), std::runtime_error);
}

TEST_CASE("Every theme shares one layout")
{
    constexpr std::array themes{gba::UIColorTheme::Light, gba::UIColorTheme::CatppuccinMocha,
                                gba::UIColorTheme::Matrix, gba::UIColorTheme::Nightly,
                                gba::UIColorTheme::Xbox};
    const auto& layout = gba::defaultUITheme;
    for (const auto colorTheme : themes)
    {
        gba::UITheme theme;
        // Start from altered sizes to prove the theme resets them.
        theme.componentSpacing = 99.0F;
        theme.radius = 99.0F;
        gba::SetColorTheme(theme, colorTheme);
        CHECK(theme.componentSpacing == Catch::Approx(layout.componentSpacing));
        CHECK(theme.componentPadding == Catch::Approx(layout.componentPadding));
        CHECK(theme.margin == Catch::Approx(layout.margin));
        CHECK(theme.radius == Catch::Approx(layout.radius));
        CHECK(theme.borderWidth == Catch::Approx(layout.borderWidth));
        CHECK(theme.controlHeight == Catch::Approx(layout.controlHeight));
        CHECK(theme.buttonRadius == Catch::Approx(layout.buttonRadius));
    }
}

TEST_CASE("The app icon is drawn in the theme's colors")
{
    gba::UITheme light;
    gba::SetColorTheme(light, gba::UIColorTheme::Light);
    gba::UITheme xbox;
    gba::SetColorTheme(xbox, gba::UIColorTheme::Xbox);
    const auto colors = gba::AppIconColorsFor(light);
    REQUIRE(colors.tile == light.canvas);
    REQUIRE(colors.nearHill == light.accent);
    REQUIRE(colors.buttonB == light.borderSelected);
    REQUIRE_FALSE(gba::AppIconColorsFor(xbox) == colors);

    constexpr int size = 64;
    const auto rgba = gba::RenderAppIcon(size, colors);
    REQUIRE(rgba.size() == static_cast<std::size_t>(size * size * 4));
    const auto channel = [](const auto& image, int imageSize, int x, int y, int index)
    { return static_cast<int>(image[static_cast<std::size_t>((y * imageSize + x) * 4 + index)]); };
    const auto matches = [&](const auto& image, int imageSize, int x, int y, gba::Color color)
    {
        const auto near = [](int byte, float value)
        { return std::abs(byte - static_cast<int>(std::lround(value * 255.0F))) <= 1; };
        return near(channel(image, imageSize, x, y, 0), color.r) &&
               near(channel(image, imageSize, x, y, 1), color.g) &&
               near(channel(image, imageSize, x, y, 2), color.b) &&
               channel(image, imageSize, x, y, 3) == 255;
    };
    // The rounded tile leaves the corners transparent.
    REQUIRE(channel(rgba, size, 0, 0, 3) == 0);
    REQUIRE(channel(rgba, size, size - 1, size - 1, 3) == 0);
    // The console body, the near hill on its screen, and the speaker grille.
    REQUIRE(matches(rgba, size, 14, 40, colors.body));
    REQUIRE(matches(rgba, size, 37, 30, colors.nearHill));
    REQUIRE(matches(rgba, size, 31, 9, colors.detail));

    // Blue-green-red order swaps the outer channels.
    const auto bgra = gba::RenderAppIcon(size, colors, gba::PixelOrder::Bgra);
    REQUIRE(channel(bgra, size, 14, 40, 0) == channel(rgba, size, 14, 40, 2));
    REQUIRE(channel(bgra, size, 14, 40, 2) == channel(rgba, size, 14, 40, 0));

    // Small icons leave out the grille, which would only blur.
    constexpr int smallSize = 16;
    const auto small = gba::RenderAppIcon(smallSize, colors);
    REQUIRE(matches(small, smallSize, 7, 2, colors.body));
}
