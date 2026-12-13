#include "LibraryPage.hpp"

#include "Components/Card.hpp"
#include "Components/PrimaryButton.hpp"

#include <algorithm>
#include <string>

namespace gba::pages {
PageAction DrawLibraryPage(UI& ui, const Localization& strings, const UITheme& theme, float width,
                           float height, float scale, GLuint badge,
                           const std::array<const char*, 6>& gameKeys, int& selected,
                           bool& launchRequested, float& scrollOffset,
                           std::string_view appVersion) {
  const float textScale = scale * theme.textScale;
  ui.Text(strings.Text("screen.heading"), 48.0F * scale, 2.3F * textScale, theme.text);
  ui.Text(strings.Text("screen.subtitle"), 30.0F * scale, 1.2F * textScale, theme.mutedText);
  if (components::PrimaryButton(ui, strings.Text("nav.settings"), theme.buttonHeight, theme))
    return PageAction::Settings;

  const int columns = width < 680.0F ? 1 : (width < 1040.0F ? 2 : 3);
  const float rowGap = theme.componentSpacing;
  const float cardHeight = 188.0F * scale;
  const int rowCount = (static_cast<int>(gameKeys.size()) + columns - 1) / columns;
  const float contentHeight = static_cast<float>(rowCount) * cardHeight +
                              static_cast<float>(std::max(0, rowCount - 1)) * rowGap;
  const float scrollHeight = std::max(96.0F * scale, height - 300.0F * scale);

  const float contentWidth = ui.BeginScrollArea(scrollHeight, contentHeight, scrollOffset);
  const float cardWidth = std::max(0.0F, (contentWidth - static_cast<float>(columns - 1) * rowGap) /
                                             static_cast<float>(columns));
  for (int row = 0; row < rowCount; ++row) {
    ui.BeginFlexContainer(FlexDirection::Row, 0.0F, cardHeight, rowGap, 0.0F, {0, 0, 0, 0}, 0.0F);
    for (int column = 0; column < columns; ++column) {
      const int index = row * columns + column;
      if (index >= static_cast<int>(gameKeys.size()))
        break;
      const bool isSelected = selected == index;
      components::BeginCard(ui, cardWidth, cardHeight, theme, isSelected);

      const float coverWidth = std::min(102.0F * scale, cardWidth * 0.31F);
      const float innerHeight = cardHeight - theme.componentPadding * scale;
      ui.BeginFlexContainer(FlexDirection::Column, coverWidth, innerHeight,
                            theme.componentSpacing * 0.25F, theme.componentPadding * 0.35F,
                            theme.panel, theme.radius * 0.75F);
      const float imageSide = std::max(
          0.0F, std::min(64.0F * scale, std::min(coverWidth - theme.componentPadding * scale,
                                                 innerHeight * 0.43F)));
      ui.Image(badge, imageSide, imageSide);
      ui.Text(strings.Text("cover.game_boy"), 22.0F * scale, 0.9F * textScale, theme.text);
      ui.Text(strings.Text("cover.advance"), 22.0F * scale, 0.9F * textScale, theme.text);
      ui.EndContainer();

      ui.BeginFlexContainer(FlexDirection::Column, 0.0F, innerHeight, theme.componentSpacing * 0.5F,
                            0.0F, {0, 0, 0, 0}, 0.0F, 1.0F);
      ui.Text(strings.Text(gameKeys[static_cast<std::size_t>(index)]), 58.0F * scale,
              1.25F * textScale, theme.text);
      ui.Text(strings.Text("screen.platform"), 24.0F * scale, 0.95F * textScale, theme.mutedText);
      const auto label = strings.Text(isSelected ? "button.play" : "button.select");
      if (components::PrimaryButton(ui, label, theme.buttonHeight, theme)) {
        selected = index;
        launchRequested = true;
      }
      ui.EndContainer();
      ui.EndContainer();
    }
    ui.EndContainer();
  }
  ui.EndContainer();

  const std::string footer =
      (launchRequested ? std::string(strings.Text("screen.selected")) + ": " +
                             std::string(strings.Text(gameKeys[static_cast<std::size_t>(selected)]))
                       : std::string(strings.Text("screen.footer"))) +
      "   " + std::string(strings.Text("app.version")) + " " + std::string(appVersion);
  ui.Text(footer, 28.0F * scale, 1.0F * textScale, theme.mutedText);
  return PageAction::None;
}
} // namespace gba::pages
