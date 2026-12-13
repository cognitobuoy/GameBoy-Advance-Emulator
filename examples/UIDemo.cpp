#include "Components/Card.hpp"
#include "Components/Dropdown.hpp"
#include "Components/PrimaryButton.hpp"
#include "Components/SectionLabel.hpp"
#include "Components/TonalButton.hpp"
#include "Config.hpp"
#include "Localization.hpp"
#include "Logger.hpp"
#include "UI/UI.hpp"
#include "Window.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <filesystem>
#include <string_view>

int RunUIDemo(int argc, char** argv)
{
    try
    {
        gba::AppConfig defaults;
        defaults.locale = gba::SystemLanguageFromEnvironment();
        const auto loadedConfig = gba::LoadConfigFromArgs(argc, argv, std::move(defaults));
        const auto baseTheme = loadedConfig.settings.uiTheme;
        const auto selectedLocale =
            gba::LocaleFromArgs(argc, argv).value_or(loadedConfig.settings.locale);
        auto locale = gba::LoadLocalization(selectedLocale, GBA_UI_DEMO_LOCALE_DIR);
        constexpr std::array<gba::UIColorTheme, 4> availableThemes{
            gba::UIColorTheme::Light, gba::UIColorTheme::CatppuccinMocha,
            gba::UIColorTheme::Matrix, gba::UIColorTheme::Nightly};
        constexpr std::array<const char*, 2> availableLocales{"en", "es"};
        std::size_t selectedThemeOption = 0;
        for (std::size_t index = 0; index < availableThemes.size(); ++index)
        {
            if (baseTheme.colorTheme == availableThemes[index])
            {
                selectedThemeOption = index;
                break;
            }
        }
        std::size_t selectedLocaleOption = locale.Language() == "es" ? 1 : 0;
        gba::Window window(1000, 720, locale.Text("demo.ui.window_title"));
        gba::Renderer2D renderer;
        const auto nativeBadgePath =
            (std::filesystem::path(GBA_EMULATOR_ASSET_DIR) / "gba_badge.ppm").string();
        const gba::memory::String badgePath(nativeBadgePath.begin(), nativeBadgePath.end());
        const auto badge = renderer.LoadImage(badgePath);
        gba::UI ui(renderer, baseTheme);

        float scrollOffset = 0.0F;
        bool tonalSelected = false;
        bool themeDropdownOpen = false;
        bool localeDropdownOpen = false;
        const char* statusKey = "demo.ui.button_hint";
        window.SetScrollCallback(
            [&scrollOffset](double yOffset)
            { scrollOffset = std::max(0.0F, scrollOffset - static_cast<float>(yOffset) * 48.0F); });

        while (!window.ShouldClose())
        {
            int width = 0, height = 0;
            window.FramebufferSize(width, height);
            double mouseX = 0.0, mouseY = 0.0;
            const bool cursorAvailable = window.CursorPosition(mouseX, mouseY);
            const bool mousePressed = cursorAvailable && window.LeftMousePressed();
            int logicalWidth = 0, logicalHeight = 0;
            window.WindowSize(logicalWidth, logicalHeight);
            if (logicalWidth > 0 && logicalHeight > 0)
            {
                mouseX *= static_cast<double>(width) / static_cast<double>(logicalWidth);
                mouseY *= static_cast<double>(height) / static_cast<double>(logicalHeight);
            }

            const float scale = std::clamp(
                std::min(static_cast<float>(width) / 1000.0F, static_cast<float>(height) / 720.0F),
                0.6F, 1.35F);
            auto theme = baseTheme;
            gba::SetColorTheme(theme, availableThemes[selectedThemeOption]);
            theme.componentScale = baseTheme.componentScale * scale;
            theme.componentSpacing = baseTheme.componentSpacing * scale;
            theme.componentPadding = baseTheme.componentPadding * scale;
            theme.margin = baseTheme.margin * scale;
            theme.radius = baseTheme.radius * scale;
            theme.borderWidth = baseTheme.borderWidth * scale;
            theme.controlHeight = baseTheme.controlHeight * scale;
            theme.buttonRadius = baseTheme.buttonRadius * scale;
            theme.textScale = baseTheme.textScale * scale;
            ui.SetTheme(theme);
            const auto& activeTheme = ui.Theme();

            constexpr float titleHeight = 42.0F;
            constexpr float descriptionHeight = 32.0F;
            constexpr float topPanelHeight = 216.0F;
            const float titleSize = titleHeight * scale;
            const float descriptionSize = descriptionHeight * scale;
            const float topPanelSize = topPanelHeight * scale;
            const float rootGap = theme.componentSpacing * 0.75F;
            const float rootContentWidth = std::max(
                0.0F, static_cast<float>(width) - 2.0F * (theme.margin + theme.componentPadding));
            const float rootContentHeight = std::max(
                0.0F, static_cast<float>(height) - 2.0F * (theme.margin + theme.componentPadding));
            const float lowerPanelHeight =
                std::max(0.0F, rootContentHeight - titleSize - descriptionSize - topPanelSize -
                                   3.0F * rootGap);
            const float lowerPanelGap = theme.componentSpacing * 0.75F;
            const float leftPanelWidth = std::max(0.0F, (rootContentWidth - lowerPanelGap) * 0.52F);
            const float rightPanelWidth =
                std::max(0.0F, rootContentWidth - lowerPanelGap - leftPanelWidth);
            const float innerPadding = theme.componentPadding * 0.45F;
            const float sectionLabelHeight = 25.0F * scale;
            const float panelInnerHeight =
                std::max(0.0F, lowerPanelHeight - 2.0F * (innerPadding + theme.borderWidth));
            const float scrollHeight = std::max(0.0F, panelInnerHeight - sectionLabelHeight -
                                                          theme.componentSpacing * 0.45F);
            constexpr float scrollTextHeight = 42.0F + 24.0F + 20.0F + 9.0F * 38.0F;
            const float dropdownHeight = theme.controlHeight;
            const float dropdownGap = theme.componentSpacing * theme.dropdownGapFactor;
            const float dropdownPadding = theme.componentPadding * theme.dropdownPaddingFactor;
            const float dropdownBorder = theme.borderWidth;
            const float themeMenuHeight =
                static_cast<float>(availableThemes.size()) * (dropdownHeight + dropdownGap) +
                activeTheme.dropdownOuterPaddingFactor * (dropdownPadding + dropdownBorder);
            const float localeMenuHeight =
                static_cast<float>(availableLocales.size()) * (dropdownHeight + dropdownGap) +
                activeTheme.dropdownOuterPaddingFactor * (dropdownPadding + dropdownBorder);
            const float themeDropdownChildren = 1.0F + (themeDropdownOpen ? 1.0F : 0.0F);
            const float localeDropdownChildren = 1.0F + (localeDropdownOpen ? 1.0F : 0.0F);
            const float scrollChildCount = 12.0F + themeDropdownChildren + localeDropdownChildren;
            const float dropdownContentHeight = 2.0F * dropdownHeight +
                                                (themeDropdownOpen ? themeMenuHeight : 0.0F) +
                                                (localeDropdownOpen ? localeMenuHeight : 0.0F);
            const float scaledScrollContentHeight =
                scrollTextHeight * scale + dropdownContentHeight +
                scrollChildCount * theme.componentSpacing * 0.45F;
            scrollOffset = std::clamp(scrollOffset, 0.0F,
                                      std::max(0.0F, scaledScrollContentHeight - scrollHeight));

            renderer.BeginFrame(width, height, activeTheme.canvas);
            ui.BeginFrame(static_cast<float>(mouseX), static_cast<float>(mouseY), mousePressed,
                          static_cast<float>(width), static_cast<float>(height));
            const std::array<std::string_view, availableThemes.size()> themeLabels{
                locale.Text("demo.ui.dropdown_light"),
                locale.Text("demo.ui.dropdown_catppuccin"), locale.Text("demo.ui.dropdown_matrix"),
                locale.Text("demo.ui.dropdown_nightly")};
            const std::array<std::string_view, availableLocales.size()> localeLabels{
                locale.Text("demo.ui.locale_en"), locale.Text("demo.ui.locale_es")};
            ui.BeginRoot(gba::FlexDirection::Column, theme.componentPadding, rootGap,
                         activeTheme.canvas, theme.margin, theme.radius);
            ui.Text(locale.Text("demo.ui.title"), titleSize, 2.2F * theme.textScale, theme.text);
            ui.Text(locale.Text("demo.ui.description"), descriptionSize, 1.0F * theme.textScale,
                    theme.mutedText);

            ui.BeginFlexContainer(gba::FlexDirection::Row, 0.0F, topPanelSize,
                                  theme.componentSpacing * 0.75F, 0.0F, {0, 0, 0, 0}, 0.0F);
            gba::components::BeginCard(ui, rootContentWidth * 0.48F, topPanelSize, theme);
            ui.BeginFlexContainer(gba::FlexDirection::Column, 0.0F, 0.0F,
                                  theme.componentSpacing * 0.4F, 0.0F, {0, 0, 0, 0}, 0.0F, 1.0F);
            gba::components::SectionLabel(ui, locale.Text("demo.ui.components"), 0.9F * scale,
                                          theme);
            ui.Text(locale.Text("demo.ui.components_intro"), 32.0F * scale, 0.9F * theme.textScale,
                    theme.mutedText);
            if (gba::components::PrimaryButton(ui, locale.Text("demo.ui.primary"), theme))
            {
                statusKey = "demo.ui.primary_clicked";
            }
            if (gba::components::TonalButton(ui, locale.Text("demo.ui.tonal"), theme,
                                             tonalSelected))
            {
                statusKey = tonalSelected ? "demo.ui.tonal_cleared" : "demo.ui.tonal_selected";
                tonalSelected = !tonalSelected;
            }
            ui.EndContainer();
            ui.EndContainer();

            gba::components::BeginCard(ui, 0.0F, topPanelSize, theme, true);
            ui.Image(badge, 116.0F * scale, 116.0F * scale, {0, 8.0F * scale, 0, 0});
            ui.BeginFlexContainer(gba::FlexDirection::Column, 0.0F, 0.0F,
                                  theme.componentSpacing * 0.45F, 0.0F, {0, 0, 0, 0}, 0.0F, 1.0F);
            gba::components::SectionLabel(ui, locale.Text("demo.ui.image_section"), 0.9F * scale,
                                          theme);
            ui.Text(locale.Text("demo.ui.image_intro"), 54.0F * scale, theme.textScale, theme.text);
            ui.Text(locale.Text("demo.ui.wrapped_text"), 54.0F * scale, 0.9F * theme.textScale,
                    theme.mutedText);
            ui.EndContainer();
            ui.EndContainer();
            ui.EndContainer();

            ui.BeginFlexContainer(gba::FlexDirection::Row, 0.0F, lowerPanelHeight, lowerPanelGap,
                                  0.0F, {0, 0, 0, 0}, 0.0F);
            ui.BeginFlexContainer(gba::FlexDirection::Column, leftPanelWidth, 0.0F,
                                  theme.componentSpacing * 0.45F, innerPadding, theme.card,
                                  theme.radius, 0.0F, {}, theme.border, theme.borderWidth);
            gba::components::SectionLabel(ui, locale.Text("demo.ui.scroll_section"), 0.9F * scale,
                                          theme);
            [[maybe_unused]] const float scrollAreaY =
                ui.BeginScrollArea(scrollHeight, scaledScrollContentHeight, scrollOffset);
            ui.Text(locale.Text("demo.ui.scroll_intro"), 42.0F * scale, 0.95F * theme.textScale,
                    theme.text);
            ui.Text(locale.Text("demo.ui.theme_dropdown_intro"), 24.0F * scale,
                    0.9F * theme.textScale, theme.mutedText);
            if (gba::components::Dropdown(ui, themeLabels, selectedThemeOption, themeDropdownOpen,
                                          theme))
            {
                statusKey = "demo.ui.theme_changed";
            }
            if (themeDropdownOpen)
            {
                localeDropdownOpen = false;
            }
            ui.Text(locale.Text("demo.ui.locale_dropdown_intro"), 20.0F * scale,
                    0.9F * theme.textScale, theme.mutedText);
            if (gba::components::Dropdown(ui, localeLabels, selectedLocaleOption,
                                          localeDropdownOpen, theme))
            {
                locale = gba::LoadLocalization(availableLocales[selectedLocaleOption],
                                               GBA_UI_DEMO_LOCALE_DIR);
                window.SetTitle(locale.Text("demo.ui.window_title"));
                statusKey = "demo.ui.locale_changed";
            }
            if (localeDropdownOpen)
            {
                themeDropdownOpen = false;
            }
            ui.Text(locale.Text("demo.ui.scroll_fixed"), 38.0F * scale, 0.9F * theme.textScale,
                    theme.mutedText);
            ui.Text(locale.Text("demo.ui.scroll_flex"), 38.0F * scale, 0.9F * theme.textScale,
                    theme.mutedText);
            ui.Text(locale.Text("demo.ui.scroll_images"), 38.0F * scale, 0.9F * theme.textScale,
                    theme.mutedText);
            ui.Text(locale.Text("demo.ui.scroll_borders"), 38.0F * scale, 0.9F * theme.textScale,
                    theme.mutedText);
            ui.Text(locale.Text("demo.ui.scroll_more"), 38.0F * scale, 0.9F * theme.textScale,
                    theme.mutedText);
            ui.Text(locale.Text("demo.ui.scroll_primary"), 38.0F * scale, 0.9F * theme.textScale,
                    theme.mutedText);
            ui.Text(locale.Text("demo.ui.scroll_input"), 38.0F * scale, 0.9F * theme.textScale,
                    theme.mutedText);
            ui.Text(locale.Text("demo.ui.scroll_theme"), 38.0F * scale, 0.9F * theme.textScale,
                    theme.mutedText);
            ui.Text(locale.Text("demo.ui.scroll_margins"), 38.0F * scale, 0.9F * theme.textScale,
                    theme.mutedText);
            ui.EndContainer();
            ui.EndContainer();

            ui.BeginFlexContainer(gba::FlexDirection::Column, 0.0F, 0.0F,
                                  theme.componentSpacing * 0.4F, innerPadding, theme.card,
                                  theme.radius, 0.0F, {}, theme.border, theme.borderWidth);
            gba::components::SectionLabel(ui, locale.Text("demo.ui.layout_section"), 0.9F * scale,
                                          theme);
            ui.Text(locale.Text("demo.ui.fixed_intro"), 28.0F * scale, 0.9F * theme.textScale,
                    theme.mutedText);
            const float fixedContainerWidth =
                std::max(0.0F, rightPanelWidth - 2.0F * (innerPadding + theme.borderWidth));
            const float fixedPadding = 6.0F * scale;
            const float fixedContentWidth =
                std::max(0.0F, fixedContainerWidth - 2.0F * (fixedPadding + theme.borderWidth));
            ui.BeginContainer(0.0F, 0.0F, fixedContainerWidth, 92.0F * scale,
                              gba::FlexDirection::Column, 4.0F * scale, fixedPadding, theme.panel,
                              theme.radius * 0.6F, {}, theme.border, theme.borderWidth);
            ui.Text(locale.Text("demo.ui.fixed_container"), 24.0F * scale, 0.85F * theme.textScale,
                    theme.accent);
            if (ui.Button(locale.Text("demo.ui.direct_button"), fixedContentWidth,
                          theme.controlHeight, theme.cardSelected, theme.text,
                          {0, 0, 3.0F * scale, 0}))
            {
                statusKey = "demo.ui.direct_clicked";
            }
            ui.EndContainer();

            ui.BeginFlexContainer(gba::FlexDirection::Row, 0.0F, 38.0F * scale,
                                  theme.componentSpacing * 0.4F, 0.0F, {0, 0, 0, 0}, 0.0F);
            if (ui.FlexButton(locale.Text("demo.ui.flex_basis"), 100.0F * scale, 34.0F * scale,
                              0.0F, theme.cardSelected, theme.text, {0, 4.0F * scale, 0, 0}))
            {
                statusKey = "demo.ui.flex_clicked";
            }
            if (ui.FlexButton(locale.Text("demo.ui.flex_grow"), 76.0F * scale, 34.0F * scale, 1.0F,
                              theme.accent, theme.accentText))
            {
                statusKey = "demo.ui.flex_clicked";
            }
            ui.EndContainer();

            ui.Text(locale.Text(statusKey), 26.0F * scale, 0.85F * theme.textScale,
                    theme.mutedText);
            ui.EndContainer();
            ui.EndContainer();
            renderer.EndFrame();
            window.SwapBuffers();
            window.PollEvents();
        }
    }
    catch (const std::exception& error)
    {
        GBA_LOG_ERROR("UI demo failed: %s", error.what());
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
