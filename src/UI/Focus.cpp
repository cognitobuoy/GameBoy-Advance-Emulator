#include "UI/Focus.hpp"

#include <algorithm>

namespace gba
{
void BeginFocusFrame(FocusNavigation& focus)
{
    const bool requested = focus.move != 0 || focus.adjust != 0 || focus.activate;
    focus.frameAdjust = 0;
    focus.frameActivate = false;
    if (requested && !focus.visible)
    {
        // The first press shows where the highlight is rather than acting on a control the
        // player cannot see.
        focus.visible = true;
        focus.reveal = true;
    }
    else if (requested)
    {
        if (focus.move != 0 && focus.count > 0U)
        {
            const auto last = static_cast<long long>(focus.count) - 1;
            const long long target =
                std::clamp(static_cast<long long>(focus.focused) + focus.move, 0LL, last);
            focus.focused = static_cast<std::size_t>(target);
            focus.reveal = true;
        }
        focus.frameAdjust = focus.adjust;
        focus.frameActivate = focus.activate;
    }
    if (focus.count > 0U)
    {
        focus.focused = std::min(focus.focused, focus.count - 1U);
    }
    focus.move = 0;
    focus.adjust = 0;
    focus.activate = false;
    focus.next = 0;
    focus.focusedRect.reset();
}

FocusItem FocusControl(UI& ui, FocusNavigation& focus, const Rect& rect)
{
    const std::size_t index = focus.next++;
    FocusItem item;
    if (!focus.visible || index != focus.focused)
    {
        return item;
    }
    item.focused = true;
    item.activated = focus.frameActivate;
    item.adjust = focus.frameAdjust;
    focus.focusedRect = rect;
    const UITheme& theme = ui.Theme();
    const float scale = theme.componentScale;
    const float inset = 3.0F * scale;
    const float pulse = 0.7F + 0.3F * animation::Pulse(ui.Time(), 1.4F);
    ui.Renderer().DrawRoundedOutline(rect.x - inset, rect.y - inset, rect.width + 2.0F * inset,
                                     rect.height + 2.0F * inset, theme.buttonRadius * scale + inset,
                                     std::max(1.5F, 2.0F * scale),
                                     animation::WithOpacity(theme.accent, pulse));
    return item;
}

void EndFocusFrame(FocusNavigation& focus)
{
    focus.count = focus.next;
    focus.frameAdjust = 0;
    focus.frameActivate = false;
}

void RevealFocus(FocusNavigation& focus, const Rect& viewport, float& scrollOffset, float margin)
{
    if (!focus.reveal || !focus.focusedRect.has_value())
    {
        return;
    }
    focus.reveal = false;
    const Rect& rect = *focus.focusedRect;
    if (rect.y < viewport.y + margin)
    {
        scrollOffset -= viewport.y + margin - rect.y;
    }
    else if (rect.y + rect.height > viewport.y + viewport.height - margin)
    {
        scrollOffset += rect.y + rect.height - (viewport.y + viewport.height - margin);
    }
    scrollOffset = std::max(0.0F, scrollOffset);
}

void ResetFocus(FocusNavigation& focus)
{
    focus.visible = false;
    focus.focused = 0;
    focus.move = 0;
    focus.adjust = 0;
    focus.activate = false;
    focus.reveal = false;
}

bool StepChoice(const FocusItem& item, std::size_t count, std::size_t& selected)
{
    if (count == 0U)
    {
        return false;
    }
    const std::size_t previous = selected;
    if (item.adjust < 0 && selected > 0U)
    {
        --selected;
    }
    else if (item.adjust > 0 && selected + 1U < count)
    {
        ++selected;
    }
    else if (item.activated)
    {
        selected = (selected + 1U) % count;
    }
    return selected != previous;
}
} // namespace gba
