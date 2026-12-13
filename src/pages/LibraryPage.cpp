#include "LibraryPage.hpp"

#include "Components/Card.hpp"
#include "Components/PrimaryButton.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <utility>

namespace gba::pages
{
memory::Vector<LibraryGame> ScanROMDirectory(std::string_view directory)
{
    const std::filesystem::path romDirectory(directory);
    std::filesystem::create_directories(romDirectory);
    memory::Vector<LibraryGame> games;
    for (const auto& entry : std::filesystem::directory_iterator(romDirectory))
    {
        if (!entry.is_regular_file())
        {
            continue;
        }
        auto extension = entry.path().extension().string();
        std::transform(extension.begin(), extension.end(), extension.begin(),
                       [](unsigned char character)
                       { return static_cast<char>(std::tolower(character)); });
        if (extension != ".gba" && extension != ".agb")
        {
            continue;
        }
        std::ifstream rom(entry.path(), std::ios::binary);
        if (!rom)
        {
            continue;
        }
        char headerTitle[12]{};
        rom.seekg(0xA0);
        rom.read(headerTitle, static_cast<std::streamsize>(sizeof(headerTitle)));
        memory::String title;
        for (const char rawCharacter : headerTitle)
        {
            const auto character = static_cast<unsigned char>(rawCharacter);
            if (character == 0)
            {
                break;
            }
            if (character >= 32U && character <= 126U)
            {
                title.push_back(static_cast<char>(character));
            }
        }
        if (title.empty())
        {
            const auto stem = entry.path().stem().string();
            title.assign(stem.begin(), stem.end());
        }
        const auto nativePath = entry.path().string();
        games.push_back(
            {std::move(title), memory::String(nativePath.begin(), nativePath.end()), 0});
    }
    std::sort(games.begin(), games.end(), [](const LibraryGame& left, const LibraryGame& right)
              { return left.title < right.title; });
    return games;
}

PageAction DrawLibraryPage(UI& ui, const Localization& strings, const UITheme& theme, float width,
                           float height, float scale, GLuint badge,
                           const memory::Vector<LibraryGame>& games, int& selected,
                           bool& launchRequested, float& scrollOffset, std::string_view appVersion)
{
    const float textScale = scale * theme.textScale;
    ui.Text(strings.Text("screen.heading"), theme.libraryHeadingWidth * scale,
            theme.libraryHeadingTextScale * textScale, theme.text);
    ui.Text(strings.Text("screen.subtitle"), theme.librarySubtitleWidth * scale,
            theme.librarySubtitleTextScale * textScale, theme.mutedText);
    if (components::PrimaryButton(ui, strings.Text("nav.settings"), theme))
    {
        return PageAction::Settings;
    }

    const float logicalWidth = width / scale;
    const int columns = logicalWidth < theme.libraryOneColumnBreakpoint
                            ? 1
                            : (logicalWidth < theme.libraryTwoColumnBreakpoint ? 2 : 3);
    const float rowGap = theme.componentSpacing;
    const float cardHeight = theme.libraryCardHeight * scale;
    if (games.empty())
    {
        ui.Text(strings.Text("screen.no_games"), theme.librarySubtitleWidth * scale,
                theme.libraryPlatformTextScale * textScale, theme.mutedText);
    }
    const int rowCount = (static_cast<int>(games.size()) + columns - 1) / columns;
    const float contentHeight = static_cast<float>(rowCount) * cardHeight +
                                static_cast<float>(std::max(0, rowCount - 1)) * rowGap;
    const float scrollHeight = std::max(theme.libraryMinimumScrollHeight * scale,
                                        height - theme.libraryScrollBottomInset * scale);

    const float contentWidth = ui.BeginScrollArea(scrollHeight, contentHeight, scrollOffset);
    const float cardWidth =
        std::max(0.0F, (contentWidth - static_cast<float>(columns - 1) * rowGap) /
                           static_cast<float>(columns));
    for (int row = 0; row < rowCount; ++row)
    {
        ui.BeginFlexContainer(FlexDirection::Row, 0.0F, cardHeight, rowGap, 0.0F, {0, 0, 0, 0},
                              0.0F);
        for (int column = 0; column < columns; ++column)
        {
            const int index = row * columns + column;
            if (index >= static_cast<int>(games.size()))
            {
                break;
            }
            const auto& game = games[static_cast<std::size_t>(index)];
            const bool isSelected = selected == index;
            components::BeginCard(ui, cardWidth, cardHeight, theme, isSelected);

            const float coverWidth =
                std::min(theme.libraryCoverWidth * scale, cardWidth * theme.libraryCoverWidthRatio);
            const float innerHeight = cardHeight - theme.componentPadding * scale;
            ui.BeginFlexContainer(FlexDirection::Column, coverWidth, innerHeight,
                                  theme.componentSpacing * theme.libraryCoverGapFactor, 0.0F,
                                  theme.panel, theme.radius * theme.libraryCoverRadiusFactor);
            const float imageWidth =
                std::max(0.0F, std::min(theme.libraryCoverImageSize * scale, coverWidth));
            const float imageHeight =
                std::max(0.0F, std::min(innerHeight * theme.libraryCoverImageHeightRatio,
                                        imageWidth / theme.libraryCoverAspectRatio));
            ui.Image(game.artwork == 0 ? badge : game.artwork, imageWidth, imageHeight);
            ui.EndContainer();

            ui.BeginFlexContainer(FlexDirection::Column, 0.0F, innerHeight,
                                  theme.componentSpacing * theme.libraryTextGapFactor, 0.0F,
                                  {0, 0, 0, 0}, 0.0F, 1.0F);
            ui.Text(game.title, theme.libraryGameTitleWidth * scale,
                    theme.libraryGameTitleTextScale * textScale, theme.text);
            ui.Text(strings.Text("screen.rom"), theme.libraryPlatformWidth * scale,
                    theme.libraryPlatformTextScale * textScale, theme.mutedText);
            ui.Text(strings.Text("screen.platform"), theme.libraryPlatformWidth * scale,
                    theme.libraryPlatformTextScale * textScale, theme.mutedText);
            const auto label = strings.Text(isSelected ? "button.play" : "button.select");
            if (components::PrimaryButton(ui, label, theme))
            {
                selected = index;
                launchRequested = true;
            }
            ui.EndContainer();
            ui.EndContainer();
        }
        ui.EndContainer();
    }
    ui.EndContainer();

    const memory::String footer =
        (launchRequested && !games.empty()
             ? memory::String(strings.Text("screen.selected")) + ": " +
                   memory::String(games[static_cast<std::size_t>(selected)].title)
             : memory::String(strings.Text("screen.footer"))) +
        "   " + memory::String(strings.Text("app.version")) + " " + memory::String(appVersion);
    ui.Text(footer, theme.libraryFooterWidth * scale, textScale, theme.mutedText);
    return PageAction::None;
}
} // namespace gba::pages
