#pragma once

#include "UI/UI.hpp"

#include <cstddef>
#include <optional>
#include <span>
#include <string_view>

namespace gba::components
{
// Where a choice dialog's card and buttons sit. Button index i is firstItem moved down by
// i * itemStep.
struct ChoiceDialogLayout
{
    Rect card;
    Rect firstItem;
    float itemStep{0.0F};

    [[nodiscard]] Rect Item(std::size_t index) const
    {
        return {firstItem.x, firstItem.y + static_cast<float>(index) * itemStep, firstItem.width,
                firstItem.height};
    }
};

// The layout ChoiceDialog draws with the same arguments: sized for the heading, hint, and
// longest label, centered in area, and lowered slightly until reveal reaches 1.
[[nodiscard]] ChoiceDialogLayout LayoutChoiceDialog(const UI& ui, const Rect& area,
                                                    std::string_view heading, std::string_view hint,
                                                    std::span<const std::string_view> labels,
                                                    float reveal);

// Draws a modal card centered in area over a dimmed backdrop: a heading, a one-line hint, and
// one full-width button per label, top to bottom. selection is the highlighted item, and
// pointing at an item selects it, so the mouse and keyboard agree. reveal (0..1) fades the
// dialog in and lifts it into place. Returns the index of the item clicked this frame. To keep
// the page underneath from reacting, draw that page between UI::CapturePointer and
// UI::ReleasePointer.
[[nodiscard]] std::optional<std::size_t>
ChoiceDialog(UI& ui, const Rect& area, std::string_view heading, std::string_view hint,
             std::span<const std::string_view> labels, std::size_t& selection, float reveal);
} // namespace gba::components
