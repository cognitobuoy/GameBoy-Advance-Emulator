#include "KeyCode.hpp"

#include <array>
#include <cstddef>

namespace gba
{
namespace
{
constexpr std::array<std::string_view, static_cast<std::size_t>(KeyCode::Count)> keyNames{
    "",          "Escape",      "Enter",
    "Tab",       "Backspace",   "Space",
    "Insert",    "Delete",      "Home",
    "End",       "PageUp",      "PageDown",
    "Up",        "Down",        "Left",
    "Right",     "Shift",       "Ctrl",
    "Alt",       "A",           "B",
    "C",         "D",           "E",
    "F",         "G",           "H",
    "I",         "J",           "K",
    "L",         "M",           "N",
    "O",         "P",           "Q",
    "R",         "S",           "T",
    "U",         "V",           "W",
    "X",         "Y",           "Z",
    "0",         "1",           "2",
    "3",         "4",           "5",
    "6",         "7",           "8",
    "9",         "F1",          "F2",
    "F3",        "F4",          "F5",
    "F6",        "F7",          "F8",
    "F9",        "F10",         "F11",
    "F12",       "Numpad0",     "Numpad1",
    "Numpad2",   "Numpad3",     "Numpad4",
    "Numpad5",   "Numpad6",     "Numpad7",
    "Numpad8",   "Numpad9",     "Minus",
    "Equals",    "LeftBracket", "RightBracket",
    "Backslash", "Semicolon",   "Apostrophe",
    "Comma",     "Period",      "Slash",
    "Grave"};

[[nodiscard]] constexpr char Lower(char character)
{
    return character >= 'A' && character <= 'Z' ? static_cast<char>(character - 'A' + 'a')
                                                : character;
}

[[nodiscard]] bool EqualsIgnoringCase(std::string_view left, std::string_view right)
{
    if (left.size() != right.size())
    {
        return false;
    }
    for (std::size_t index = 0; index < left.size(); ++index)
    {
        if (Lower(left[index]) != Lower(right[index]))
        {
            return false;
        }
    }
    return true;
}
} // namespace

std::string_view KeyName(KeyCode key)
{
    const auto index = static_cast<std::size_t>(key);
    return index < keyNames.size() ? keyNames[index] : std::string_view();
}

std::optional<KeyCode> ParseKeyName(std::string_view name)
{
    if (name.empty())
    {
        return std::nullopt;
    }
    for (std::size_t index = 1; index < keyNames.size(); ++index)
    {
        if (EqualsIgnoringCase(keyNames[index], name))
        {
            return static_cast<KeyCode>(index);
        }
    }
    return std::nullopt;
}
} // namespace gba
