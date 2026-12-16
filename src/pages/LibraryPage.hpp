#pragma once

#include "Localization.hpp"
#include "PageAction.hpp"
#include "RomLibrary.hpp"
#include "UI/Renderer2D.hpp"
#include "UI/TextEdit.hpp"
#include "UI/UI.hpp"

#include <cstddef>
#include <limits>
#include <span>
#include <string_view>

namespace gba::components
{
class AppIconCache;
} // namespace gba::components

namespace gba::pages
{
// The screenshot shown for a ROM; zero until its thumbnail has been captured or loaded.
struct RomArtwork
{
    GLuint texture{0};
    bool failed{false};
};

struct LibraryState
{
    TextEdit search{256};
    bool searchFocused{false};
    RomSort sort{RomSort::Name};
    // Indices into the ROM list of the games that match the search, in display order.
    memory::Vector<std::size_t> visible;
    std::size_t selected{0};
    float scrollOffset{0.0F};
    float scrollTarget{0.0F};
    bool scrollToSelection{false};
    std::size_t thumbnailsPending{0};
    std::size_t spotlightGame{std::numeric_limits<std::size_t>::max()};
    // Grid geometry from the last frame, used for keyboard navigation.
    int columns{1};
    bool launchRequested{false};
    bool rescanRequested{false};
    // Shown in the footer while a controller is connected, naming its buttons.
    memory::String controllerHint;
};

// Recomputes the visible games after the ROM list, search text, or sort order changes and
// keeps the selection on a visible game.
void RefreshVisibleGames(LibraryState& state, std::span<const RomEntry> roms);
// Moves the selection by step positions in display order, clamped to the visible games.
void MoveSelection(LibraryState& state, int step);

[[nodiscard]] PageAction DrawLibraryPage(UI& ui, const Localization& strings, const UITheme& theme,
                                         float scale, components::AppIconCache& appIcons,
                                         std::span<const RomEntry> roms,
                                         std::span<const RomArtwork> artwork, LibraryState& state,
                                         std::string_view appVersion,
                                         std::string_view romDirectory);
} // namespace gba::pages
