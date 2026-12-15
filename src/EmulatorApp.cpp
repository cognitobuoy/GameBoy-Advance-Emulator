#include "EmulatorApp.hpp"

#include "BuildInfo.hpp"
#include "Components/TitleBar.hpp"
#include "Logger.hpp"
#include "MemoryArena.hpp"
#include "pages/LibraryPage.hpp"
#include "pages/SettingsPage.hpp"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <utility>

namespace gba
{
EmulatorApp::EmulatorApp(AppConfig config, memory::String configPath, Localization localization,
                         memory::String badgePath, memory::String localeDirectory)
    : window_(static_cast<int>(config.uiTheme.baseWindowWidth),
              static_cast<int>(config.uiTheme.baseWindowHeight), localization.Text("window.title"),
              WindowDecoration::Themed),
      renderer_(), config_(std::move(config)), ui_(renderer_, config_.uiTheme),
      localization_(std::move(localization)), emulator_(), configPath_(std::move(configPath)),
      localeDirectory_(std::move(localeDirectory)), badge_(renderer_.LoadImage(badgePath))
{
    if (!config_.verticalSync)
    {
        window_.SetVerticalSync(false);
    }
    games_ = pages::ScanROMDirectory(config_.romDirectory);
    window_.SetKeyCallback([this](KeyCode key, KeyAction action) { OnKey(key, action); });
    window_.SetTextCallback([this](char32_t codepoint) { OnText(codepoint); });
    window_.SetScrollCallback([this](double yOffset) { OnScroll(yOffset); });
}

void EmulatorApp::OnScroll(double yOffset)
{
    if (page_ == Page::Library)
    {
        libraryScrollOffset_ = std::max(0.0F, libraryScrollOffset_ - static_cast<float>(yOffset) *
                                                                         activeScrollWheelStep_);
    }
}

void EmulatorApp::OnKey(KeyCode key, KeyAction action)
{
    if (page_ == Page::Settings && editingPathField_ != pages::SettingsPathField::None)
    {
        if (action != KeyAction::Press && action != KeyAction::Repeat)
        {
            return;
        }
        if (key == KeyCode::Enter)
        {
            CommitPathEdit();
            return;
        }
        if (key == KeyCode::Escape)
        {
            editingPathField_ = pages::SettingsPathField::None;
            pathEditBuffer_.clear();
            return;
        }
        if (key == KeyCode::Backspace && !pathEditBuffer_.empty())
        {
            do
            {
                pathEditBuffer_.pop_back();
            } while (!pathEditBuffer_.empty() &&
                     (static_cast<unsigned char>(pathEditBuffer_.back()) & 0xC0U) == 0x80U);
        }
        return;
    }
    if (page_ == Page::Playing)
    {
        std::uint32_t bit = 0;
        switch (key)
        {
        case KeyCode::Z:
            bit = 1U << 0U;
            break;
        case KeyCode::X:
            bit = 1U << 1U;
            break;
        case KeyCode::Backspace:
            bit = 1U << 2U;
            break;
        case KeyCode::Enter:
            bit = 1U << 3U;
            break;
        case KeyCode::Right:
            bit = 1U << 4U;
            break;
        case KeyCode::Left:
            bit = 1U << 5U;
            break;
        case KeyCode::Up:
            bit = 1U << 6U;
            break;
        case KeyCode::Down:
            bit = 1U << 7U;
            break;
        case KeyCode::A:
            bit = 1U << 9U;
            break;
        case KeyCode::S:
            bit = 1U << 8U;
            break;
        default:
            break;
        }
        if (bit != 0U)
        {
            const auto previousGameKeys = gameKeys_;
            if (action == KeyAction::Release)
            {
                gameKeys_ &= ~bit;
            }
            else
            {
                gameKeys_ |= bit;
            }
            if (gameKeys_ != previousGameKeys)
            {
                emulator_.SetKeys(gameKeys_);
            }
        }
        if (key == KeyCode::Escape && action == KeyAction::Press)
        {
            gameKeys_ = 0;
            emulator_.SetKeys(gameKeys_);
            if (emulator_.Unload())
            {
                audioOutput_.Stop();
                page_ = Page::Library;
            }
        }
        return;
    }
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
    if (key == KeyCode::R)
    {
        games_ = pages::ScanROMDirectory(config_.romDirectory);
        selected_ = 0;
        return;
    }
    if (key == KeyCode::Down || key == KeyCode::Right)
    {
        if (games_.empty())
        {
            return;
        }
        selected_ = (selected_ + 1) % static_cast<int>(games_.size());
        libraryScrollOffset_ =
            std::max(libraryScrollOffset_,
                     static_cast<float>(selected_ / libraryColumns_) * activeLibraryRowStride_);
    }
    else if (key == KeyCode::Up || key == KeyCode::Left)
    {
        if (games_.empty())
        {
            return;
        }
        selected_ =
            (selected_ + static_cast<int>(games_.size()) - 1) % static_cast<int>(games_.size());
        libraryScrollOffset_ =
            std::min(libraryScrollOffset_,
                     static_cast<float>(selected_ / libraryColumns_) * activeLibraryRowStride_);
    }
    else if (key == KeyCode::Enter)
    {
        [[maybe_unused]] const bool started = StartSelectedGame();
    }
    else if (key == KeyCode::Escape)
    {
        window_.Close();
    }
}

void EmulatorApp::OnText(char32_t codepoint)
{
    if (page_ != Page::Settings || editingPathField_ == pages::SettingsPathField::None ||
        pathEditBuffer_.size() >= 4096U || codepoint < 0x20U || codepoint == 0x7FU ||
        (codepoint >= 0xD800U && codepoint <= 0xDFFFU) || codepoint > 0x10FFFFU)
    {
        return;
    }
    if (codepoint <= 0x7FU)
    {
        pathEditBuffer_.push_back(static_cast<char>(codepoint));
    }
    else if (codepoint <= 0x7FFU)
    {
        pathEditBuffer_.push_back(static_cast<char>(0xC0U | (codepoint >> 6U)));
        pathEditBuffer_.push_back(static_cast<char>(0x80U | (codepoint & 0x3FU)));
    }
    else if (codepoint <= 0xFFFFU)
    {
        pathEditBuffer_.push_back(static_cast<char>(0xE0U | (codepoint >> 12U)));
        pathEditBuffer_.push_back(static_cast<char>(0x80U | ((codepoint >> 6U) & 0x3FU)));
        pathEditBuffer_.push_back(static_cast<char>(0x80U | (codepoint & 0x3FU)));
    }
    else
    {
        pathEditBuffer_.push_back(static_cast<char>(0xF0U | (codepoint >> 18U)));
        pathEditBuffer_.push_back(static_cast<char>(0x80U | ((codepoint >> 12U) & 0x3FU)));
        pathEditBuffer_.push_back(static_cast<char>(0x80U | ((codepoint >> 6U) & 0x3FU)));
        pathEditBuffer_.push_back(static_cast<char>(0x80U | (codepoint & 0x3FU)));
    }
}

void EmulatorApp::CommitPathEdit()
{
    if (pathEditBuffer_.empty())
    {
        GBA_LOG_WARNING("Directory settings cannot be empty");
        return;
    }
    try
    {
        auto updatedConfig = config_;
        const bool romDirectory = editingPathField_ == pages::SettingsPathField::RomDirectory;
        if (romDirectory)
        {
            updatedConfig.romDirectory = pathEditBuffer_;
        }
        else
        {
            updatedConfig.saveDataDirectory = pathEditBuffer_;
        }
        std::filesystem::create_directories(pathEditBuffer_);
        SaveConfig(configPath_, updatedConfig);
        config_ = std::move(updatedConfig);
        if (romDirectory)
        {
            games_ = pages::ScanROMDirectory(config_.romDirectory);
            selected_ = 0;
            libraryScrollOffset_ = 0.0F;
        }
        GBA_LOG_INFO("Updated %s directory to %s", romDirectory ? "ROM" : "save data",
                     pathEditBuffer_.c_str());
        editingPathField_ = pages::SettingsPathField::None;
        pathEditBuffer_.clear();
    }
    catch (const std::exception& error)
    {
        GBA_LOG_ERROR("Could not save directory setting: %s", error.what());
    }
}

bool EmulatorApp::StartSelectedGame()
{
    launchRequested_ = false;
    if (games_.empty() || selected_ < 0 || selected_ >= static_cast<int>(games_.size()))
    {
        return false;
    }
    if (!emulator_.Load(games_[static_cast<std::size_t>(selected_)].path,
                        config_.saveDataDirectory))
    {
        return false;
    }
    gameKeys_ = 0U;
    emulator_.SetKeys(gameKeys_);
    GBA_LOG_INFO("Started GBA ROM: %s", games_[static_cast<std::size_t>(selected_)].title.c_str());
    if (gameFrameTexture_ == 0)
    {
        gameFrameTexture_ =
            renderer_.CreateImage(static_cast<int>(emulator_.Width()),
                                  static_cast<int>(emulator_.Height()), emulator_.Pixels().data());
    }
    else
    {
        renderer_.UpdateImage(gameFrameTexture_, static_cast<int>(emulator_.Width()),
                              static_cast<int>(emulator_.Height()), emulator_.Pixels().data());
    }
    page_ = Page::Playing;
    nextEmulatorFrame_ = {};
    return true;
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
    const float viewportScale =
        std::clamp(std::min(static_cast<float>(width) / config_.uiTheme.baseWindowWidth,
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
                                         localeDropdownOpen_, verticalSyncDropdownOpen_,
                                         editingPathField_, pathEditBuffer_, settingsScrollOffset_);
        if (config_.verticalSync != oldVerticalSync)
        {
            window_.SetVerticalSync(config_.verticalSync);
        }
        if (oldLanguage != localization_.Language())
        {
            window_.SetTitle(localization_.Text("window.title"));
        }
    }
    else if (page_ == Page::Playing)
    {
        // Run every frame that has come due since the last draw, so a 60 Hz display does not
        // skip emulated frames (and their audio). After a long stall, such as a window drag,
        // resynchronise instead of fast-forwarding.
        constexpr int maximumFramesPerDraw = 4;
        const auto now = std::chrono::steady_clock::now();
        if (nextEmulatorFrame_.time_since_epoch().count() == 0 ||
            now - nextEmulatorFrame_ > maximumFramesPerDraw * EmulatorCore::frameDuration)
        {
            nextEmulatorFrame_ = now;
        }
        int framesRun = 0;
        while (now >= nextEmulatorFrame_ && framesRun < maximumFramesPerDraw)
        {
            emulator_.RunFrame();
            audioOutput_.Submit(emulator_.AudioSamples());
            nextEmulatorFrame_ += EmulatorCore::frameDuration;
            ++framesRun;
        }
        if (framesRun > 0)
        {
            renderer_.UpdateImage(gameFrameTexture_, static_cast<int>(emulator_.Width()),
                                  static_cast<int>(emulator_.Height()), emulator_.Pixels().data());
        }
        ui_.Text(localization_.Text("screen.playing_footer"), theme.libraryFooterWidth * scale,
                 theme.textScale * scale, theme.mutedText);
        const float availableWidth =
            std::max(0.0F, static_cast<float>(width) - 2.0F * theme.margin);
        const float availableHeight =
            std::max(0.0F, contentHeight - 2.0F * theme.margin - theme.controlHeight * scale);
        const float displayScale =
            std::min(theme.emulatorDisplayScale * scale,
                     std::min(availableWidth / static_cast<float>(emulator_.Width()),
                              availableHeight / static_cast<float>(emulator_.Height())));
        const float imageWidth = static_cast<float>(emulator_.Width()) * displayScale;
        const float imageHeight = static_cast<float>(emulator_.Height()) * displayScale;
        ui_.BeginFlexContainer(FlexDirection::Row, 0.0F,
                               imageHeight + 2.0F * theme.componentPadding, theme.componentSpacing,
                               theme.componentPadding, {0, 0, 0, 0}, 0.0F);
        ui_.Image(gameFrameTexture_, imageWidth, imageHeight);
        ui_.BeginFlexContainer(FlexDirection::Column, 0.0F, imageHeight,
                               theme.componentSpacing * 0.45F, theme.componentPadding * 0.5F,
                               theme.panel, theme.radius, 1.0F, {}, theme.border,
                               theme.borderWidth);
        const float controlLineHeight = 23.0F * scale;
        ui_.Text(localization_.Text("screen.controls_heading"), controlLineHeight,
                 theme.sectionLabelTextScale * theme.textScale * scale, theme.text);
        ui_.Text(localization_.Text("screen.control_move"), controlLineHeight,
                 theme.textScale * scale, theme.mutedText);
        ui_.Text(localization_.Text("screen.control_face"), controlLineHeight,
                 theme.textScale * scale, theme.text);
        ui_.Text(localization_.Text("screen.control_shoulder"), controlLineHeight,
                 theme.textScale * scale, theme.text);
        ui_.Text(localization_.Text("screen.control_start"), controlLineHeight,
                 theme.textScale * scale, theme.text);
        ui_.Text(localization_.Text("screen.control_select"), controlLineHeight,
                 theme.textScale * scale, theme.text);
        ui_.Text(localization_.Text("screen.control_back"), controlLineHeight,
                 theme.textScale * scale, theme.mutedText);
        ui_.EndContainer();
        ui_.EndContainer();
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
        if (launchRequested_)
        {
            [[maybe_unused]] const bool started = StartSelectedGame();
        }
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
