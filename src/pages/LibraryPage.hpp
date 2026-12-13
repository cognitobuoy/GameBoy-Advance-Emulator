#pragma once

#include "Localization.hpp"
#include "PageAction.hpp"
#include "UI/Renderer2D.hpp"
#include "UI/UI.hpp"

#include <string_view>
#include <vector>

namespace gba::pages
{
struct LibraryGame
{
    memory::String title;
    memory::String path;
    GLuint artwork{};
};

[[nodiscard]] memory::Vector<LibraryGame> ScanROMDirectory(std::string_view directory);

[[nodiscard]] PageAction DrawLibraryPage(UI& ui, const Localization& strings, const UITheme& theme,
                                         float width, float height, float scale, GLuint badge,
                                         const memory::Vector<LibraryGame>& games, int& selected,
                                         bool& launchRequested, float& scrollOffset,
                                         std::string_view appVersion);
} // namespace gba::pages
