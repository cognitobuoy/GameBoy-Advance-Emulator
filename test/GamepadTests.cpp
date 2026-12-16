#include "Config.hpp"
#include "Gamepad.hpp"
#include "KeyBindings.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <array>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <sstream>
#include <stdexcept>

namespace
{
using Catch::Approx;
using gba::GamepadButton;
using gba::GamepadMask;
using gba::GbaButton;

// A report with both sticks centred, no hat direction, and nothing else held.
template <std::size_t Size>
[[nodiscard]] std::array<std::uint8_t, Size>
IdleSonyReport(std::uint8_t reportId, std::size_t start, std::size_t faceOffset)
{
    std::array<std::uint8_t, Size> report{};
    report[0] = reportId;
    for (std::size_t axis = 0; axis < 4U; ++axis)
    {
        report[start + axis] = 0x80U;
    }
    report[start + faceOffset] = 0x08U;
    return report;
}
} // namespace

TEST_CASE("Controller button names round-trip and ignore case")
{
    for (std::size_t index = 0; index < gba::gamepadButtonCount; ++index)
    {
        const auto button = static_cast<GamepadButton>(index);
        REQUIRE(gba::ParseGamepadButtonName(gba::GamepadButtonName(button)) == button);
        REQUIRE(!gba::GamepadButtonLabelKey(button, gba::GamepadLayout::Xbox).empty());
        REQUIRE(!gba::GamepadButtonLabelKey(button, gba::GamepadLayout::PlayStation).empty());
    }
    REQUIRE(gba::ParseGamepadButtonName("dpadup") == GamepadButton::DPadUp);
    CHECK(!gba::ParseGamepadButtonName("Turbo").has_value());
    REQUIRE(gba::GamepadButtonLabelKey(GamepadButton::South, gba::GamepadLayout::Xbox) ==
            "pad.xbox.south");
    REQUIRE(gba::GamepadButtonLabelKey(GamepadButton::South, gba::GamepadLayout::PlayStation) ==
            "pad.ps.south");
}

TEST_CASE("Controller bindings swap on conflict and map to KEYINPUT bits")
{
    gba::GamepadBindings bindings;
    REQUIRE(gba::GbaButtonsForGamepad(bindings, GamepadMask(GamepadButton::South), false) ==
            gba::ButtonMask(GbaButton::A));
    REQUIRE(gba::GbaButtonsForGamepad(bindings, GamepadMask(GamepadButton::Back), false) ==
            gba::ButtonMask(GbaButton::Select));
    REQUIRE(gba::GbaButtonsForGamepad(bindings, GamepadMask(GamepadButton::North), false) == 0U);

    // East already presses B, so binding it to A gives B the old South button.
    gba::BindGamepadButton(bindings, GbaButton::A, GamepadButton::East);
    REQUIRE(bindings.Button(GbaButton::A) == GamepadButton::East);
    REQUIRE(bindings.Button(GbaButton::B) == GamepadButton::South);

    // The Guide button opens the pause menu, so it never presses a GBA button.
    gba::BindGamepadButton(bindings, GbaButton::Start, GamepadButton::Guide);
    REQUIRE(bindings.Button(GbaButton::Start) == GamepadButton::Start);
    CHECK(!gba::IsBindableGamepadButton(GamepadButton::Guide));

    REQUIRE(gba::GbaButtonFromGamepadConfigKey("pad_select") == GbaButton::Select);
    CHECK(!gba::GbaButtonFromGamepadConfigKey("key_select").has_value());
}

TEST_CASE("The left stick presses the D-pad only when that option is on")
{
    const gba::GamepadBindings bindings;
    const std::uint32_t stickLeft = gba::LeftStickButtons(-0.9F, 0.1F);
    REQUIRE(stickLeft == GamepadMask(GamepadButton::LeftStickLeft));
    REQUIRE(gba::GbaButtonsForGamepad(bindings, stickLeft, true) ==
            gba::ButtonMask(GbaButton::Left));
    REQUIRE(gba::GbaButtonsForGamepad(bindings, stickLeft, false) == 0U);
    // Small movements are ignored; diagonals press both directions.
    REQUIRE(gba::LeftStickButtons(0.3F, -0.3F) == 0U);
    REQUIRE(gba::LeftStickButtons(0.7F, 0.7F) == (GamepadMask(GamepadButton::LeftStickRight) |
                                                  GamepadMask(GamepadButton::LeftStickDown)));
}

TEST_CASE("Hat switches turn into D-pad directions")
{
    REQUIRE(gba::HatButtons(0) == GamepadMask(GamepadButton::DPadUp));
    REQUIRE(gba::HatButtons(3) ==
            (GamepadMask(GamepadButton::DPadDown) | GamepadMask(GamepadButton::DPadRight)));
    REQUIRE(gba::HatButtons(6) == GamepadMask(GamepadButton::DPadLeft));
    REQUIRE(gba::HatButtons(8) == 0U);
    REQUIRE(gba::HatButtons(-1) == 0U);
}

TEST_CASE("XInput state reads Xbox buttons, sticks, and triggers")
{
    gba::XInputGamepad pad;
    pad.buttons = 0x1000U | 0x0010U | 0x0400U | 0x0001U; // A, Start, Guide, D-pad up.
    pad.leftTrigger = 255U;
    pad.thumbLY = 32767;
    pad.thumbRX = -32768;
    const gba::GamepadReading reading = gba::ReadXInputGamepad(pad);
    CHECK(reading.Pressed(GamepadButton::South));
    CHECK(reading.Pressed(GamepadButton::Start));
    CHECK(reading.Pressed(GamepadButton::Guide));
    CHECK(reading.Pressed(GamepadButton::DPadUp));
    CHECK(reading.Pressed(GamepadButton::LeftTrigger));
    CHECK(!reading.Pressed(GamepadButton::RightTrigger));
    CHECK(!reading.Pressed(GamepadButton::East));
    // XInput's up is negative y on screen.
    CHECK(reading.leftY == Approx(-1.0F));
    CHECK(reading.Pressed(GamepadButton::LeftStickUp));
    CHECK(reading.rightX == Approx(-1.0F));
}

TEST_CASE("Sony controllers are recognised by vendor and product")
{
    REQUIRE(gba::SonyControllerFor(0x054CU, 0x09CCU) == gba::SonyController::DualShock4);
    REQUIRE(gba::SonyControllerFor(0x054CU, 0x0CE6U) == gba::SonyController::DualSense);
    CHECK(!gba::SonyControllerFor(0x054CU, 0x0268U).has_value());
    CHECK(!gba::SonyControllerFor(0x045EU, 0x09CCU).has_value());
    REQUIRE(gba::GamepadFamilyForVendor(0x045EU) == gba::GamepadFamily::Xbox);
    REQUIRE(gba::GamepadFamilyForVendor(0x054CU) == gba::GamepadFamily::PlayStation);
    REQUIRE(gba::GamepadFamilyForVendor(0x057EU) == gba::GamepadFamily::Generic);
    REQUIRE(gba::GamepadFamilyForName("Sony Interactive Entertainment DualSense Wireless "
                                      "Controller") == gba::GamepadFamily::PlayStation);
    REQUIRE(gba::GamepadFamilyForName("Xbox Wireless Controller") == gba::GamepadFamily::Xbox);
    REQUIRE(gba::GamepadFamilyForName("8BitDo Pro 2") == gba::GamepadFamily::Generic);
}

TEST_CASE("Controller GUIDs give their USB vendor")
{
    // SDL-style GUIDs: bus, CRC, vendor, product, version, each 16 bits little-endian.
    REQUIRE(gba::VendorFromControllerGuid("030000005e040000ea02000000007801") == 0x045EU);
    REQUIRE(gba::VendorFromControllerGuid("050000004c050000e60c000000810000") == 0x054CU);
    REQUIRE(gba::VendorFromControllerGuid("0300") == 0U);
    REQUIRE(gba::VendorFromControllerGuid("03000000zz040000") == 0U);
}

TEST_CASE("DualShock 4 reports read over USB and Bluetooth")
{
    auto usb = IdleSonyReport<64>(0x01U, 1U, 4U);
    usb[5] = 0x20U | 0x02U; // Cross and the hat pointing right.
    usb[6] = 0x01U | 0x20U; // L1 and Options.
    usb[7] = 0x01U;         // PS.
    usb[8] = 255U;          // L2 fully down.
    usb[1] = 0x00U;         // Left stick fully left.
    const auto reading = gba::ReadSonyReport(gba::SonyController::DualShock4, usb);
    REQUIRE(reading.has_value());
    CHECK(reading->Pressed(GamepadButton::South));
    CHECK(reading->Pressed(GamepadButton::DPadRight));
    CHECK(reading->Pressed(GamepadButton::LeftShoulder));
    CHECK(reading->Pressed(GamepadButton::Start));
    CHECK(reading->Pressed(GamepadButton::Guide));
    CHECK(reading->Pressed(GamepadButton::LeftTrigger));
    CHECK(reading->Pressed(GamepadButton::LeftStickLeft));
    CHECK(!reading->Pressed(GamepadButton::East));
    CHECK(reading->leftX == Approx(-1.0F).margin(0.01F));

    // The full Bluetooth report puts the same fields two bytes later.
    auto bluetooth = IdleSonyReport<78>(0x11U, 3U, 4U);
    bluetooth[7] = 0x44U; // Circle and the hat pointing down.
    const auto wireless = gba::ReadSonyReport(gba::SonyController::DualShock4, bluetooth);
    REQUIRE(wireless.has_value());
    CHECK(wireless->Pressed(GamepadButton::East));
    CHECK(wireless->Pressed(GamepadButton::DPadDown));
    CHECK(!wireless->Pressed(GamepadButton::South));

    // Other reports, such as battery and audio, carry no buttons.
    const std::array<std::uint8_t, 4> other{0x05U, 0x00U, 0x00U, 0x00U};
    CHECK(!gba::ReadSonyReport(gba::SonyController::DualShock4, other).has_value());
    const std::array<std::uint8_t, 4> truncated{0x01U, 0x80U, 0x80U, 0x80U};
    CHECK(!gba::ReadSonyReport(gba::SonyController::DualShock4, truncated).has_value());
}

TEST_CASE("DualSense reports read over USB and Bluetooth")
{
    auto usb = IdleSonyReport<64>(0x01U, 1U, 7U);
    usb[8] = 0x80U | 0x06U; // Triangle and the hat pointing left.
    usb[9] = 0x02U | 0x10U; // R1 and Create.
    usb[10] = 0x02U;        // Touchpad click.
    usb[6] = 200U;          // R2 mostly down.
    const auto reading = gba::ReadSonyReport(gba::SonyController::DualSense, usb);
    REQUIRE(reading.has_value());
    CHECK(reading->Pressed(GamepadButton::North));
    CHECK(reading->Pressed(GamepadButton::DPadLeft));
    CHECK(reading->Pressed(GamepadButton::RightShoulder));
    CHECK(reading->Pressed(GamepadButton::Back));
    CHECK(reading->Pressed(GamepadButton::Touchpad));
    CHECK(reading->Pressed(GamepadButton::RightTrigger));
    CHECK(reading->rightTrigger == Approx(200.0F / 255.0F));

    auto bluetooth = IdleSonyReport<78>(0x31U, 2U, 7U);
    bluetooth[9] = 0x10U; // Square.
    const auto wireless = gba::ReadSonyReport(gba::SonyController::DualSense, bluetooth);
    REQUIRE(wireless.has_value());
    CHECK(wireless->Pressed(GamepadButton::West));
    CHECK(!wireless->Pressed(GamepadButton::North));

    // Until asked for the full report, Bluetooth sends a short one laid out like a DualShock 4.
    auto simple = IdleSonyReport<10>(0x01U, 1U, 4U);
    simple[5] = 0x20U; // Cross.
    const auto basic = gba::ReadSonyReport(gba::SonyController::DualSense, simple);
    REQUIRE(basic.has_value());
    CHECK(basic->Pressed(GamepadButton::South));
}

TEST_CASE("Generic gamepad buttons follow the common numbering")
{
    REQUIRE(gba::GenericGamepadButton(1U) == GamepadMask(GamepadButton::South));
    REQUIRE(gba::GenericGamepadButton(2U) == GamepadMask(GamepadButton::East));
    REQUIRE(gba::GenericGamepadButton(10U) == GamepadMask(GamepadButton::Start));
    REQUIRE(gba::GenericGamepadButton(0U) == 0U);
    REQUIRE(gba::GenericGamepadButton(40U) == 0U);
}

TEST_CASE("Controller styles pick the picture for the connected controller")
{
    using gba::GamepadFamily;
    using gba::GamepadLayout;
    using gba::GamepadStyle;
    REQUIRE(gba::ResolveGamepadLayout(GamepadStyle::Automatic, GamepadFamily::PlayStation) ==
            GamepadLayout::PlayStation);
    REQUIRE(gba::ResolveGamepadLayout(GamepadStyle::Automatic, GamepadFamily::Generic) ==
            GamepadLayout::Xbox);
    REQUIRE(gba::ResolveGamepadLayout(GamepadStyle::PlayStation, GamepadFamily::Xbox) ==
            GamepadLayout::PlayStation);
    REQUIRE(gba::ParseGamepadStyleName("PlayStation") == GamepadStyle::PlayStation);
    REQUIRE(gba::ParseGamepadStyleName("auto") == GamepadStyle::Automatic);
    CHECK(!gba::ParseGamepadStyleName("nintendo").has_value());
}

TEST_CASE("Controller settings parse, validate, and save")
{
    std::istringstream config(
        "controller = off\ncontroller_stick_dpad = off\n"
        "controller_style = playstation\npad_a = East\npad_l = LeftTrigger\n");
    const auto settings = gba::ParseConfig(config);
    CHECK(!settings.controllerEnabled);
    CHECK(!settings.stickMovesDpad);
    REQUIRE(settings.controllerStyle == gba::GamepadStyle::PlayStation);
    REQUIRE(settings.gamepadControls.Button(GbaButton::A) == GamepadButton::East);
    REQUIRE(settings.gamepadControls.Button(GbaButton::L) == GamepadButton::LeftTrigger);
    REQUIRE(settings.gamepadControls.Button(GbaButton::Start) == GamepadButton::Start);

    std::istringstream reserved("pad_start = Guide\n");
    REQUIRE_THROWS_AS(gba::ParseConfig(reserved), std::runtime_error);
    std::istringstream unknown("pad_start = Turbo\n");
    REQUIRE_THROWS_AS(gba::ParseConfig(unknown), std::runtime_error);
    std::istringstream badStyle("controller_style = nintendo\n");
    REQUIRE_THROWS_AS(gba::ParseConfig(badStyle), std::runtime_error);
    std::istringstream badToggle("controller = maybe\n");
    REQUIRE_THROWS_AS(gba::ParseConfig(badToggle), std::runtime_error);
}

TEST_CASE("Controller settings survive a save and reload")
{
    gba::AppConfig original;
    original.controllerEnabled = false;
    original.controllerStyle = gba::GamepadStyle::Xbox;
    gba::BindGamepadButton(original.gamepadControls, GbaButton::R, GamepadButton::RightTrigger);
    const auto path =
        (std::filesystem::temp_directory_path() / "gba-gamepad-config-test.conf").string();
    gba::SaveConfig(path, original);
    const auto reloaded = gba::LoadConfig(path);
    std::filesystem::remove(path);
    CHECK(!reloaded.controllerEnabled);
    REQUIRE(reloaded.stickMovesDpad);
    REQUIRE(reloaded.controllerStyle == gba::GamepadStyle::Xbox);
    REQUIRE(reloaded.gamepadControls == original.gamepadControls);
}

TEST_CASE("A held button acts only after its full duration, and only once per press")
{
    using namespace std::chrono_literals;
    const auto start = std::chrono::steady_clock::time_point{} + 10s;
    gba::ButtonHold hold;
    hold.duration = 1000ms;

    // Holding a button that was already down when tracking began does nothing.
    CHECK(!gba::UpdateButtonHold(hold, false, true, start));
    CHECK(hold.progress == Approx(0.0F));

    // A new press starts the hold, and the bar fills as it is held.
    CHECK(!gba::UpdateButtonHold(hold, true, true, start));
    CHECK(!gba::UpdateButtonHold(hold, false, true, start + 500ms));
    CHECK(hold.progress == Approx(0.5F));

    // Letting go early cancels it, and the next press starts over.
    CHECK(!gba::UpdateButtonHold(hold, false, false, start + 600ms));
    CHECK(hold.progress == Approx(0.0F));
    CHECK(!gba::UpdateButtonHold(hold, true, true, start + 700ms));
    CHECK(!gba::UpdateButtonHold(hold, false, true, start + 1600ms));
    REQUIRE(gba::UpdateButtonHold(hold, false, true, start + 1700ms));
    CHECK(hold.progress == Approx(0.0F));

    // Still holding after it acted does not act again.
    CHECK(!gba::UpdateButtonHold(hold, false, true, start + 3000ms));

    CHECK(!gba::UpdateButtonHold(hold, true, true, start + 4000ms));
    gba::ResetButtonHold(hold);
    CHECK(!hold.start.has_value());
    CHECK(!gba::UpdateButtonHold(hold, false, true, start + 6000ms));
}
