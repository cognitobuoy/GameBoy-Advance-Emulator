#include "LibraryPage.hpp"

#include "Components/Card.hpp"
#include "Components/PrimaryButton.hpp"

#include <algorithm>
#include <string>

namespace gba::pages
{
PageAction DrawLibraryPage(UI& ui, const Localization& strings, const UITheme& theme, float width,
                           float height, float scale, GLuint badge,
                           const std::array<const char*, 6>& gameKeys, int& selected,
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
    const int rowCount = (static_cast<int>(gameKeys.size()) + columns - 1) / columns;
    const float contentHeight = static_cast<float>(rowCount) * cardHeight +
                                static_cast<float>(std::max(0, rowCount - 1)) * rowGap;
    const float scrollHeight =
        std::max(theme.libraryMinimumScrollHeight * scale,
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
            if (index >= static_cast<int>(gameKeys.size()))
            {
                break;
            }
            const bool isSelected = selected == index;
            components::BeginCard(ui, cardWidth, cardHeight, theme, isSelected);

            const float coverWidth = std::min(theme.libraryCoverWidth * scale,
                                              cardWidth * theme.libraryCoverWidthRatio);
            const float innerHeight = cardHeight - theme.componentPadding * scale;
            ui.BeginFlexContainer(FlexDirection::Column, coverWidth, innerHeight,
                                  theme.componentSpacing * theme.libraryCoverGapFactor,
                                  theme.componentPadding * theme.libraryCoverPaddingFactor,
                                  theme.panel, theme.radius * theme.libraryCoverRadiusFactor);
            const float imageSide = std::max(
                0.0F, std::min(theme.libraryCoverImageSize * scale,
                               std::min(coverWidth - theme.componentPadding * scale,
                                        innerHeight * theme.libraryCoverImageHeightRatio)));
            ui.Image(badge, imageSide, imageSide);
            ui.Text(strings.Text("cover.game_boy"), theme.libraryCoverLabelWidth * scale,
                    theme.libraryCoverLabelTextScale * textScale, theme.text);
            ui.Text(strings.Text("cover.advance"), theme.libraryCoverLabelWidth * scale,
                    theme.libraryCoverLabelTextScale * textScale, theme.text);
            ui.EndContainer();

            ui.BeginFlexContainer(FlexDirection::Column, 0.0F, innerHeight,
                                  theme.componentSpacing * theme.libraryTextGapFactor, 0.0F,
                                  {0, 0, 0, 0}, 0.0F, 1.0F);
            ui.Text(strings.Text(gameKeys[static_cast<std::size_t>(index)]),
                    theme.libraryGameTitleWidth * scale, theme.libraryGameTitleTextScale * textScale,
                    theme.text);
            ui.Text(strings.Text("screen.platform"), theme.libraryPlatformWidth * scale,
                    theme.libraryPlatformTextScale * textScale,
                    theme.mutedText);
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
        (launchRequested
             ? memory::String(strings.Text("screen.selected")) + ": " +
                   memory::String(strings.Text(gameKeys[static_cast<std::size_t>(selected)]))
             : memory::String(strings.Text("screen.footer"))) +
        "   " + memory::String(strings.Text("app.version")) + " " + memory::String(appVersion);
    ui.Text(footer, theme.libraryFooterWidth * scale, textScale, theme.mutedText);
    return PageAction::None;
}
} // namespace gba::pages
