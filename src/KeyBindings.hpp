#pragma once

#include "KeyCode.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

namespace gba
{
// GBA buttons in KEYINPUT bit order: A is bit 0 and L is bit 9.
enum class GbaButton : std::uint8_t
{
    A,
    B,
    Select,
    Start,
    Right,
    Left,
    Up,
    Down,
    R,
    L,
    Count
};

inline constexpr std::size_t gbaButtonCount = static_cast<std::size_t>(GbaButton::Count);

// The keyboard key that presses each GBA button, indexed by GbaButton.
struct KeyBindings
{
    std::array<KeyCode, gbaButtonCount> keys{
        KeyCode::Z,    KeyCode::X,  KeyCode::Backspace, KeyCode::Enter, KeyCode::Right,
        KeyCode::Left, KeyCode::Up, KeyCode::Down,      KeyCode::S,     KeyCode::A};

    [[nodiscard]] KeyCode Key(GbaButton button) const
    {
        return keys[static_cast<std::size_t>(button)];
    }
    [[nodiscard]] bool operator==(const KeyBindings&) const = default;
};

// The KEYINPUT bit for button.
[[nodiscard]] constexpr std::uint32_t ButtonMask(GbaButton button)
{
    return 1U << static_cast<std::uint32_t>(button);
}
// The config key that stores button's binding, such as "key_start".
[[nodiscard]] std::string_view ButtonConfigKey(GbaButton button);
// Finds the button stored under a config key produced by ButtonConfigKey.
[[nodiscard]] std::optional<GbaButton> ButtonFromConfigKey(std::string_view key);
// The localization key naming button, such as "controls.start".
[[nodiscard]] std::string_view ButtonLabelKey(GbaButton button);
// Escape always leaves or pauses a game, so it cannot press a GBA button.
[[nodiscard]] bool IsBindableKey(KeyCode key);
// Binds key to button. A button that already used key takes button's previous key instead,
// so every button keeps a binding and no key presses two buttons.
void BindKey(KeyBindings& bindings, GbaButton button, KeyCode key);
// The KEYINPUT bits pressed by key.
[[nodiscard]] std::uint32_t ButtonsForKey(const KeyBindings& bindings, KeyCode key);
} // namespace gba
