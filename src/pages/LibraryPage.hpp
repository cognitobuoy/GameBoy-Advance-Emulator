#pragma once

#include "Localization.hpp"
#include "PageAction.hpp"
#include "UI/Renderer2D.hpp"
#include "UI/UI.hpp"

#include <array>
#include <string_view>

namespace gba::pages
{
[[nodiscard]] PageAction DrawLibraryPage(UI& ui, const Localization& strings, const UITheme& theme, float width,
                           float height, float scale, GLuint badge,
                           const std::array<const char*, 6>& gameKeys, int& selected,
                           bool& launchRequested, float& scrollOffset, std::string_view appVersion);
}
