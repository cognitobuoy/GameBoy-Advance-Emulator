#include "KeyBindings.hpp"

namespace gba
{
namespace
{
constexpr std::array<std::string_view, gbaButtonCount> configKeys{
    "key_a",    "key_b",  "key_select", "key_start", "key_right",
    "key_left", "key_up", "key_down",   "key_r",     "key_l"};
constexpr std::array<std::string_view, gbaButtonCount> labelKeys{
    "controls.a",    "controls.b",  "controls.select", "controls.start", "controls.right",
    "controls.left", "controls.up", "controls.down",   "controls.r",     "controls.l"};
} // namespace

std::string_view ButtonConfigKey(GbaButton button)
{
    const auto index = static_cast<std::size_t>(button);
    return index < configKeys.size() ? configKeys[index] : std::string_view();
}

std::optional<GbaButton> ButtonFromConfigKey(std::string_view key)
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

std::string_view ButtonLabelKey(GbaButton button)
{
    const auto index = static_cast<std::size_t>(button);
    return index < labelKeys.size() ? labelKeys[index] : std::string_view();
}

bool IsBindableKey(KeyCode key)
{
    return key != KeyCode::Other && key != KeyCode::Escape && key != KeyCode::Count;
}

void BindKey(KeyBindings& bindings, GbaButton button, KeyCode key)
{
    const auto target = static_cast<std::size_t>(button);
    if (target >= gbaButtonCount || !IsBindableKey(key))
    {
        return;
    }
    const KeyCode previous = bindings.keys[target];
    for (auto& bound : bindings.keys)
    {
        if (bound == key)
        {
            bound = previous;
        }
    }
    bindings.keys[target] = key;
}

std::uint32_t ButtonsForKey(const KeyBindings& bindings, KeyCode key)
{
    std::uint32_t mask = 0U;
    for (std::size_t index = 0; index < gbaButtonCount; ++index)
    {
        if (bindings.keys[index] == key && IsBindableKey(key))
        {
            mask |= ButtonMask(static_cast<GbaButton>(index));
        }
    }
    return mask;
}
} // namespace gba
