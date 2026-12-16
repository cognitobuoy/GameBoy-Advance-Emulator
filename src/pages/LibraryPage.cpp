#include "LibraryPage.hpp"

#include "Components/AppIconCache.hpp"
#include "Components/RadioGroup.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>

namespace gba::pages
{
namespace
{
constexpr std::uint64_t spotlightAnimationId = 0x73706F746C696768ULL;
constexpr Color shadowColor{0.0F, 0.0F, 0.0F, 1.0F};

[[nodiscard]] memory::String Initials(std::string_view name)
{
    memory::String initials;
    bool wordStart = true;
    for (const char character : name)
    {
        if (character == ' ' || character == '-' || character == ':')
        {
            wordStart = true;
            continue;
        }
        if (wordStart && std::isalnum(static_cast<unsigned char>(character)) != 0)
        {
            initials.push_back(character);
            if (initials.size() == 2U)
            {
                break;
            }
        }
        wordStart = false;
    }
    return initials.empty() ? memory::String("?") : initials;
}

[[nodiscard]] memory::String ProductCode(const RomEntry& rom)
{
    return rom.header.gameCode.size() == 4U ? "AGB-" + rom.header.gameCode : memory::String();
}

// Pill-shaped labels use the Label role, or Caption when space is tight.
[[nodiscard]] float ChipHeight(const Typography& type, TextRole role)
{
    return type.Height(role) + 2.0F * std::max(3.0F, std::round(3.0F * type.scale));
}

[[nodiscard]] float ChipWidth(const Typography& type, std::string_view text, TextRole role)
{
    return type.Width(text, role) + ChipHeight(type, role);
}

// Draws a slightly rounded label and returns its width. Chip text is always fully opaque.
[[nodiscard]] float DrawChip(Renderer2D& renderer, const Typography& type, float x, float y,
                             std::string_view text, TextRole role, Color background,
                             Color foreground)
{
    const float height = ChipHeight(type, role);
    const float width = ChipWidth(type, text, role);
    renderer.DrawRoundedQuad(x, y, width, height, height * 0.25F, background);
    renderer.DrawText(x + height * 0.5F, y + (height - type.Height(role)) * 0.5F,
                      type.GlyphScale(role), text, foreground, StyleFor(role).weight);
    return width;
}

// A soft highlight sweeping across a placeholder while its screenshot is being captured.
void DrawShimmer(Renderer2D& renderer, const Rect& area, double time, Color highlight)
{
    const float phase = static_cast<float>(std::fmod(time * 0.8, 1.0));
    const float bandWidth = area.width * 0.4F;
    const float center = area.x - bandWidth + phase * (area.width + 2.0F * bandWidth);
    const float left = std::max(area.x, center - bandWidth * 0.5F);
    const float middle = std::clamp(center, area.x, area.x + area.width);
    const float right = std::min(area.x + area.width, center + bandWidth * 0.5F);
    const Color clear = animation::WithOpacity(highlight, 0.0F);
    const float top = area.y + area.height * 0.04F;
    const float height = area.height * 0.92F;
    if (middle > left)
    {
        renderer.DrawGradient(left, top, middle - left, height, 0.0F, clear, highlight, true);
    }
    if (right > middle)
    {
        renderer.DrawGradient(middle, top, right - middle, height, 0.0F, highlight, clear, true);
    }
}

void DrawArtwork(UI& ui, const UITheme& theme, const Rect& area, float radius, const RomEntry& rom,
                 const RomArtwork& artwork, std::uint64_t id)
{
    auto& renderer = ui.Renderer();
    const float reveal = ui.Animate(id, artwork.texture != 0 ? 1.0F : 0.0F, 0.0F);
    if (reveal < 1.0F)
    {
        renderer.DrawGradient(area.x, area.y, area.width, area.height, radius,
                              animation::Lerp(theme.card, theme.accent, 0.38F),
                              animation::Lerp(theme.card, theme.canvas, 0.55F));
        const auto initials = Initials(rom.displayName);
        // Large initials stand in for the screenshot until it arrives.
        const float initialsScale = std::max(
            1.0F,
            std::floor(std::min(area.height * 0.36F / 7.0F,
                                area.width * 0.5F / (6.0F * static_cast<float>(initials.size())))));
        renderer.DrawText(area.x + (area.width - Renderer2D::MeasureText(initials, initialsScale,
                                                                         FontWeight::Bold)) *
                                       0.5F,
                          area.y + (area.height - 7.0F * initialsScale) * 0.5F, initialsScale,
                          initials, animation::WithOpacity(theme.text, 0.5F), FontWeight::Bold);
        if (artwork.texture == 0 && !artwork.failed)
        {
            DrawShimmer(renderer, area, ui.Time(), animation::WithOpacity(theme.text, 0.12F));
        }
    }
    if (artwork.texture != 0)
    {
        renderer.DrawImage(artwork.texture, area.x, area.y, area.width, area.height,
                           {1.0F, 1.0F, 1.0F, reveal}, radius);
    }
}

// Draws one game tile and returns true when it is clicked.
[[nodiscard]] bool DrawTile(UI& ui, const Localization& strings, const UITheme& theme, float scale,
                            const Rect& tile, const RomEntry& rom, const RomArtwork& artwork,
                            bool selected)
{
    auto& renderer = ui.Renderer();
    const std::uint64_t id = animation::Hash(rom.path);
    const bool hovered = ui.Hovered(tile);
    const float hover = ui.Animate(id, hovered ? 1.0F : 0.0F, 0.0F);
    const float selection = ui.Animate(id ^ 1U, selected ? 1.0F : 0.0F, selected ? 1.0F : 0.0F);
    const float raise = animation::EaseOutCubic(std::max(hover, selection * 0.6F));
    const float lift = 5.0F * scale * raise;
    const Rect card{tile.x, tile.y - lift, tile.width, tile.height};
    const float radius = theme.radius;

    renderer.DrawShadow(card.x + 2.0F * scale, card.y + (5.0F + 4.0F * raise) * scale,
                        card.width - 4.0F * scale, card.height, radius,
                        (10.0F + 8.0F * raise) * scale,
                        animation::WithOpacity(shadowColor, 0.18F + 0.17F * raise));
    renderer.DrawRoundedQuad(card.x, card.y, card.width, card.height, radius,
                             animation::Lerp(theme.card, theme.cardSelected, selection));
    renderer.DrawRoundedOutline(
        card.x, card.y, card.width, card.height, radius, std::max(1.0F, theme.borderWidth),
        animation::Lerp(theme.border, theme.borderSelected, std::max(selection, hover * 0.6F)));
    if (selection > 0.0F)
    {
        // A breathing focus ring outside the card marks the selected game.
        const float ringGap = 3.0F * scale;
        const float pulse = animation::Pulse(ui.Time(), 1.8F);
        renderer.DrawRoundedOutline(
            card.x - ringGap, card.y - ringGap, card.width + 2.0F * ringGap,
            card.height + 2.0F * ringGap, radius + ringGap, 2.0F * scale,
            animation::WithOpacity(theme.borderSelected, selection * (0.45F + 0.4F * pulse)));
    }

    const float inset = 8.0F * scale;
    const Rect image{card.x + inset, card.y + inset, card.width - 2.0F * inset,
                     (card.width - 2.0F * inset) * 2.0F / 3.0F};
    const float imageRadius = std::max(2.0F, radius - inset * 0.5F);
    DrawArtwork(ui, theme, image, imageRadius, rom, artwork, id ^ 2U);

    const Typography type = ui.Type();
    if (rom.hasSave)
    {
        const auto label = strings.Text("library.save");
        const float chipWidth = ChipWidth(type, label, TextRole::Caption);
        [[maybe_unused]] const float drawn = DrawChip(
            renderer, type, image.x + image.width - chipWidth - 6.0F * scale,
            image.y + 6.0F * scale, label, TextRole::Caption, theme.accent, theme.accentText);
    }
    if (hover > 0.01F)
    {
        renderer.DrawRoundedQuad(image.x, image.y, image.width, image.height, imageRadius,
                                 animation::WithOpacity(shadowColor, 0.3F * hover));
        const float buttonRadius = 20.0F * scale * animation::EaseOutBack(hover);
        const float centerX = image.x + image.width * 0.5F;
        const float centerY = image.y + image.height * 0.5F;
        renderer.DrawRoundedQuad(centerX - buttonRadius, centerY - buttonRadius,
                                 2.0F * buttonRadius, 2.0F * buttonRadius, buttonRadius,
                                 animation::WithOpacity(theme.accent, hover));
        const float arrow = buttonRadius * 0.42F;
        renderer.DrawTriangle(centerX - arrow * 0.7F, centerY - arrow, centerX - arrow * 0.7F,
                              centerY + arrow, centerX + arrow, centerY,
                              animation::WithOpacity(theme.accentText, hover));
    }

    const float titleY = image.y + image.height + 12.0F * scale;
    type.Draw(renderer, image.x, titleY, type.Fit(rom.displayName, TextRole::Title, image.width),
              TextRole::Title, theme.text);
    auto meta = ProductCode(rom);
    if (!meta.empty())
    {
        meta += "   ";
    }
    meta += FormatRomSize(rom.fileSize);
    type.Draw(renderer, image.x, titleY + type.Height(TextRole::Title) + 7.0F * scale,
              type.Fit(meta, TextRole::Caption, image.width), TextRole::Caption, theme.text);
    return ui.Clicked(tile);
}

void DrawSpotlight(UI& ui, const Localization& strings, const UITheme& theme, float scale,
                   std::size_t gameIndex, const RomEntry& rom, const RomArtwork& artwork,
                   LibraryState& state)
{
    auto& renderer = ui.Renderer();
    if (state.spotlightGame != gameIndex)
    {
        ui.Animations().Reset(spotlightAnimationId, 0.0F);
        state.spotlightGame = gameIndex;
    }
    const float reveal = animation::EaseOutCubic(ui.Animate(spotlightAnimationId, 1.0F, 0.0F));
    const Rect area = ui.ContainerRect();
    const Typography type = ui.Type();

    float imageWidth = area.width;
    float imageHeight = imageWidth * 2.0F / 3.0F;
    const float maximumImageHeight = area.height * 0.46F;
    if (imageHeight > maximumImageHeight)
    {
        imageHeight = maximumImageHeight;
        imageWidth = imageHeight * 1.5F;
    }
    const Rect image{area.x + (area.width - imageWidth) * 0.5F, area.y, imageWidth, imageHeight};
    renderer.DrawShadow(image.x + 4.0F * scale, image.y + 10.0F * scale, image.width - 8.0F * scale,
                        image.height, theme.radius, 18.0F * scale,
                        animation::WithOpacity(shadowColor, 0.35F));
    const float previousOpacity = renderer.Opacity();
    renderer.SetOpacity(previousOpacity * (0.3F + 0.7F * reveal));
    DrawArtwork(ui, theme, image, theme.radius, rom, artwork, animation::Hash(rom.path) ^ 3U);
    renderer.SetOpacity(previousOpacity * reveal);
    ui.Spacer(imageHeight + 10.0F * scale);

    const float slide = (1.0F - reveal) * 18.0F * scale;
    ui.Text(rom.displayName, TextRole::Heading2, theme.text, {0.0F, 0.0F, 0.0F, slide});

    const Rect chips = ui.Reserve(area.width, ChipHeight(type, TextRole::Label),
                                  {4.0F * scale, 0.0F, 4.0F * scale, 0.0F});
    std::array<std::pair<memory::String, bool>, 4> labels{};
    labels[0] = {ProductCode(rom), false};
    if (const auto region = RegionKey(rom.header.gameCode); !region.empty())
    {
        labels[1] = {memory::String(strings.Text(region)), false};
    }
    labels[2] = {FormatRomSize(rom.fileSize), false};
    if (rom.hasSave)
    {
        labels[3] = {memory::String(strings.Text("library.save")), true};
    }
    float chipX = chips.x + slide;
    for (const auto& [label, highlighted] : labels)
    {
        if (label.empty())
        {
            continue;
        }
        if (chipX + ChipWidth(type, label, TextRole::Label) > chips.x + chips.width)
        {
            break;
        }
        chipX += DrawChip(renderer, type, chipX, chips.y, label, TextRole::Label,
                          highlighted ? theme.accent : theme.cardSelected,
                          highlighted ? theme.accentText : theme.text) +
                 6.0F * scale;
    }

    const Insets detailMargin{0.0F, 0.0F, 0.0F, slide};
    ui.Text(strings.Text(rom.hasSave ? "library.has_save" : "library.no_save"), TextRole::Body,
            rom.hasSave ? theme.text : theme.mutedText, detailMargin);
    if (!rom.header.title.empty())
    {
        ui.Text(memory::String(strings.Text("library.header_title")) + "  " + rom.header.title,
                TextRole::Caption, theme.text, detailMargin);
    }
    if (!rom.header.makerCode.empty())
    {
        std::array<char, 16> version{};
        const int length = std::snprintf(version.data(), version.size(), "%u",
                                         static_cast<unsigned>(rom.header.version));
        ui.Text(memory::String(strings.Text("library.maker")) + "  " + rom.header.makerCode +
                    "   " + memory::String(strings.Text("library.revision")) + "  " +
                    memory::String(version.data(), static_cast<std::size_t>(std::max(0, length))),
                TextRole::Caption, theme.text, detailMargin);
    }

    const float playHeight = theme.controlHeight * 1.2F;
    ui.Spacer(std::max(0.0F, ui.RemainingSpace() - playHeight));
    if (ui.FlexButton(strings.Text("library.play"), 0.0F, playHeight, 0.0F, theme.accent,
                      theme.accentText))
    {
        state.launchRequested = true;
    }
    renderer.SetOpacity(previousOpacity);
}

void DrawGrid(UI& ui, const Localization& strings, const UITheme& theme, float scale,
              std::span<const RomEntry> roms, std::span<const RomArtwork> artwork,
              LibraryState& state)
{
    const Rect area = ui.ContainerRect();
    const float gap = theme.componentSpacing;
    if (state.visible.empty())
    {
        ui.Spacer(area.height * 0.25F);
        ui.Text(strings.Text("library.no_matches"), TextRole::Heading2, theme.text);
        ui.Text(memory::String("\"") + state.search.Text() + "\"", TextRole::Body, theme.mutedText);
        const auto clearLabel = strings.Text("library.clear_search");
        if (ui.FlexButton(clearLabel, ui.Type().Width(clearLabel, TextRole::Label) + 48.0F * scale,
                          theme.controlHeight, 0.0F, theme.card, theme.text))
        {
            state.search.Clear();
            state.searchFocused = false;
            RefreshVisibleGames(state, roms);
        }
        return;
    }

    const float gutter = ui.ScrollBarGutter();
    const float topPadding = 10.0F * scale;
    const float bottomPadding = 16.0F * scale;
    const float usableWidth = std::max(0.0F, area.width - gutter);
    const float inset = 8.0F * scale;
    const Typography type = ui.Type();
    // Room for about fourteen characters of a title, so large text means fewer, wider tiles.
    const float minimumTileWidth =
        std::max(196.0F * scale, 14.0F * 6.0F * type.GlyphScale(TextRole::Title) + 2.0F * inset);
    const int columns =
        std::clamp(static_cast<int>((usableWidth + gap) / (minimumTileWidth + gap)), 1, 6);
    const float tileWidth = std::max(0.0F, (usableWidth - static_cast<float>(columns - 1) * gap) /
                                               static_cast<float>(columns));
    const float imageHeight = (tileWidth - 2.0F * inset) * 2.0F / 3.0F;
    const float tileHeight = inset + imageHeight + 12.0F * scale + type.Height(TextRole::Title) +
                             7.0F * scale + type.Height(TextRole::Caption) + inset + 4.0F * scale;
    const auto visibleCount = static_cast<int>(state.visible.size());
    const int rows = (visibleCount + columns - 1) / columns;
    const float rowStride = tileHeight + gap;
    const float contentHeight =
        topPadding + static_cast<float>(rows) * rowStride - gap + bottomPadding;
    const float viewportHeight = area.height;
    state.columns = columns;

    const float maximumScroll = std::max(0.0F, contentHeight - viewportHeight);
    if (state.scrollToSelection)
    {
        const auto position = std::find(state.visible.begin(), state.visible.end(), state.selected);
        if (position != state.visible.end())
        {
            const auto row = static_cast<float>((position - state.visible.begin()) / columns);
            const float rowTop = row * rowStride;
            const float rowBottom = topPadding + row * rowStride + tileHeight + bottomPadding;
            if (rowTop < state.scrollTarget)
            {
                state.scrollTarget = rowTop;
            }
            else if (rowBottom > state.scrollTarget + viewportHeight)
            {
                state.scrollTarget = rowBottom - viewportHeight;
            }
        }
        state.scrollToSelection = false;
    }
    state.scrollTarget = std::clamp(state.scrollTarget, 0.0F, maximumScroll);
    state.scrollOffset =
        ui.Animations().Enabled()
            ? animation::Approach(state.scrollOffset, state.scrollTarget, 16.0F, ui.DeltaSeconds())
            : state.scrollTarget;
    const float requestedOffset = state.scrollOffset;
    [[maybe_unused]] const float contentWidth =
        ui.BeginScrollArea(viewportHeight, contentHeight, state.scrollOffset);
    if (std::abs(state.scrollOffset - requestedOffset) > 0.01F)
    {
        // The scroll bar was dragged; follow it instead of easing back.
        state.scrollTarget = state.scrollOffset;
    }
    ui.Spacer(topPadding);
    const float margin = 24.0F * scale;
    for (int row = 0; row < rows; ++row)
    {
        const float rowTop = topPadding + static_cast<float>(row) * rowStride;
        if (rowTop + tileHeight < state.scrollOffset - margin ||
            rowTop > state.scrollOffset + viewportHeight + margin)
        {
            ui.Spacer(rowStride);
            continue;
        }
        ui.BeginFlexContainer(FlexDirection::Row, 0.0F, tileHeight, gap, 0.0F, {0, 0, 0, 0}, 0.0F);
        for (int column = 0; column < columns; ++column)
        {
            const int position = row * columns + column;
            if (position >= visibleCount)
            {
                break;
            }
            const std::size_t gameIndex = state.visible[static_cast<std::size_t>(position)];
            const Rect tile = ui.Reserve(tileWidth, tileHeight);
            if (DrawTile(ui, strings, theme, scale, tile, roms[gameIndex], artwork[gameIndex],
                         gameIndex == state.selected))
            {
                if (gameIndex == state.selected)
                {
                    state.launchRequested = true;
                }
                state.selected = gameIndex;
            }
        }
        ui.EndContainer();
    }
    ui.EndContainer();
}

[[nodiscard]] PageAction DrawEmptyLibrary(UI& ui, const Localization& strings, const UITheme& theme,
                                          float scale, components::AppIconCache& appIcons,
                                          std::string_view romDirectory, LibraryState& state)
{
    auto& renderer = ui.Renderer();
    const Rect area = ui.ContainerRect();
    const Typography type = ui.Type();
    const float cardWidth = std::min(area.width, 560.0F * scale);
    const float padding = 24.0F * scale;
    const float gap = 10.0F * scale;
    // The icon is made at its drawn size and placed on whole pixels so it stays crisp.
    const float iconSize = std::round(56.0F * scale);
    const auto heading = strings.Text("library.empty_heading");
    const auto body = strings.Text("library.empty_body");
    const float textWidth = std::max(0.0F, cardWidth - 2.0F * padding);
    // Grow past the usual height when large text needs the room.
    const float contentHeight =
        iconSize + ui.TextBlockHeight(heading, TextRole::Heading2, textWidth) +
        ui.TextBlockHeight(body, TextRole::Body, textWidth) + ChipHeight(type, TextRole::Caption) +
        theme.controlHeight + 4.0F * gap;
    const float cardHeight =
        std::min(area.height, std::max(320.0F * scale, contentHeight + 2.0F * padding));
    ui.BeginFlexContainer(FlexDirection::Column, cardWidth, cardHeight, gap, padding, theme.card,
                          theme.radius, 0.0F,
                          {std::max(0.0F, (area.height - cardHeight) * 0.4F), 0.0F, 0.0F,
                           std::max(0.0F, (area.width - cardWidth) * 0.5F)},
                          theme.border, theme.borderWidth);
    const float bob = 4.0F * scale * (animation::Pulse(ui.Time(), 3.0F) - 0.5F);
    const Rect icon = ui.Reserve(iconSize, iconSize);
    renderer.DrawImage(appIcons.Texture(static_cast<int>(iconSize)), std::round(icon.x),
                       std::round(icon.y + bob), iconSize, iconSize);
    ui.Text(heading, TextRole::Heading2, theme.text);
    ui.Text(body, TextRole::Body, theme.mutedText);
    const Rect folder = ui.Reserve(ui.ContainerRect().width, ChipHeight(type, TextRole::Caption));
    const memory::String folderLabel =
        memory::String(strings.Text("library.rom_folder")) + "  " + memory::String(romDirectory);
    [[maybe_unused]] const float chipWidth =
        DrawChip(renderer, type, folder.x, folder.y,
                 type.Fit(folderLabel, TextRole::Caption, folder.width - folder.height),
                 TextRole::Caption, theme.cardSelected, theme.text);
    ui.BeginFlexContainer(FlexDirection::Row, 0.0F, theme.controlHeight, 10.0F * scale, 0.0F,
                          {0, 0, 0, 0}, 0.0F);
    PageAction action = PageAction::None;
    const auto rescanLabel = strings.Text("library.rescan");
    if (ui.FlexButton(rescanLabel, type.Width(rescanLabel, TextRole::Label) + 48.0F * scale,
                      theme.controlHeight, 0.0F, theme.accent, theme.accentText))
    {
        state.rescanRequested = true;
    }
    const auto settingsLabel = strings.Text("nav.settings");
    if (ui.FlexButton(settingsLabel, type.Width(settingsLabel, TextRole::Label) + 48.0F * scale,
                      theme.controlHeight, 0.0F, theme.cardSelected, theme.text))
    {
        action = PageAction::Settings;
    }
    ui.EndContainer();
    ui.EndContainer();
    return action;
}
} // namespace

void RefreshVisibleGames(LibraryState& state, std::span<const RomEntry> roms)
{
    state.visible = FilterRoms(roms, state.search.Text(), state.sort);
    if (!state.visible.empty() && std::find(state.visible.begin(), state.visible.end(),
                                            state.selected) == state.visible.end())
    {
        state.selected = state.visible.front();
    }
    state.scrollToSelection = true;
}

void MoveSelection(LibraryState& state, int step)
{
    if (state.visible.empty())
    {
        return;
    }
    const auto current = std::find(state.visible.begin(), state.visible.end(), state.selected);
    const auto position =
        current == state.visible.end() ? 0 : static_cast<int>(current - state.visible.begin());
    const int last = static_cast<int>(state.visible.size()) - 1;
    const int next = std::clamp(position + step, 0, last);
    state.selected = state.visible[static_cast<std::size_t>(next)];
    state.scrollToSelection = true;
}

PageAction DrawLibraryPage(UI& ui, const Localization& strings, const UITheme& theme, float scale,
                           components::AppIconCache& appIcons, std::span<const RomEntry> roms,
                           std::span<const RomArtwork> artwork, LibraryState& state,
                           std::string_view appVersion, std::string_view romDirectory)
{
    auto& renderer = ui.Renderer();
    PageAction action = PageAction::None;
    const Typography type = ui.Type();
    const float gap = theme.componentSpacing;
    const Rect page = ui.ContainerRect();

    // A soft accent glow behind the header gives the page some depth.
    renderer.DrawGradient(page.x - theme.componentPadding, page.y - theme.componentPadding,
                          page.width + 2.0F * theme.componentPadding, 170.0F * scale, 0.0F,
                          animation::WithOpacity(theme.accent, 0.16F),
                          animation::WithOpacity(theme.accent, 0.0F));

    // Header: title and count, search, and settings.
    // Tall enough for the heading, its underline, and the subtitle at any text size.
    const float headerHeight =
        std::max({58.0F * scale, theme.controlHeight,
                  type.Height(TextRole::Heading1) + type.Height(TextRole::Body) + 23.0F * scale});
    ui.BeginFlexContainer(FlexDirection::Row, 0.0F, headerHeight, gap, 0.0F, {0, 0, 0, 0}, 0.0F);
    {
        const Rect header = ui.ContainerRect();
        const auto settingsLabel = strings.Text("nav.settings");
        const float settingsWidth = type.Width(settingsLabel, TextRole::Label) + 44.0F * scale;
        const float searchWidth = std::min(300.0F * scale, header.width * 0.36F);
        const float titleWidth =
            std::max(0.0F, header.width - searchWidth - settingsWidth - 2.0F * gap);
        const Rect title = ui.Reserve(titleWidth, headerHeight);
        type.Draw(renderer, title.x, title.y + 2.0F * scale,
                  type.Fit(strings.Text("library.heading"), TextRole::Heading1, title.width),
                  TextRole::Heading1, theme.text);
        const float underlineY =
            title.y + 2.0F * scale + type.Height(TextRole::Heading1) + 5.0F * scale;
        const float underlineWidth =
            40.0F * scale * (0.6F + 0.4F * animation::Pulse(ui.Time(), 4.0F));
        renderer.DrawRoundedQuad(title.x, underlineY, underlineWidth, 4.0F * scale, 2.0F * scale,
                                 theme.accent);
        std::array<char, 32> count{};
        const int countLength = std::snprintf(count.data(), count.size(), "%zu ", roms.size());
        const memory::String subtitle =
            memory::String(count.data(), static_cast<std::size_t>(std::max(0, countLength))) +
            memory::String(strings.Text(roms.size() == 1U ? "library.game" : "library.games")) +
            "  /  " + memory::String(strings.Text("library.platform"));
        type.Draw(renderer, title.x, underlineY + 4.0F * scale + 6.0F * scale,
                  type.Fit(subtitle, TextRole::Body, title.width), TextRole::Body, theme.mutedText);

        const float fieldTop = (headerHeight - theme.controlHeight) * 0.5F;
        const auto searchEvent =
            ui.TextInput("library-search", state.search, strings.Text("library.search_placeholder"),
                         state.searchFocused, searchWidth, theme.controlHeight, 0.0F,
                         {fieldTop, 0.0F, 0.0F, 0.0F});
        if (searchEvent == TextInputEvent::Focus)
        {
            state.searchFocused = true;
        }
        else if (searchEvent == TextInputEvent::Blur)
        {
            state.searchFocused = false;
        }
        if (ui.FlexButton(settingsLabel, settingsWidth, theme.controlHeight, 0.0F, theme.card,
                          theme.text, {fieldTop, 0.0F, 0.0F, 0.0F}))
        {
            action = PageAction::Settings;
        }
    }
    ui.EndContainer();

    // Toolbar: sort order and background work.
    ui.BeginFlexContainer(FlexDirection::Row, 0.0F, theme.controlHeight, gap * 0.5F, 0.0F,
                          {0, 0, 0, 0}, 0.0F);
    {
        const Rect toolbar = ui.ContainerRect();
        const auto sortLabel = strings.Text("library.sort");
        const Rect label =
            ui.Reserve(type.Width(sortLabel, TextRole::Label) + 4.0F * scale, theme.controlHeight);
        type.DrawCentered(renderer, label.x, label.y, label.height, sortLabel, TextRole::Label,
                          theme.mutedText);
        const std::array<std::string_view, 3> sortOptions{strings.Text("library.sort_name"),
                                                          strings.Text("library.sort_size"),
                                                          strings.Text("library.sort_recent")};
        std::size_t sortIndex = static_cast<std::size_t>(state.sort);
        // At least wide enough for the longest choice in each of the equal-width buttons.
        float widestSortOption = 0.0F;
        for (const auto option : sortOptions)
        {
            widestSortOption = std::max(widestSortOption, type.Width(option, TextRole::Body));
        }
        const float sortWidth =
            static_cast<float>(sortOptions.size()) *
                (widestSortOption + 3.0F * 10.0F * scale +
                 std::max(theme.radioSize * scale, type.Height(TextRole::Body))) +
            static_cast<float>(sortOptions.size() - 1U) * theme.componentSpacing * 0.25F;
        ui.BeginFlexContainer(FlexDirection::Row,
                              std::min(std::max(390.0F * scale, sortWidth), toolbar.width * 0.7F),
                              theme.controlHeight, 0.0F, 0.0F, {0, 0, 0, 0}, 0.0F);
        if (components::RadioGroup(ui, sortOptions, sortIndex, theme))
        {
            state.sort = static_cast<RomSort>(sortIndex);
            RefreshVisibleGames(state, roms);
        }
        ui.EndContainer();

        memory::String status;
        std::array<char, 32> number{};
        if (state.thumbnailsPending > 0U)
        {
            const int length =
                std::snprintf(number.data(), number.size(), "  %zu", state.thumbnailsPending);
            status = memory::String(strings.Text("library.previews")) +
                     memory::String(number.data(), static_cast<std::size_t>(std::max(0, length)));
        }
        else if (state.visible.size() != roms.size())
        {
            const int length = std::snprintf(number.data(), number.size(), "%zu / %zu",
                                             state.visible.size(), roms.size());
            status = memory::String(strings.Text("library.showing")) + " " +
                     memory::String(number.data(), static_cast<std::size_t>(std::max(0, length)));
        }
        if (!status.empty())
        {
            const float statusWidth = type.Width(status, TextRole::Caption);
            const float dotsWidth = state.thumbnailsPending > 0U ? 30.0F * scale : 0.0F;
            const float statusX = toolbar.x + toolbar.width - statusWidth - dotsWidth;
            type.DrawCentered(renderer, statusX, toolbar.y, toolbar.height, status,
                              TextRole::Caption, theme.text);
            for (int dot = 0; dot < (state.thumbnailsPending > 0U ? 3 : 0); ++dot)
            {
                const float pulse =
                    animation::Pulse(ui.Time() + static_cast<double>(dot) * 0.18, 0.9F);
                const float size = 5.0F * scale;
                renderer.DrawRoundedQuad(
                    statusX + statusWidth + 8.0F * scale + static_cast<float>(dot) * 8.0F * scale,
                    toolbar.y + (toolbar.height - size) * 0.5F, size, size, size * 0.5F,
                    animation::WithOpacity(theme.accent, 0.3F + 0.7F * pulse));
            }
        }
    }
    ui.EndContainer();

    // Body: spotlight on the selected game and the game grid.
    const float footerHeight = type.LineHeight(TextRole::Caption);
    const float bodyHeight = std::max(0.0F, ui.RemainingSpace() - footerHeight - gap);
    ui.BeginFlexContainer(FlexDirection::Row, 0.0F, bodyHeight, gap * 1.25F, 0.0F, {0, 0, 0, 0},
                          0.0F);
    if (roms.empty())
    {
        const auto emptyAction =
            DrawEmptyLibrary(ui, strings, theme, scale, appIcons, romDirectory, state);
        if (emptyAction != PageAction::None)
        {
            action = emptyAction;
        }
    }
    else
    {
        const Rect body = ui.ContainerRect();
        const auto selectedPosition =
            std::find(state.visible.begin(), state.visible.end(), state.selected);
        const bool showSpotlight =
            body.width >= 720.0F * scale && selectedPosition != state.visible.end();
        if (showSpotlight)
        {
            const float spotlightWidth =
                std::clamp(body.width * 0.34F, 260.0F * scale, 420.0F * scale);
            ui.BeginFlexContainer(FlexDirection::Column, spotlightWidth, 0.0F, 8.0F * scale,
                                  16.0F * scale, {0, 0, 0, 0}, theme.radius);
            const Rect panel = ui.LastRect();
            renderer.DrawGradient(panel.x, panel.y, panel.width, panel.height, theme.radius,
                                  animation::Lerp(theme.card, theme.accent, 0.12F), theme.card);
            renderer.DrawRoundedOutline(panel.x, panel.y, panel.width, panel.height, theme.radius,
                                        std::max(1.0F, theme.borderWidth), theme.border);
            DrawSpotlight(ui, strings, theme, scale, state.selected, roms[state.selected],
                          artwork[state.selected], state);
            ui.EndContainer();
        }
        ui.BeginFlexContainer(FlexDirection::Column, 0.0F, 0.0F, gap, 0.0F, {0, 0, 0, 0}, 0.0F);
        DrawGrid(ui, strings, theme, scale, roms, artwork, state);
        ui.EndContainer();
    }
    ui.EndContainer();

    // Footer: shortcuts on the left, version on the right.
    const Rect footer = ui.Reserve(ui.ContainerRect().width, footerHeight);
    const memory::String version =
        memory::String(strings.Text("app.version")) + " " + memory::String(appVersion);
    const float versionWidth = type.Width(version, TextRole::Caption);
    type.DrawCentered(
        renderer, footer.x, footer.y, footer.height,
        type.Fit(state.controllerHint.empty() ? strings.Text("library.footer")
                                              : std::string_view(state.controllerHint),
                 TextRole::Caption, std::max(0.0F, footer.width - versionWidth - 20.0F * scale)),
        TextRole::Caption, theme.text);
    type.DrawCentered(renderer, footer.x + footer.width - versionWidth, footer.y, footer.height,
                      version, TextRole::Caption, theme.text);
    return action;
}
} // namespace gba::pages
