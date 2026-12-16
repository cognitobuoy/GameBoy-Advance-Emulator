#include "Gamepad.hpp"

#include <algorithm>
#include <utility>

namespace gba
{
namespace
{
constexpr std::array<std::string_view, gamepadButtonCount> buttonNames{
    "South",         "East",          "West",         "North",       "LeftShoulder",
    "RightShoulder", "LeftTrigger",   "RightTrigger", "Back",        "Start",
    "LeftStick",     "RightStick",    "Guide",        "Touchpad",    "DPadUp",
    "DPadDown",      "DPadLeft",      "DPadRight",    "LeftStickUp", "LeftStickDown",
    "LeftStickLeft", "LeftStickRight"};

constexpr std::array<std::string_view, gamepadButtonCount> xboxLabelKeys{
    "pad.xbox.south", "pad.xbox.east",  "pad.xbox.west",  "pad.xbox.north", "pad.xbox.lb",
    "pad.xbox.rb",    "pad.xbox.lt",    "pad.xbox.rt",    "pad.xbox.back",  "pad.xbox.start",
    "pad.xbox.ls",    "pad.xbox.rs",    "pad.xbox.guide", "pad.touchpad",   "pad.dpad_up",
    "pad.dpad_down",  "pad.dpad_left",  "pad.dpad_right", "pad.stick_up",   "pad.stick_down",
    "pad.stick_left", "pad.stick_right"};

constexpr std::array<std::string_view, gamepadButtonCount> playStationLabelKeys{
    "pad.ps.south",   "pad.ps.east",    "pad.ps.west",    "pad.ps.north", "pad.ps.l1",
    "pad.ps.r1",      "pad.ps.l2",      "pad.ps.r2",      "pad.ps.back",  "pad.ps.start",
    "pad.ps.l3",      "pad.ps.r3",      "pad.ps.guide",   "pad.touchpad", "pad.dpad_up",
    "pad.dpad_down",  "pad.dpad_left",  "pad.dpad_right", "pad.stick_up", "pad.stick_down",
    "pad.stick_left", "pad.stick_right"};

constexpr std::array<std::string_view, gbaButtonCount> configKeys{
    "pad_a",    "pad_b",  "pad_select", "pad_start", "pad_right",
    "pad_left", "pad_up", "pad_down",   "pad_r",     "pad_l"};

// How far a stick or trigger must move before it counts as a press.
constexpr float pressThreshold = 0.5F;

[[nodiscard]] constexpr char Lower(char character)
{
    return character >= 'A' && character <= 'Z' ? static_cast<char>(character - 'A' + 'a')
                                                : character;
}

[[nodiscard]] bool EqualsIgnoringCase(std::string_view left, std::string_view right)
{
    return left.size() == right.size() &&
           std::equal(left.begin(), left.end(), right.begin(),
                      [](char a, char b) { return Lower(a) == Lower(b); });
}

[[nodiscard]] bool ContainsIgnoringCase(std::string_view text, std::string_view part)
{
    if (part.size() > text.size())
    {
        return false;
    }
    for (std::size_t start = 0; start + part.size() <= text.size(); ++start)
    {
        if (EqualsIgnoringCase(text.substr(start, part.size()), part))
        {
            return true;
        }
    }
    return false;
}

// A stick byte centred on 128, as Sony controllers report it, scaled to -1..1.
[[nodiscard]] float StickByte(std::uint8_t value)
{
    return std::clamp((static_cast<float>(value) - 128.0F) / 127.0F, -1.0F, 1.0F);
}

[[nodiscard]] float StickWord(std::int16_t value)
{
    return std::clamp(static_cast<float>(value) / 32767.0F, -1.0F, 1.0F);
}

[[nodiscard]] int HexDigit(char character)
{
    if (character >= '0' && character <= '9')
    {
        return character - '0';
    }
    const char lower = Lower(character);
    if (lower >= 'a' && lower <= 'f')
    {
        return lower - 'a' + 10;
    }
    return -1;
}

// Sony's face and system button bytes, shared by the DualShock 4 and the DualSense.
[[nodiscard]] std::uint32_t SonyButtons(std::uint8_t face, std::uint8_t shoulders,
                                        std::uint8_t system)
{
    std::uint32_t buttons = HatButtons(face & 0x0FU);
    const auto add = [&buttons](bool pressed, GamepadButton button)
    {
        if (pressed)
        {
            buttons |= GamepadMask(button);
        }
    };
    add((face & 0x10U) != 0U, GamepadButton::West);
    add((face & 0x20U) != 0U, GamepadButton::South);
    add((face & 0x40U) != 0U, GamepadButton::East);
    add((face & 0x80U) != 0U, GamepadButton::North);
    add((shoulders & 0x01U) != 0U, GamepadButton::LeftShoulder);
    add((shoulders & 0x02U) != 0U, GamepadButton::RightShoulder);
    add((shoulders & 0x04U) != 0U, GamepadButton::LeftTrigger);
    add((shoulders & 0x08U) != 0U, GamepadButton::RightTrigger);
    add((shoulders & 0x10U) != 0U, GamepadButton::Back);
    add((shoulders & 0x20U) != 0U, GamepadButton::Start);
    add((shoulders & 0x40U) != 0U, GamepadButton::LeftStick);
    add((shoulders & 0x80U) != 0U, GamepadButton::RightStick);
    add((system & 0x01U) != 0U, GamepadButton::Guide);
    add((system & 0x02U) != 0U, GamepadButton::Touchpad);
    return buttons;
}
} // namespace

bool UpdateButtonHold(ButtonHold& hold, bool pressed, bool held,
                      std::chrono::steady_clock::time_point now)
{
    if (pressed)
    {
        hold.start = now;
    }
    else if (!held)
    {
        hold.start.reset();
    }
    if (!hold.start.has_value())
    {
        hold.progress = 0.0F;
        return false;
    }
    const float elapsed = hold.duration.count() <= 0
                              ? 1.0F
                              : std::chrono::duration<float>(now - *hold.start).count() /
                                    std::chrono::duration<float>(hold.duration).count();
    if (elapsed < 1.0F)
    {
        hold.progress = std::max(0.0F, elapsed);
        return false;
    }
    ResetButtonHold(hold);
    return true;
}

void ResetButtonHold(ButtonHold& hold)
{
    hold.start.reset();
    hold.progress = 0.0F;
}

std::string_view GamepadButtonName(GamepadButton button)
{
    const auto index = static_cast<std::size_t>(button);
    return index < buttonNames.size() ? buttonNames[index] : std::string_view();
}

std::optional<GamepadButton> ParseGamepadButtonName(std::string_view name)
{
    for (std::size_t index = 0; index < buttonNames.size(); ++index)
    {
        if (EqualsIgnoringCase(buttonNames[index], name))
        {
            return static_cast<GamepadButton>(index);
        }
    }
    return std::nullopt;
}

std::string_view GamepadButtonLabelKey(GamepadButton button, GamepadLayout layout)
{
    const auto index = static_cast<std::size_t>(button);
    if (index >= gamepadButtonCount)
    {
        return {};
    }
    return layout == GamepadLayout::PlayStation ? playStationLabelKeys[index]
                                                : xboxLabelKeys[index];
}

std::string_view GamepadConfigKey(GbaButton button)
{
    const auto index = static_cast<std::size_t>(button);
    return index < configKeys.size() ? configKeys[index] : std::string_view();
}

std::optional<GbaButton> GbaButtonFromGamepadConfigKey(std::string_view key)
{
    for (std::size_t index = 0; index < configKeys.size(); ++index)
    {
        if (configKeys[index] == key)
        {
            return static_cast<GbaButton>(index);
        }
    }
    return std::nullopt;
}

bool IsBindableGamepadButton(GamepadButton button)
{
    return button != GamepadButton::Guide && button != GamepadButton::Count;
}

void BindGamepadButton(GamepadBindings& bindings, GbaButton button, GamepadButton gamepadButton)
{
    const auto target = static_cast<std::size_t>(button);
    if (target >= gbaButtonCount || !IsBindableGamepadButton(gamepadButton))
    {
        return;
    }
    const GamepadButton previous = bindings.buttons[target];
    for (auto& bound : bindings.buttons)
    {
        if (bound == gamepadButton)
        {
            bound = previous;
        }
    }
    bindings.buttons[target] = gamepadButton;
}

std::uint32_t WithStickAsDpad(std::uint32_t buttons, bool stickMovesDpad)
{
    if (!stickMovesDpad)
    {
        return buttons;
    }
    constexpr std::array<std::pair<GamepadButton, GamepadButton>, 4> aliases{
        {{GamepadButton::LeftStickUp, GamepadButton::DPadUp},
         {GamepadButton::LeftStickDown, GamepadButton::DPadDown},
         {GamepadButton::LeftStickLeft, GamepadButton::DPadLeft},
         {GamepadButton::LeftStickRight, GamepadButton::DPadRight}}};
    for (const auto& [stick, dpad] : aliases)
    {
        if ((buttons & GamepadMask(stick)) != 0U)
        {
            buttons |= GamepadMask(dpad);
        }
    }
    return buttons;
}

std::uint32_t GbaButtonsForGamepad(const GamepadBindings& bindings, std::uint32_t buttons,
                                   bool stickMovesDpad)
{
    const std::uint32_t pressed = WithStickAsDpad(buttons, stickMovesDpad);
    std::uint32_t mask = 0U;
    for (std::size_t index = 0; index < gbaButtonCount; ++index)
    {
        const GamepadButton bound = bindings.buttons[index];
        if (IsBindableGamepadButton(bound) && (pressed & GamepadMask(bound)) != 0U)
        {
            mask |= ButtonMask(static_cast<GbaButton>(index));
        }
    }
    return mask;
}

GamepadLayout ResolveGamepadLayout(GamepadStyle style, GamepadFamily family)
{
    switch (style)
    {
    case GamepadStyle::Xbox:
        return GamepadLayout::Xbox;
    case GamepadStyle::PlayStation:
        return GamepadLayout::PlayStation;
    case GamepadStyle::Automatic:
        break;
    }
    return family == GamepadFamily::PlayStation ? GamepadLayout::PlayStation : GamepadLayout::Xbox;
}

std::string_view GamepadStyleName(GamepadStyle style)
{
    switch (style)
    {
    case GamepadStyle::Xbox:
        return "xbox";
    case GamepadStyle::PlayStation:
        return "playstation";
    case GamepadStyle::Automatic:
        break;
    }
    return "auto";
}

std::optional<GamepadStyle> ParseGamepadStyleName(std::string_view name)
{
    for (const GamepadStyle style :
         {GamepadStyle::Automatic, GamepadStyle::Xbox, GamepadStyle::PlayStation})
    {
        if (EqualsIgnoringCase(GamepadStyleName(style), name))
        {
            return style;
        }
    }
    return std::nullopt;
}

GamepadFamily GamepadFamilyForVendor(std::uint16_t vendorId)
{
    constexpr std::uint16_t microsoft = 0x045EU;
    constexpr std::uint16_t sony = 0x054CU;
    if (vendorId == microsoft)
    {
        return GamepadFamily::Xbox;
    }
    if (vendorId == sony)
    {
        return GamepadFamily::PlayStation;
    }
    return GamepadFamily::Generic;
}

GamepadFamily GamepadFamilyForName(std::string_view name)
{
    for (const std::string_view part : {"xbox", "x-box", "xinput"})
    {
        if (ContainsIgnoringCase(name, part))
        {
            return GamepadFamily::Xbox;
        }
    }
    for (const std::string_view part :
         {"playstation", "dualshock", "dualsense", "ps3", "ps4", "ps5", "sony"})
    {
        if (ContainsIgnoringCase(name, part))
        {
            return GamepadFamily::PlayStation;
        }
    }
    return GamepadFamily::Generic;
}

std::uint16_t VendorFromControllerGuid(std::string_view guid)
{
    // Bytes 0-1 hold the bus and bytes 4-5 the vendor, both little-endian, written as hex.
    if (guid.size() < 12U)
    {
        return 0U;
    }
    std::uint16_t vendor = 0U;
    // Byte 4 is the low half of the vendor and byte 5 the high half.
    constexpr std::array<std::size_t, 4> digitOrder{10U, 11U, 8U, 9U};
    for (const std::size_t position : digitOrder)
    {
        const int digit = HexDigit(guid[position]);
        if (digit < 0)
        {
            return 0U;
        }
        vendor = static_cast<std::uint16_t>((static_cast<unsigned>(vendor) << 4U) |
                                            static_cast<unsigned>(digit));
    }
    return vendor;
}

std::uint32_t HatButtons(int direction)
{
    constexpr std::uint32_t up = GamepadMask(GamepadButton::DPadUp);
    constexpr std::uint32_t right = GamepadMask(GamepadButton::DPadRight);
    constexpr std::uint32_t down = GamepadMask(GamepadButton::DPadDown);
    constexpr std::uint32_t left = GamepadMask(GamepadButton::DPadLeft);
    constexpr std::array<std::uint32_t, 8> directions{up,   up | right,  right, down | right,
                                                      down, down | left, left,  up | left};
    return direction >= 0 && direction < static_cast<int>(directions.size())
               ? directions[static_cast<std::size_t>(direction)]
               : 0U;
}

std::uint32_t LeftStickButtons(float x, float y)
{
    std::uint32_t buttons = 0U;
    if (x <= -pressThreshold)
    {
        buttons |= GamepadMask(GamepadButton::LeftStickLeft);
    }
    else if (x >= pressThreshold)
    {
        buttons |= GamepadMask(GamepadButton::LeftStickRight);
    }
    if (y <= -pressThreshold)
    {
        buttons |= GamepadMask(GamepadButton::LeftStickUp);
    }
    else if (y >= pressThreshold)
    {
        buttons |= GamepadMask(GamepadButton::LeftStickDown);
    }
    return buttons;
}

void AddAnalogButtons(GamepadReading& reading)
{
    reading.buttons |= LeftStickButtons(reading.leftX, reading.leftY);
    if (reading.leftTrigger >= pressThreshold)
    {
        reading.buttons |= GamepadMask(GamepadButton::LeftTrigger);
    }
    if (reading.rightTrigger >= pressThreshold)
    {
        reading.buttons |= GamepadMask(GamepadButton::RightTrigger);
    }
}

GamepadReading ReadXInputGamepad(const XInputGamepad& gamepad)
{
    constexpr std::array<std::pair<std::uint16_t, GamepadButton>, 15> bits{
        {{0x0001U, GamepadButton::DPadUp},
         {0x0002U, GamepadButton::DPadDown},
         {0x0004U, GamepadButton::DPadLeft},
         {0x0008U, GamepadButton::DPadRight},
         {0x0010U, GamepadButton::Start},
         {0x0020U, GamepadButton::Back},
         {0x0040U, GamepadButton::LeftStick},
         {0x0080U, GamepadButton::RightStick},
         {0x0100U, GamepadButton::LeftShoulder},
         {0x0200U, GamepadButton::RightShoulder},
         {0x0400U, GamepadButton::Guide},
         {0x1000U, GamepadButton::South},
         {0x2000U, GamepadButton::East},
         {0x4000U, GamepadButton::West},
         {0x8000U, GamepadButton::North}}};
    GamepadReading reading;
    for (const auto& [bit, button] : bits)
    {
        if ((gamepad.buttons & bit) != 0U)
        {
            reading.buttons |= GamepadMask(button);
        }
    }
    // XInput's y axes point up; readings point down like the screen.
    reading.leftX = StickWord(gamepad.thumbLX);
    reading.leftY = -StickWord(gamepad.thumbLY);
    reading.rightX = StickWord(gamepad.thumbRX);
    reading.rightY = -StickWord(gamepad.thumbRY);
    reading.leftTrigger = static_cast<float>(gamepad.leftTrigger) / 255.0F;
    reading.rightTrigger = static_cast<float>(gamepad.rightTrigger) / 255.0F;
    AddAnalogButtons(reading);
    return reading;
}

std::optional<SonyController> SonyControllerFor(std::uint16_t vendorId, std::uint16_t productId)
{
    if (GamepadFamilyForVendor(vendorId) != GamepadFamily::PlayStation)
    {
        return std::nullopt;
    }
    switch (productId)
    {
    case 0x05C4U: // DualShock 4, first model.
    case 0x09CCU: // DualShock 4, second model.
    case 0x0BA0U: // DualShock 4 USB wireless adapter.
        return SonyController::DualShock4;
    case 0x0CE6U: // DualSense.
    case 0x0DF2U: // DualSense Edge.
        return SonyController::DualSense;
    default:
        return std::nullopt;
    }
}

std::optional<GamepadReading> ReadSonyReport(SonyController controller,
                                             std::span<const std::uint8_t> report)
{
    if (report.empty())
    {
        return std::nullopt;
    }
    // Both controllers send a short report 0x01 over Bluetooth until asked for the full one,
    // laid out like the DualShock 4's USB report. The full reports put the same fields after a
    // couple of extra header bytes.
    constexpr std::size_t dualSenseUsbReportSize = 64U;
    const std::uint8_t reportId = report[0];
    bool dualSenseLayout = false;
    std::size_t start = 0U;
    if (controller == SonyController::DualShock4 && reportId == 0x01U)
    {
        start = 1U;
    }
    else if (controller == SonyController::DualShock4 && reportId == 0x11U)
    {
        start = 3U;
    }
    else if (controller == SonyController::DualSense && reportId == 0x01U)
    {
        start = 1U;
        dualSenseLayout = report.size() >= dualSenseUsbReportSize;
    }
    else if (controller == SonyController::DualSense && reportId == 0x31U)
    {
        start = 2U;
        dualSenseLayout = true;
    }
    else
    {
        return std::nullopt;
    }
    // Sticks, then the triggers and the button bytes in either order.
    if (report.size() < start + (dualSenseLayout ? 10U : 9U))
    {
        return std::nullopt;
    }
    const auto at = [&report, start](std::size_t offset) { return report[start + offset]; };
    GamepadReading reading;
    reading.leftX = StickByte(at(0));
    reading.leftY = StickByte(at(1));
    reading.rightX = StickByte(at(2));
    reading.rightY = StickByte(at(3));
    if (dualSenseLayout)
    {
        reading.leftTrigger = static_cast<float>(at(4)) / 255.0F;
        reading.rightTrigger = static_cast<float>(at(5)) / 255.0F;
        reading.buttons = SonyButtons(at(7), at(8), at(9));
    }
    else
    {
        reading.buttons = SonyButtons(at(4), at(5), at(6));
        reading.leftTrigger = static_cast<float>(at(7)) / 255.0F;
        reading.rightTrigger = static_cast<float>(at(8)) / 255.0F;
    }
    AddAnalogButtons(reading);
    return reading;
}

std::uint32_t GenericGamepadButton(unsigned buttonNumber)
{
    constexpr std::array<GamepadButton, 14> order{
        GamepadButton::South,       GamepadButton::East,         GamepadButton::West,
        GamepadButton::North,       GamepadButton::LeftShoulder, GamepadButton::RightShoulder,
        GamepadButton::LeftTrigger, GamepadButton::RightTrigger, GamepadButton::Back,
        GamepadButton::Start,       GamepadButton::LeftStick,    GamepadButton::RightStick,
        GamepadButton::Guide,       GamepadButton::Touchpad};
    return buttonNumber >= 1U && buttonNumber <= order.size()
               ? GamepadMask(order[buttonNumber - 1U])
               : 0U;
}
} // namespace gba
