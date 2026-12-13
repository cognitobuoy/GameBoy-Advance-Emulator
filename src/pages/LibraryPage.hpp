#pragma once

#include "Localization.hpp"
#include "PageAction.hpp"
#include "UI/Renderer2D.hpp"
#include "UI/UI.hpp"

#include <array>
#include <string_view>

namespace gba::pages
{
struct LibraryGame
{
    std::string_view titleKey;
    std::string_view genreKey;
    std::string_view artworkPath;
    int releaseYear;
    GLuint artwork{};
};

[[nodiscard]] PageAction DrawLibraryPage(UI& ui, const Localization& strings, const UITheme& theme, float width,
                           float height, float scale, GLuint badge,
                           const std::array<LibraryGame, 6>& games, int& selected,
                           bool& launchRequested, float& scrollOffset, std::string_view appVersion);
}
