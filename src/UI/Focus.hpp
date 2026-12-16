#pragma once

#include "UI/UI.hpp"

#include <cstddef>
#include <optional>

namespace gba
{
// Moves a highlight through a page's controls with the keyboard or a controller. Input sets the
// requests; the page calls BeginFocusFrame, registers each control in drawing order with
// FocusControl, and calls EndFocusFrame.
struct FocusNavigation
{
    // Requested moves: -1 or 1 to the previous or next control, and -1 or 1 to change the
    // focused control's value. Applied when the page is next drawn.
    int move{0};
    int adjust{0};
    bool activate{false};
    // The highlight appears on the first key or controller press and hides when the pointer
    // moves, so mouse users never see it.
    bool visible{false};
    std::size_t focused{0};
    // Where the focused control was drawn this frame, and whether a move should bring it into
    // view.
    std::optional<Rect> focusedRect;
    bool reveal{false};
    // Counted while drawing; the previous frame's count bounds the next move.
    std::size_t count{0};
    std::size_t next{0};
    // This frame's share of the requests, handed to the focused control.
    int frameAdjust{0};
    bool frameActivate{false};
};

// What a registered control should do this frame.
struct FocusItem
{
    bool focused{false};
    bool activated{false};
    // -1 or 1 to step the control's value, as a controller's left and right do.
    int adjust{0};
};

// Applies the requested move. The first request only shows the highlight where it already is.
void BeginFocusFrame(FocusNavigation& focus);
// Registers the next control, drawn at rect, and rings it when it has the visible focus.
[[nodiscard]] FocusItem FocusControl(UI& ui, FocusNavigation& focus, const Rect& rect);
void EndFocusFrame(FocusNavigation& focus);
// After a move, scrolls so the focused control sits inside viewport, a scroll area's visible
// rect. Takes effect when the scroll area is next drawn.
void RevealFocus(FocusNavigation& focus, const Rect& viewport, float& scrollOffset, float margin);
// Hides the highlight and returns it to the first control, as when a page opens.
void ResetFocus(FocusNavigation& focus);
// Steps a choice group's selection for a focused control: left and right move it, and
// activating moves to the next choice, wrapping. Returns true when the selection changed.
[[nodiscard]] bool StepChoice(const FocusItem& item, std::size_t count, std::size_t& selected);
} // namespace gba
