#include "Components/AppIconCache.hpp"
#include "Components/Card.hpp"
#include "Components/ControllerDiagram.hpp"
#include "Components/Dropdown.hpp"
#include "Components/PrimaryButton.hpp"
#include "Components/RadioGroup.hpp"
#include "Components/SectionLabel.hpp"
#include "Components/TonalButton.hpp"
#include "Config.hpp"
#include "Localization.hpp"
#include "Logger.hpp"
#include "UI/UI.hpp"
#include "Window.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <string_view>
#include <utility>

[[nodiscard]] int RunUIDemo(int argc, char** argv)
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
        constexpr std::array<gba::UIColorTheme, 5> availableThemes{
            gba::UIColorTheme::Light, gba::UIColorTheme::CatppuccinMocha, gba::UIColorTheme::Matrix,
            gba::UIColorTheme::Nightly, gba::UIColorTheme::Xbox};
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
        // The app icon, redrawn in the colors of whichever theme the demo shows.
        gba::components::AppIconCache appIcons(renderer);
        gba::UI ui(renderer, baseTheme);

        float scrollOffset = 0.0F;
        bool tonalSelected = false;
        bool themeDropdownOpen = false;
        bool localeDropdownOpen = false;
        std::size_t densityOption = 1;
        gba::TextEdit nameEdit(64);
        bool nameFocused = false;
        // Measured after each frame so the scroll area always fits its content.
        float scrollContentHeight = 0.0F;
        auto lastFrame = std::chrono::steady_clock::now();
        const char* statusKey = "demo.ui.button_hint";
        // A language picked in the dropdown is loaded at the start of the next frame. Loading
        // it mid-frame would free the strings that this frame's label arrays still point into.
        bool localeChangeRequested = false;
        window.SetScrollCallback(
            [&scrollOffset](double yOffset)
            { scrollOffset = std::max(0.0F, scrollOffset - static_cast<float>(yOffset) * 48.0F); });
        window.SetTextCallback(
            [&nameEdit, &nameFocused](char32_t codepoint)
            {
                if (nameFocused)
                {
                    [[maybe_unused]] const bool inserted = nameEdit.Insert(codepoint);
                }
            });
        window.SetKeyCallback(
            [&nameEdit, &nameFocused](gba::KeyCode key, gba::KeyAction action)
            {
                if (!nameFocused || action == gba::KeyAction::Release)
                {
                    return;
                }
                const auto apply = [&nameEdit](gba::TextEditKey editKey)
                { [[maybe_unused]] const bool changed = nameEdit.Apply(editKey); };
                if (key == gba::KeyCode::Backspace)
                {
                    apply(gba::TextEditKey::Backspace);
                }
                else if (key == gba::KeyCode::Delete)
                {
                    apply(gba::TextEditKey::Delete);
                }
                else if (key == gba::KeyCode::Left)
                {
                    apply(gba::TextEditKey::Left);
                }
                else if (key == gba::KeyCode::Right)
                {
                    apply(gba::TextEditKey::Right);
                }
                else if (key == gba::KeyCode::Home)
                {
                    apply(gba::TextEditKey::Home);
                }
                else if (key == gba::KeyCode::End)
                {
                    apply(gba::TextEditKey::End);
                }
                else if (key == gba::KeyCode::Enter || key == gba::KeyCode::Escape)
                {
                    nameFocused = false;
                }
            });

        while (!window.ShouldClose())
        {
            if (localeChangeRequested)
            {
                localeChangeRequested = false;
                locale = gba::LoadLocalization(availableLocales[selectedLocaleOption],
                                               GBA_UI_DEMO_LOCALE_DIR);
                window.SetTitle(locale.Text("demo.ui.window_title"));
                statusKey = "demo.ui.locale_changed";
            }
            int width = 0, height = 0;
            window.FramebufferSize(width, height);
            double mouseX = 0.0, mouseY = 0.0;
            const bool cursorAvailable = window.CursorPosition(mouseX, mouseY);
            const bool mousePressed = cursorAvailable && window.LeftMousePressed();
            int logicalWidth = 0, logicalHeight = 0;
            window.WindowSize(logicalWidth, logicalHeight);
            float displayScale = 1.0F;
            if (logicalWidth > 0 && logicalHeight > 0)
            {
                mouseX *= static_cast<double>(width) / static_cast<double>(logicalWidth);
                mouseY *= static_cast<double>(height) / static_cast<double>(logicalHeight);
                displayScale =
                    std::min(static_cast<float>(width) / static_cast<float>(logicalWidth),
                             static_cast<float>(height) / static_cast<float>(logicalHeight));
            }

            // Like the app, size everything for the display, not the window, so resizing the
            // window reflows the demo instead of enlarging it.
            auto theme = baseTheme;
            gba::SetColorTheme(theme, availableThemes[selectedThemeOption]);
            theme = gba::ThemeForDisplay(theme, displayScale);
            const float scale = theme.componentScale;
            ui.SetTheme(theme);
            const auto& activeTheme = ui.Theme();
            appIcons.SetColors(gba::AppIconColorsFor(activeTheme));

            constexpr float topPanelHeight = 216.0F;
            const float topPanelSize = topPanelHeight * scale;
            const float rootGap = theme.componentSpacing * 0.75F;
            const float rootContentWidth = std::max(
                0.0F, static_cast<float>(width) - 2.0F * (theme.margin + theme.componentPadding));
            const float rootContentHeight = std::max(
                0.0F, static_cast<float>(height) - 2.0F * (theme.margin + theme.componentPadding));
            const float titleSize = ui.Type().Height(gba::TextRole::Heading1);
            const float descriptionSize = ui.TextBlockHeight(locale.Text("demo.ui.description"),
                                                             gba::TextRole::Body, rootContentWidth);
            const float lowerPanelHeight =
                std::max(0.0F, rootContentHeight - titleSize - descriptionSize - topPanelSize -
                                   3.0F * rootGap);
            const float lowerPanelGap = theme.componentSpacing * 0.75F;
            const float leftPanelWidth = std::max(0.0F, (rootContentWidth - lowerPanelGap) * 0.52F);
            const float rightPanelWidth =
                std::max(0.0F, rootContentWidth - lowerPanelGap - leftPanelWidth);
            const float innerPadding = theme.componentPadding * 0.45F;
            const float sectionLabelHeight = ui.Type().LineHeight(gba::TextRole::Title);
            const float panelInnerHeight =
                std::max(0.0F, lowerPanelHeight - 2.0F * (innerPadding + theme.borderWidth));
            const float scrollHeight = std::max(0.0F, panelInnerHeight - sectionLabelHeight -
                                                          theme.componentSpacing * 0.45F);
            scrollOffset =
                std::clamp(scrollOffset, 0.0F, std::max(0.0F, scrollContentHeight - scrollHeight));

            renderer.BeginFrame(width, height, activeTheme.canvas);
            const auto now = std::chrono::steady_clock::now();
            const float deltaSeconds = std::chrono::duration<float>(now - lastFrame).count();
            lastFrame = now;
            ui.BeginFrame(static_cast<float>(mouseX), static_cast<float>(mouseY), mousePressed,
                          static_cast<float>(width), static_cast<float>(height), deltaSeconds);
            const std::array<std::string_view, availableThemes.size()> themeLabels{
                locale.Text("demo.ui.dropdown_light"), locale.Text("demo.ui.dropdown_catppuccin"),
                locale.Text("demo.ui.dropdown_matrix"), locale.Text("demo.ui.dropdown_nightly"),
                locale.Text("demo.ui.dropdown_xbox")};
            const std::array<std::string_view, 3> densityLabels{
                locale.Text("demo.ui.density_compact"), locale.Text("demo.ui.density_comfortable"),
                locale.Text("demo.ui.density_spacious")};
            const std::array<std::string_view, availableLocales.size()> localeLabels{
                locale.Text("demo.ui.locale_en"), locale.Text("demo.ui.locale_es")};
            ui.BeginRoot(gba::FlexDirection::Column, theme.componentPadding, rootGap,
                         activeTheme.canvas, theme.margin, theme.radius);
            ui.Text(locale.Text("demo.ui.title"), gba::TextRole::Heading1, theme.text);
            ui.Text(locale.Text("demo.ui.description"), gba::TextRole::Body, theme.mutedText);

            ui.BeginFlexContainer(gba::FlexDirection::Row, 0.0F, topPanelSize,
                                  theme.componentSpacing * 0.75F, 0.0F, {0, 0, 0, 0}, 0.0F);
            gba::components::BeginCard(ui, rootContentWidth * 0.48F, topPanelSize, theme);
            ui.BeginFlexContainer(gba::FlexDirection::Column, 0.0F, 0.0F,
                                  theme.componentSpacing * 0.4F, 0.0F, {0, 0, 0, 0}, 0.0F, 1.0F);
            gba::components::SectionLabel(ui, locale.Text("demo.ui.components"), theme);
            ui.Text(locale.Text("demo.ui.components_intro"), gba::TextRole::Body, theme.mutedText);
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
            const float iconSize = std::round(116.0F * scale);
            ui.Image(appIcons.Texture(static_cast<int>(iconSize)), iconSize, iconSize,
                     {0, 8.0F * scale, 0, 0});
            ui.BeginFlexContainer(gba::FlexDirection::Column, 0.0F, 0.0F,
                                  theme.componentSpacing * 0.45F, 0.0F, {0, 0, 0, 0}, 0.0F, 1.0F);
            gba::components::SectionLabel(ui, locale.Text("demo.ui.image_section"), theme);
            ui.Text(locale.Text("demo.ui.image_intro"), gba::TextRole::Body, theme.text);
            ui.Text(locale.Text("demo.ui.wrapped_text"), gba::TextRole::Body, theme.mutedText);
            ui.EndContainer();
            ui.EndContainer();
            ui.EndContainer();

            ui.BeginFlexContainer(gba::FlexDirection::Row, 0.0F, lowerPanelHeight, lowerPanelGap,
                                  0.0F, {0, 0, 0, 0}, 0.0F);
            ui.BeginFlexContainer(gba::FlexDirection::Column, leftPanelWidth, 0.0F,
                                  theme.componentSpacing * 0.45F, innerPadding, theme.card,
                                  theme.radius, 0.0F, {}, theme.border, theme.borderWidth);
            gba::components::SectionLabel(ui, locale.Text("demo.ui.scroll_section"), theme);
            [[maybe_unused]] const float scrollAreaY =
                ui.BeginScrollArea(scrollHeight, scrollContentHeight, scrollOffset);
            ui.Text(locale.Text("demo.ui.scroll_intro"), gba::TextRole::Body, theme.text);
            // Every text role, from the largest to the smallest.
            constexpr std::array<std::pair<const char*, gba::TextRole>, 6> typeScale{
                {{"demo.ui.type_heading1", gba::TextRole::Heading1},
                 {"demo.ui.type_heading2", gba::TextRole::Heading2},
                 {"demo.ui.type_title", gba::TextRole::Title},
                 {"demo.ui.type_body", gba::TextRole::Body},
                 {"demo.ui.type_label", gba::TextRole::Label},
                 {"demo.ui.type_caption", gba::TextRole::Caption}}};
            for (const auto& [key, role] : typeScale)
            {
                ui.Text(locale.Text(key), role, theme.text);
            }
            ui.Text(locale.Text("demo.ui.theme_dropdown_intro"), gba::TextRole::Label,
                    theme.mutedText);
            if (gba::components::Dropdown(ui, themeLabels, selectedThemeOption, themeDropdownOpen,
                                          theme))
            {
                statusKey = "demo.ui.theme_changed";
            }
            if (themeDropdownOpen)
            {
                localeDropdownOpen = false;
            }
            ui.Text(locale.Text("demo.ui.locale_dropdown_intro"), gba::TextRole::Label,
                    theme.mutedText);
            if (gba::components::Dropdown(ui, localeLabels, selectedLocaleOption,
                                          localeDropdownOpen, theme))
            {
                localeChangeRequested = true;
            }
            if (localeDropdownOpen)
            {
                themeDropdownOpen = false;
            }
            ui.Text(locale.Text("demo.ui.radio_intro"), gba::TextRole::Label, theme.mutedText);
            if (gba::components::RadioGroup(ui, densityLabels, densityOption, theme))
            {
                statusKey = "demo.ui.radio_changed";
            }
            // An animated bar eases to the chosen density.
            const auto bar = ui.Reserve(ui.ContainerRect().width, 8.0F * scale);
            const float fill = ui.Animate(gba::animation::Hash("demo-density-bar"),
                                          (static_cast<float>(densityOption) + 1.0F) / 3.0F, 0.0F);
            renderer.DrawRoundedQuad(bar.x, bar.y, bar.width, bar.height, bar.height * 0.5F,
                                     theme.cardSelected);
            renderer.DrawRoundedQuad(bar.x, bar.y, bar.width * fill, bar.height, bar.height * 0.5F,
                                     theme.accent);
            ui.Text(locale.Text("demo.ui.text_input_intro"), gba::TextRole::Label, theme.mutedText);
            const auto nameEvent =
                ui.TextInput("demo-name", nameEdit, locale.Text("demo.ui.text_input_placeholder"),
                             nameFocused, 0.0F, theme.controlHeight);
            if (nameEvent == gba::TextInputEvent::Focus)
            {
                nameFocused = true;
                statusKey = "demo.ui.text_input_focused";
            }
            else if (nameEvent == gba::TextInputEvent::Blur)
            {
                nameFocused = false;
            }
            // Controller pictures press a different button every half second.
            ui.Text(locale.Text("demo.ui.controller_intro"), gba::TextRole::Label, theme.mutedText);
            {
                const auto step = static_cast<std::size_t>(ui.Time() * 2.0);
                const gba::Rect pictures = ui.Reserve(ui.ContainerRect().width, 170.0F * scale);
                const float half = pictures.width * 0.5F;
                gba::components::ControllerDiagramInput xbox;
                xbox.layout = gba::GamepadLayout::Xbox;
                xbox.reading.buttons =
                    gba::GamepadMask(static_cast<gba::GamepadButton>(step % 18U));
                gba::components::ControllerDiagramInput playStation;
                playStation.layout = gba::GamepadLayout::PlayStation;
                playStation.reading.buttons =
                    gba::GamepadMask(static_cast<gba::GamepadButton>((step + 9U) % 18U));
                playStation.reading.leftX = std::sin(static_cast<float>(ui.Time()));
                playStation.highlighted = gba::GamepadMask(gba::GamepadButton::South);
                gba::components::DrawControllerDiagram(
                    ui, {pictures.x, pictures.y, half, pictures.height}, xbox);
                gba::components::DrawControllerDiagram(
                    ui, {pictures.x + half, pictures.y, half, pictures.height}, playStation);
            }
            ui.Text(locale.Text("demo.ui.scroll_fixed"), gba::TextRole::Caption, theme.text);
            ui.Text(locale.Text("demo.ui.scroll_flex"), gba::TextRole::Caption, theme.text);
            ui.Text(locale.Text("demo.ui.scroll_images"), gba::TextRole::Caption, theme.text);
            ui.Text(locale.Text("demo.ui.scroll_borders"), gba::TextRole::Caption, theme.text);
            ui.Text(locale.Text("demo.ui.scroll_more"), gba::TextRole::Caption, theme.text);
            ui.Text(locale.Text("demo.ui.scroll_primary"), gba::TextRole::Caption, theme.text);
            ui.Text(locale.Text("demo.ui.scroll_input"), gba::TextRole::Caption, theme.text);
            ui.Text(locale.Text("demo.ui.scroll_theme"), gba::TextRole::Caption, theme.text);
            ui.Text(locale.Text("demo.ui.scroll_margins"), gba::TextRole::Caption, theme.text);
            ui.EndContainer();
            scrollContentHeight = ui.LastScrollContentHeight();
            ui.EndContainer();

            ui.BeginFlexContainer(gba::FlexDirection::Column, 0.0F, 0.0F,
                                  theme.componentSpacing * 0.4F, innerPadding, theme.card,
                                  theme.radius, 0.0F, {}, theme.border, theme.borderWidth);
            gba::components::SectionLabel(ui, locale.Text("demo.ui.layout_section"), theme);
            ui.Text(locale.Text("demo.ui.fixed_intro"), gba::TextRole::Body, theme.mutedText);
            const float fixedContainerWidth =
                std::max(0.0F, rightPanelWidth - 2.0F * (innerPadding + theme.borderWidth));
            const float fixedPadding = 6.0F * scale;
            const float fixedContentWidth =
                std::max(0.0F, fixedContainerWidth - 2.0F * (fixedPadding + theme.borderWidth));
            ui.BeginContainer(0.0F, 0.0F, fixedContainerWidth, 92.0F * scale,
                              gba::FlexDirection::Column, 4.0F * scale, fixedPadding, theme.panel,
                              theme.radius * 0.6F, {}, theme.border, theme.borderWidth);
            ui.Text(locale.Text("demo.ui.fixed_container"), gba::TextRole::Label, theme.accent);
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

            ui.Text(locale.Text(statusKey), gba::TextRole::Caption, theme.text);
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
