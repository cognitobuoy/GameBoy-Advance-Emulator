#include "EmulatorApp.hpp"

#include "BuildInfo.hpp"
#include "Components/TitleBar.hpp"
#include "Logger.hpp"
#include "MemoryArena.hpp"
#include "pages/LibraryPage.hpp"
#include "pages/SettingsPage.hpp"

#include <algorithm>
#include <chrono>
#include <utility>

namespace gba
{
EmulatorApp::EmulatorApp(AppConfig config, memory::String configPath, Localization localization,
                         memory::String badgePath, memory::String localeDirectory)
    : window_(static_cast<int>(config.uiTheme.baseWindowWidth),
              static_cast<int>(config.uiTheme.baseWindowHeight), localization.Text("window.title"),
              WindowDecoration::Themed),
      renderer_(), config_(std::move(config)), ui_(renderer_, config_.uiTheme),
      localization_(std::move(localization)), configPath_(std::move(configPath)),
      localeDirectory_(std::move(localeDirectory)), badge_(renderer_.LoadImage(badgePath))
{
    if (!config_.verticalSync)
    {
        window_.SetVerticalSync(false);
    }
    for (auto& game : games_)
    {
        memory::String artworkPath = memory::Concatenate(GBA_EMULATOR_ASSET_DIR, "/games/");
        artworkPath.append(game.artworkPath);
        game.artwork = renderer_.LoadImage(artworkPath);
    }
    window_.SetKeyCallback([this](KeyCode key, KeyAction action) { OnKey(key, action); });
    window_.SetScrollCallback([this](double yOffset) { OnScroll(yOffset); });
}

void EmulatorApp::OnScroll(double yOffset)
{
    if (page_ == Page::Library)
    {
        libraryScrollOffset_ =
            std::max(0.0F, libraryScrollOffset_ -
                                static_cast<float>(yOffset) * activeScrollWheelStep_);
    }
}

void EmulatorApp::OnKey(KeyCode key, KeyAction action)
{
    if (action != KeyAction::Press && action != KeyAction::Repeat)
    {
        return;
    }
    if (key == KeyCode::Escape && page_ == Page::Settings)
    {
        page_ = Page::Library;
        return;
    }
    if (key == KeyCode::S || key == KeyCode::F1)
    {
        page_ = page_ == Page::Library ? Page::Settings : Page::Library;
        return;
    }
    if (page_ == Page::Settings)
    {
        return;
    }
    if (key == KeyCode::Down || key == KeyCode::Right)
    {
        selected_ = (selected_ + 1) % static_cast<int>(games_.size());
        libraryScrollOffset_ = std::max(
            libraryScrollOffset_,
            static_cast<float>(selected_ / libraryColumns_) * activeLibraryRowStride_);
    }
    else if (key == KeyCode::Up || key == KeyCode::Left)
    {
        selected_ =
            (selected_ + static_cast<int>(games_.size()) - 1) % static_cast<int>(games_.size());
        libraryScrollOffset_ = std::min(
            libraryScrollOffset_,
            static_cast<float>(selected_ / libraryColumns_) * activeLibraryRowStride_);
    }
    else if (key == KeyCode::Enter)
    {
        launchRequested_ = true;
    }
    else if (key == KeyCode::Escape)
    {
        window_.Close();
    }
}

void EmulatorApp::Run()
{
    while (!window_.ShouldClose())
    {
        DrawFrame();
        window_.PollEvents();
    }
}

void EmulatorApp::DrawFrame()
{
    int width = 0, height = 0;
    window_.FramebufferSize(width, height);
    double mouseX = 0.0, mouseY = 0.0;
    const bool cursorAvailable = window_.CursorPosition(mouseX, mouseY);
    int logicalWidth = 0, logicalHeight = 0;
    window_.WindowSize(logicalWidth, logicalHeight);
    float scaleX = 1.0F;
    float scaleY = 1.0F;
    if (logicalWidth > 0 && logicalHeight > 0 && width > 0 && height > 0)
    {
        scaleX = static_cast<float>(width) / static_cast<float>(logicalWidth);
        scaleY = static_cast<float>(height) / static_cast<float>(logicalHeight);
        mouseX *= static_cast<double>(scaleX);
        mouseY *= static_cast<double>(scaleY);
    }
    const bool mousePressed = cursorAvailable && window_.LeftMousePressed();
    const bool mouseClicked = mousePressed && !previousMousePressed_;
    previousMousePressed_ = mousePressed;

    renderer_.BeginFrame(width, height, config_.uiTheme.canvas);
    ui_.BeginFrame(static_cast<float>(mouseX), static_cast<float>(mouseY), mousePressed,
                   static_cast<float>(width), static_cast<float>(height));
    const float viewportScale = std::clamp(
        std::min(static_cast<float>(width) / config_.uiTheme.baseWindowWidth,
                 static_cast<float>(height) / config_.uiTheme.baseWindowHeight),
        config_.uiTheme.minimumViewportScale, config_.uiTheme.maximumViewportScale);
    const float scale = std::max(config_.uiTheme.minimumComponentScale,
                                 viewportScale * config_.uiTheme.componentScale);
    activeScrollWheelStep_ = config_.uiTheme.scrollWheelStep * scale;
    auto theme = config_.uiTheme;
    theme.componentScale = scale;
    theme.componentSpacing *= viewportScale;
    theme.componentPadding *= viewportScale;
    theme.margin *= viewportScale;
    theme.radius *= viewportScale;
    theme.borderWidth *= viewportScale;
    theme.controlHeight *= scale;
    activeLibraryRowStride_ = theme.libraryCardHeight * scale + theme.componentSpacing;
    ui_.SetTheme(theme);
    components::TitleBarResult titleBar;
    if (window_.HasThemedTitleBar())
    {
        const components::TitleBarInput titleBarInput{
            static_cast<float>(width),
            static_cast<float>(height),
            scaleX,
            scaleY,
            static_cast<float>(mouseX),
            static_cast<float>(mouseY),
            mouseClicked,
            window_.IsMaximized(),
            window_.IsWindows(),
        };
        titleBar = components::DrawTitleBar(renderer_, theme, localization_.Text("window.title"),
                                            badge_, titleBarInput);
        window_.SetResizeCursor(titleBar.resizeEdge);
        switch (titleBar.action)
        {
        case components::TitleBarAction::Minimize:
            window_.Minimize();
            break;
        case components::TitleBarAction::ToggleMaximize:
            window_.ToggleMaximize();
            break;
        case components::TitleBarAction::Close:
            window_.Close();
            break;
        case components::TitleBarAction::Move:
            window_.BeginMove();
            break;
        case components::TitleBarAction::Resize:
            window_.BeginResize(titleBar.resizeEdge);
            break;
        case components::TitleBarAction::None:
            break;
        }
    }
    const float titleBarHeight = titleBar.height;
    const float contentHeight = std::max(0.0F, static_cast<float>(height) - titleBarHeight);
    ui_.BeginContainer(theme.margin, titleBarHeight + theme.margin,
                       std::max(0.0F, static_cast<float>(width) - 2.0F * theme.margin),
                       std::max(0.0F, contentHeight - 2.0F * theme.margin), FlexDirection::Column,
                       theme.componentSpacing, theme.componentPadding, theme.panel, theme.radius);

    PageAction action = PageAction::None;
    if (page_ == Page::Settings)
    {
        const auto oldLanguage = localization_.Language();
        const bool oldVerticalSync = config_.verticalSync;
        action = pages::DrawSettingsPage(ui_, localization_, config_, configPath_, localeDirectory_,
                                         applicationVersion, scale, theme, themeDropdownOpen_,
                                         localeDropdownOpen_, verticalSyncDropdownOpen_);
        if (config_.verticalSync != oldVerticalSync)
        {
            window_.SetVerticalSync(config_.verticalSync);
        }
        if (oldLanguage != localization_.Language())
        {
            window_.SetTitle(localization_.Text("window.title"));
        }
    }
    else
    {
        const float layoutWidth = static_cast<float>(width) / scale;
        libraryColumns_ = layoutWidth < theme.libraryOneColumnBreakpoint
                              ? 1
                              : (layoutWidth < theme.libraryTwoColumnBreakpoint ? 2 : 3);
        action = pages::DrawLibraryPage(ui_, localization_, theme, static_cast<float>(width),
                                        contentHeight, scale, badge_, games_, selected_,
                                        launchRequested_, libraryScrollOffset_, applicationVersion);
    }
    if (action == PageAction::Settings)
    {
        page_ = Page::Settings;
    }
    else if (action == PageAction::Library)
    {
        page_ = Page::Library;
    }
    ui_.EndContainer();
    renderer_.EndFrame();
    window_.SwapBuffers();

    const auto now = std::chrono::steady_clock::now();
    if (now - lastMemoryReport_ >= std::chrono::seconds(10))
    {
        const auto usage = memory::GetUsage();
        GBA_LOG_DEBUG("Memory arena: in use %zu bytes (peak %zu), committed %zu, reserved %zu, "
                      "%zu live allocations",
                      usage.inUseBytes, usage.peakInUseBytes, usage.committedBytes,
                      usage.reservedBytes, usage.liveAllocations);
        lastMemoryReport_ = now;
    }
}
} // namespace gba
