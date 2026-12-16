#pragma once

#include "KeyBindings.hpp"
#include "MemoryArena.hpp"

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace gba
{
// Controller buttons named by position, so one binding works on every controller: South is A
// on Xbox and Cross on PlayStation. The stick directions are digital buttons derived from the
// left stick. Each button is one bit of a GamepadReading's buttons.
enum class GamepadButton : std::uint8_t
{
    South,
    East,
    West,
    North,
    LeftShoulder,
    RightShoulder,
    LeftTrigger,
    RightTrigger,
    Back,
    Start,
    LeftStick,
    RightStick,
    Guide,
    Touchpad,
    DPadUp,
    DPadDown,
    DPadLeft,
    DPadRight,
    LeftStickUp,
    LeftStickDown,
    LeftStickLeft,
    LeftStickRight,
    Count
};

inline constexpr std::size_t gamepadButtonCount = static_cast<std::size_t>(GamepadButton::Count);

// The bit for button in a GamepadReading's buttons.
[[nodiscard]] constexpr std::uint32_t GamepadMask(GamepadButton button)
{
    return 1U << static_cast<std::uint32_t>(button);
}

// Who made a controller, which decides its pictures and button names.
enum class GamepadFamily : std::uint8_t
{
    Xbox,
    PlayStation,
    Generic
};

// How controllers are drawn and labelled. Automatic follows the connected controller.
enum class GamepadStyle : std::uint8_t
{
    Automatic,
    Xbox,
    PlayStation
};

// The picture and names used for a controller: Xbox for Xbox and generic controllers unless
// the style asks otherwise.
enum class GamepadLayout : std::uint8_t
{
    Xbox,
    PlayStation
};

// One sample of a controller. Sticks run from -1 to 1 with positive y pointing down; triggers
// run from 0 to 1.
struct GamepadReading
{
    std::uint32_t buttons{0};
    float leftX{0.0F};
    float leftY{0.0F};
    float rightX{0.0F};
    float rightY{0.0F};
    float leftTrigger{0.0F};
    float rightTrigger{0.0F};

    [[nodiscard]] bool Pressed(GamepadButton button) const
    {
        return (buttons & GamepadMask(button)) != 0U;
    }
    [[nodiscard]] bool operator==(const GamepadReading&) const = default;
};

// The controller the app listens to: the one used most recently when several are connected.
struct GamepadState
{
    bool connected{false};
    GamepadFamily family{GamepadFamily::Generic};
    memory::String name;
    GamepadReading reading;
};

// The controller button that presses each GBA button, indexed by GbaButton.
struct GamepadBindings
{
    std::array<GamepadButton, gbaButtonCount> buttons{
        GamepadButton::South,       GamepadButton::East,      GamepadButton::Back,
        GamepadButton::Start,       GamepadButton::DPadRight, GamepadButton::DPadLeft,
        GamepadButton::DPadUp,      GamepadButton::DPadDown,  GamepadButton::RightShoulder,
        GamepadButton::LeftShoulder};

    [[nodiscard]] GamepadButton Button(GbaButton button) const
    {
        return buttons[static_cast<std::size_t>(button)];
    }
    [[nodiscard]] bool operator==(const GamepadBindings&) const = default;
};

// A button that acts only once it has been held for a while, such as leaving the controller
// page, where single presses are for trying buttons out.
struct ButtonHold
{
    std::chrono::milliseconds duration{1000};
    // When the current hold began; empty while the button is up.
    std::optional<std::chrono::steady_clock::time_point> start;
    // How much of duration the current hold has lasted, from 0 to 1.
    float progress{0.0F};
};
// Advances a hold. A hold starts only on a new press, so a button already down when tracking
// begins never counts. Returns true once, when the hold reaches its duration; the hold then
// resets until the button is pressed again.
[[nodiscard]] bool UpdateButtonHold(ButtonHold& hold, bool pressed, bool held,
                                    std::chrono::steady_clock::time_point now);
void ResetButtonHold(ButtonHold& hold);

// The stable name used in config files, such as "South" or "DPadUp".
[[nodiscard]] std::string_view GamepadButtonName(GamepadButton button);
// Parses a name produced by GamepadButtonName, ignoring case.
[[nodiscard]] std::optional<GamepadButton> ParseGamepadButtonName(std::string_view name);
// The localization key naming button on layout, such as "pad.xbox.south" for A.
[[nodiscard]] std::string_view GamepadButtonLabelKey(GamepadButton button, GamepadLayout layout);
// The config key that stores a GBA button's controller binding, such as "pad_start".
[[nodiscard]] std::string_view GamepadConfigKey(GbaButton button);
// Finds the GBA button stored under a config key produced by GamepadConfigKey.
[[nodiscard]] std::optional<GbaButton> GbaButtonFromGamepadConfigKey(std::string_view key);
// The Guide (Xbox or PS) button always opens the pause menu, so it cannot press a GBA button.
[[nodiscard]] bool IsBindableGamepadButton(GamepadButton button);
// Binds a controller button to a GBA button. A GBA button that already used it takes the
// previous controller button instead, so no controller button presses two GBA buttons.
void BindGamepadButton(GamepadBindings& bindings, GbaButton button, GamepadButton gamepadButton);
// With stickMovesDpad, the left stick's directions also count as D-pad presses.
[[nodiscard]] std::uint32_t WithStickAsDpad(std::uint32_t buttons, bool stickMovesDpad);
// The KEYINPUT bits pressed by a controller's buttons.
[[nodiscard]] std::uint32_t GbaButtonsForGamepad(const GamepadBindings& bindings,
                                                 std::uint32_t buttons, bool stickMovesDpad);

[[nodiscard]] GamepadLayout ResolveGamepadLayout(GamepadStyle style, GamepadFamily family);
[[nodiscard]] std::string_view GamepadStyleName(GamepadStyle style);
[[nodiscard]] std::optional<GamepadStyle> ParseGamepadStyleName(std::string_view name);
// The family of a USB vendor: Microsoft makes Xbox controllers and Sony PlayStation ones.
[[nodiscard]] GamepadFamily GamepadFamilyForVendor(std::uint16_t vendorId);
// Guesses the family from a product name, for controllers whose vendor is unknown.
[[nodiscard]] GamepadFamily GamepadFamilyForName(std::string_view name);
// The USB vendor in an SDL-style controller GUID, as GLFW reports it, or 0 if it has none.
[[nodiscard]] std::uint16_t VendorFromControllerGuid(std::string_view guid);

// The buttons for a hat switch direction: 0 is up, counting clockwise in eighths. Any other
// value means the hat is centred.
[[nodiscard]] std::uint32_t HatButtons(int direction);
// The stick direction buttons for a stick position, ignoring small movements.
[[nodiscard]] std::uint32_t LeftStickButtons(float x, float y);
// Adds the stick directions and trigger presses implied by a reading's analog values.
void AddAnalogButtons(GamepadReading& reading);

// XINPUT_GAMEPAD fields, as XInputGetState reports them for an Xbox controller.
struct XInputGamepad
{
    std::uint16_t buttons{0};
    std::uint8_t leftTrigger{0};
    std::uint8_t rightTrigger{0};
    std::int16_t thumbLX{0};
    std::int16_t thumbLY{0};
    std::int16_t thumbRX{0};
    std::int16_t thumbRY{0};
};
[[nodiscard]] GamepadReading ReadXInputGamepad(const XInputGamepad& gamepad);

enum class SonyController : std::uint8_t
{
    DualShock4,
    DualSense
};
// The Sony controller with a USB vendor and product ID, if it is one this app reads.
[[nodiscard]] std::optional<SonyController> SonyControllerFor(std::uint16_t vendorId,
                                                              std::uint16_t productId);
// Reads a DualShock 4 or DualSense input report, received over USB or Bluetooth and starting
// with its report ID. Returns nothing for reports that carry no button state.
[[nodiscard]] std::optional<GamepadReading> ReadSonyReport(SonyController controller,
                                                           std::span<const std::uint8_t> report);
// The button for a generic HID gamepad's button number (1 is the first). Generic controllers
// have no standard order; this follows the common one used by Switch Pro and many PC pads.
[[nodiscard]] std::uint32_t GenericGamepadButton(unsigned buttonNumber);
} // namespace gba
