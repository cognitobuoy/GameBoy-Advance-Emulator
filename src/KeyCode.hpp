#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

namespace gba
{
// Keyboard keys the app understands. Letters, digits, function keys, and numpad digits are
// contiguous so platform key codes can be translated arithmetically.
enum class KeyCode : std::uint8_t
{
    Other,
    Escape,
    Enter,
    Tab,
    Backspace,
    Space,
    Insert,
    Delete,
    Home,
    End,
    PageUp,
    PageDown,
    Up,
    Down,
    Left,
    Right,
    Shift,
    Control,
    Alt,
    A,
    B,
    C,
    D,
    E,
    F,
    G,
    H,
    I,
    J,
    K,
    L,
    M,
    N,
    O,
    P,
    Q,
    R,
    S,
    T,
    U,
    V,
    W,
    X,
    Y,
    Z,
    Num0,
    Num1,
    Num2,
    Num3,
    Num4,
    Num5,
    Num6,
    Num7,
    Num8,
    Num9,
    F1,
    F2,
    F3,
    F4,
    F5,
    F6,
    F7,
    F8,
    F9,
    F10,
    F11,
    F12,
    Numpad0,
    Numpad1,
    Numpad2,
    Numpad3,
    Numpad4,
    Numpad5,
    Numpad6,
    Numpad7,
    Numpad8,
    Numpad9,
    Minus,
    Equals,
    LeftBracket,
    RightBracket,
    Backslash,
    Semicolon,
    Apostrophe,
    Comma,
    Period,
    Slash,
    Grave,
    Count
};

// Offsets a key within a contiguous run, such as KeyCode::A plus 2 for C.
[[nodiscard]] constexpr KeyCode KeyOffset(KeyCode first, int offset)
{
    return static_cast<KeyCode>(static_cast<int>(first) + offset);
}

// The stable name used in config files and shown on key caps, such as "Z", "Enter", or "F5".
// KeyCode::Other has an empty name.
[[nodiscard]] std::string_view KeyName(KeyCode key);
// Parses a name produced by KeyName, ignoring case.
[[nodiscard]] std::optional<KeyCode> ParseKeyName(std::string_view name);
} // namespace gba
