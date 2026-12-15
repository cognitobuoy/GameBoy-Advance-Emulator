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
#include <limits>
#include <optional>
#include <thread>
#include <utility>

namespace gba
{
namespace
{
constexpr std::uint64_t pageTransitionId = 0x7061676554726E73ULL;

[[nodiscard]] unsigned ThumbnailWorkerCount()
{
    // Leave cores for the UI thread and the rest of the system; captures are not urgent.
    const unsigned hardwareThreads = std::max(1U, std::thread::hardware_concurrency());
    return std::clamp(hardwareThreads / 2U, 1U, 3U);
}

[[nodiscard]] std::optional<TextEditKey> ToTextEditKey(KeyCode key)
{
    switch (key)
    {
    case KeyCode::Backspace:
        return TextEditKey::Backspace;
    case KeyCode::Delete:
        return TextEditKey::Delete;
    case KeyCode::Left:
        return TextEditKey::Left;
    case KeyCode::Right:
        return TextEditKey::Right;
    case KeyCode::Home:
        return TextEditKey::Home;
    case KeyCode::End:
        return TextEditKey::End;
    default:
        return std::nullopt;
    }
}
} // namespace

EmulatorApp::EmulatorApp(AppConfig config, memory::String configPath, Localization localization,
                         memory::String badgePath, memory::String localeDirectory)
    : window_(static_cast<int>(config.uiTheme.baseWindowWidth),
              static_cast<int>(config.uiTheme.baseWindowHeight), localization.Text("window.title"),
              WindowDecoration::Themed),
      renderer_(), config_(std::move(config)), ui_(renderer_, config_.uiTheme),
      localization_(std::move(localization)), emulator_(), configPath_(std::move(configPath)),
      localeDirectory_(std::move(localeDirectory)),
      thumbnailCacheDirectory_(DefaultThumbnailCacheDirectory()),
      badge_(renderer_.LoadImage(badgePath)), thumbnails_(ThumbnailWorkerCount())
{
    if (!config_.verticalSync)
    {
        window_.SetVerticalSync(false);
    }
    ScanLibrary();
    window_.SetKeyCallback([this](KeyCode key, KeyAction action) { OnKey(key, action); });
    window_.SetTextCallback([this](char32_t codepoint) { OnText(codepoint); });
    window_.SetScrollCallback([this](double yOffset) { OnScroll(yOffset); });
}

void EmulatorApp::ScanLibrary()
{
    const memory::String selectedPath =
        library_.selected < roms_.size() ? roms_[library_.selected].path : memory::String();
    thumbnails_.Reset();
    for (const auto& artwork : artwork_)
    {
        renderer_.DeleteImage(artwork.texture);
    }
    roms_ = ScanRomDirectory(config_.romDirectory, config_.saveDataDirectory);
    artwork_.assign(roms_.size(), {});
    library_.selected = 0;
    for (std::size_t index = 0; index < roms_.size(); ++index)
    {
        if (roms_[index].path == selectedPath)
        {
            library_.selected = index;
        }
    }
    library_.spotlightGame = std::numeric_limits<std::size_t>::max();
    pages::RefreshVisibleGames(library_, roms_);

    // Queue the games on screen first, then any hidden by the current search.
    memory::Vector<bool> queued(roms_.size(), false);
    const auto enqueue = [this, &queued](std::size_t index)
    {
        if (queued[index])
        {
            return;
        }
        queued[index] = true;
        const auto& rom = roms_[index];
        thumbnails_.Enqueue({index, rom.path,
                             ThumbnailCachePath(thumbnailCacheDirectory_, rom.path, rom.fileSize,
                                                rom.modifiedTime)});
    };
    for (const std::size_t index : library_.visible)
    {
        enqueue(index);
    }
    for (std::size_t index = 0; index < roms_.size(); ++index)
    {
        enqueue(index);
    }
    GBA_LOG_INFO("Found %zu ROM(s) in %s", roms_.size(), config_.romDirectory.c_str());
}

void EmulatorApp::CollectThumbnails()
{
    for (auto& result : thumbnails_.TakeResults())
    {
        if (result.index >= artwork_.size())
        {
            continue;
        }
        auto& artwork = artwork_[result.index];
        if (!result.thumbnail.has_value() || result.thumbnail->pixels.empty())
        {
            artwork.failed = true;
            continue;
        }
        renderer_.DeleteImage(artwork.texture);
        artwork.texture = renderer_.CreateImage(static_cast<int>(result.thumbnail->width),
                                                static_cast<int>(result.thumbnail->height),
                                                result.thumbnail->pixels.data());
    }
}

void EmulatorApp::ShowPage(Page page)
{
    if (page_ == page)
    {
        return;
    }
    page_ = page;
    library_.searchFocused = false;
    settings_.editingPathField = pages::SettingsPathField::None;
    settings_.localeDropdownOpen = false;
    ui_.Animations().Reset(pageTransitionId, 0.0F);
}

void EmulatorApp::OnScroll(double yOffset)
{
    const float delta = static_cast<float>(yOffset) * activeScrollWheelStep_;
    if (page_ == Page::Library)
    {
        library_.scrollTarget = std::max(0.0F, library_.scrollTarget - delta);
    }
    else if (page_ == Page::Settings)
    {
        settings_.scrollOffset = std::max(0.0F, settings_.scrollOffset - delta);
    }
}

void EmulatorApp::OnGameKey(KeyCode key, KeyAction action)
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
            ShowPage(Page::Library);
            // The game may have created its save.
            if (library_.selected < roms_.size())
            {
                auto& rom = roms_[library_.selected];
                rom.hasSave = RomHasSave(rom.path, config_.saveDataDirectory);
            }
        }
    }
}

bool EmulatorApp::OnTextFieldKey(KeyCode key)
{
    const bool searching = page_ == Page::Library && library_.searchFocused;
    const bool editingPath =
        page_ == Page::Settings && settings_.editingPathField != pages::SettingsPathField::None;
    if (!searching && !editingPath)
    {
        return false;
    }
    auto& edit = searching ? library_.search : settings_.pathEdit;
    if (const auto editKey = ToTextEditKey(key); editKey.has_value())
    {
        if (edit.Apply(*editKey) && searching)
        {
            pages::RefreshVisibleGames(library_, roms_);
        }
        return true;
    }
    if (searching)
    {
        if (key == KeyCode::Enter || key == KeyCode::Escape || key == KeyCode::Down ||
            key == KeyCode::Tab)
        {
            library_.searchFocused = false;
        }
        return true;
    }
    if (key == KeyCode::Enter)
    {
        settings_.commitPathRequested = true;
    }
    else if (key == KeyCode::Escape)
    {
        settings_.editingPathField = pages::SettingsPathField::None;
    }
    return true;
}

void EmulatorApp::OnKey(KeyCode key, KeyAction action)
{
    if (page_ == Page::Playing)
    {
        OnGameKey(key, action);
        return;
    }
    if (action != KeyAction::Press && action != KeyAction::Repeat)
    {
        return;
    }
    if (OnTextFieldKey(key))
    {
        return;
    }
    if (page_ == Page::Settings)
    {
        if (key == KeyCode::Escape || key == KeyCode::S || key == KeyCode::F1)
        {
            ShowPage(Page::Library);
        }
        return;
    }
    switch (key)
    {
    case KeyCode::S:
    case KeyCode::F1:
        ShowPage(Page::Settings);
        break;
    case KeyCode::R:
        ScanLibrary();
        break;
    case KeyCode::Right:
        pages::MoveSelection(library_, 1);
        break;
    case KeyCode::Left:
        pages::MoveSelection(library_, -1);
        break;
    case KeyCode::Down:
        pages::MoveSelection(library_, library_.columns);
        break;
    case KeyCode::Up:
        pages::MoveSelection(library_, -library_.columns);
        break;
    case KeyCode::Enter:
    {
        [[maybe_unused]] const bool started = StartSelectedGame();
        break;
    }
    case KeyCode::Tab:
        library_.searchFocused = true;
        break;
    case KeyCode::Escape:
        if (!library_.search.Empty())
        {
            library_.search.Clear();
            pages::RefreshVisibleGames(library_, roms_);
        }
        else
        {
            window_.Close();
        }
        break;
    default:
        break;
    }
}

void EmulatorApp::OnText(char32_t codepoint)
{
    if (page_ == Page::Library)
    {
        if (library_.searchFocused)
        {
            if (library_.search.Insert(codepoint))
            {
                pages::RefreshVisibleGames(library_, roms_);
            }
        }
        else if (codepoint == U'/')
        {
            library_.searchFocused = true;
        }
    }
    else if (page_ == Page::Settings &&
             settings_.editingPathField != pages::SettingsPathField::None)
    {
        [[maybe_unused]] const bool inserted = settings_.pathEdit.Insert(codepoint);
    }
}

void EmulatorApp::CommitPathEdit()
{
    settings_.commitPathRequested = false;
    const auto& path = settings_.pathEdit.Text();
    if (path.empty() || settings_.editingPathField == pages::SettingsPathField::None)
    {
        GBA_LOG_WARNING("Directory settings cannot be empty");
        return;
    }
    try
    {
        auto updatedConfig = config_;
        const bool romDirectory =
            settings_.editingPathField == pages::SettingsPathField::RomDirectory;
        if (romDirectory)
        {
            updatedConfig.romDirectory = path;
        }
        else
        {
            updatedConfig.saveDataDirectory = path;
        }
        std::filesystem::create_directories(std::filesystem::path(path));
        SaveConfig(configPath_, updatedConfig);
        config_ = std::move(updatedConfig);
        GBA_LOG_INFO("Updated %s directory to %s", romDirectory ? "ROM" : "save data",
                     path.c_str());
        settings_.editingPathField = pages::SettingsPathField::None;
        // Either folder changes what the library shows: its games or which have saves.
        ScanLibrary();
    }
    catch (const std::exception& error)
    {
        GBA_LOG_ERROR("Could not save directory setting: %s", error.what());
    }
}

bool EmulatorApp::StartSelectedGame()
{
    library_.launchRequested = false;
    if (library_.visible.empty() || library_.selected >= roms_.size())
    {
        return false;
    }
    const auto& rom = roms_[library_.selected];
    if (!emulator_.Load(rom.path, config_.saveDataDirectory))
    {
        GBA_LOG_ERROR("Could not start GBA ROM: %s", rom.path.c_str());
        return false;
    }
    gameKeys_ = 0U;
    emulator_.SetKeys(gameKeys_);
    GBA_LOG_INFO("Started GBA ROM: %s", rom.displayName.c_str());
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
    ShowPage(Page::Playing);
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

void EmulatorApp::DrawPlayingPage(const UITheme& theme, float scale)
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
    // Fill the remaining space with the screen, keeping its aspect ratio, and center it with
    // the controls panel beside it when the window is wide enough.
    const float padding = theme.componentPadding;
    const float gap = theme.componentSpacing;
    const float availableWidth = std::max(0.0F, ui_.ContainerRect().width - 2.0F * padding);
    const float availableHeight = std::max(0.0F, ui_.RemainingSpace() - 2.0F * padding);
    const float panelWidth = availableWidth >= 900.0F * scale ? 300.0F * scale : 0.0F;
    const float screenWidth =
        std::max(0.0F, availableWidth - panelWidth - (panelWidth > 0.0F ? gap : 0.0F));
    const float displayScale =
        std::max(0.0F, std::min(screenWidth / static_cast<float>(emulator_.Width()),
                                availableHeight / static_cast<float>(emulator_.Height())));
    const float imageWidth = static_cast<float>(emulator_.Width()) * displayScale;
    const float imageHeight = static_cast<float>(emulator_.Height()) * displayScale;
    const float rowWidth = imageWidth + (panelWidth > 0.0F ? gap + panelWidth : 0.0F);
    ui_.Spacer(std::max(0.0F, (availableHeight - imageHeight) * 0.5F));
    ui_.BeginFlexContainer(FlexDirection::Row, 0.0F, imageHeight + 2.0F * padding, gap, padding,
                           {0, 0, 0, 0}, 0.0F);
    ui_.Spacer(std::max(0.0F, (availableWidth - rowWidth) * 0.5F));
    const Rect screen = ui_.Reserve(imageWidth, imageHeight);
    renderer_.DrawShadow(screen.x, screen.y + 8.0F * scale, screen.width, screen.height,
                         theme.radius * 0.5F, 20.0F * scale, {0.0F, 0.0F, 0.0F, 0.45F});
    renderer_.DrawImage(gameFrameTexture_, screen.x, screen.y, screen.width, screen.height,
                        {1.0F, 1.0F, 1.0F, 1.0F}, theme.radius * 0.5F);
    renderer_.DrawRoundedOutline(screen.x, screen.y, screen.width, screen.height,
                                 theme.radius * 0.5F, std::max(1.0F, theme.borderWidth),
                                 theme.border);
    if (panelWidth <= 0.0F)
    {
        ui_.EndContainer();
        return;
    }
    ui_.BeginFlexContainer(FlexDirection::Column, panelWidth, imageHeight,
                           theme.componentSpacing * 0.45F, theme.componentPadding * 0.5F,
                           theme.panel, theme.radius, 0.0F, {}, theme.border, theme.borderWidth);
    if (library_.selected < roms_.size())
    {
        const float titleScale = 1.4F * theme.textScale * scale;
        ui_.Text(roms_[library_.selected].displayName, 18.0F * titleScale, titleScale, theme.text);
    }
    const float controlLineHeight = 23.0F * scale;
    ui_.Text(localization_.Text("screen.controls_heading"), controlLineHeight,
             theme.sectionLabelTextScale * theme.textScale * scale, theme.accent);
    ui_.Text(localization_.Text("screen.control_move"), controlLineHeight, theme.textScale * scale,
             theme.mutedText);
    ui_.Text(localization_.Text("screen.control_face"), controlLineHeight, theme.textScale * scale,
             theme.text);
    ui_.Text(localization_.Text("screen.control_shoulder"), controlLineHeight,
             theme.textScale * scale, theme.text);
    ui_.Text(localization_.Text("screen.control_start"), controlLineHeight, theme.textScale * scale,
             theme.text);
    ui_.Text(localization_.Text("screen.control_select"), controlLineHeight,
             theme.textScale * scale, theme.text);
    ui_.Text(localization_.Text("screen.control_back"), controlLineHeight, theme.textScale * scale,
             theme.mutedText);
    ui_.EndContainer();
    ui_.EndContainer();
}

void EmulatorApp::DrawFrame()
{
    const auto frameStart = std::chrono::steady_clock::now();
    const float deltaSeconds =
        lastDrawTime_.time_since_epoch().count() == 0
            ? 1.0F / 60.0F
            : std::chrono::duration<float>(frameStart - lastDrawTime_).count();
    lastDrawTime_ = frameStart;

    thumbnails_.SetPaused(page_ == Page::Playing);
    CollectThumbnails();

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
                   static_cast<float>(width), static_cast<float>(height), deltaSeconds,
                   config_.animations);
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

    // Pages fade and rise into place when they open.
    const float transition = animation::EaseOutCubic(ui_.Animate(pageTransitionId, 1.0F, 1.0F));
    renderer_.SetOpacity(0.2F + 0.8F * transition);
    const float rise = (1.0F - transition) * 14.0F * scale;
    const float titleBarHeight = titleBar.height;
    const float contentHeight = std::max(0.0F, static_cast<float>(height) - titleBarHeight);
    ui_.BeginContainer(theme.margin, titleBarHeight + theme.margin + rise,
                       std::max(0.0F, static_cast<float>(width) - 2.0F * theme.margin),
                       std::max(0.0F, contentHeight - 2.0F * theme.margin), FlexDirection::Column,
                       theme.componentSpacing, theme.componentPadding, theme.panel, theme.radius);

    PageAction action = PageAction::None;
    if (page_ == Page::Settings)
    {
        const auto oldLanguage = localization_.Language();
        const bool oldVerticalSync = config_.verticalSync;
        action = pages::DrawSettingsPage(ui_, localization_, config_, configPath_, localeDirectory_,
                                         applicationVersion, scale, theme, settings_);
        if (settings_.commitPathRequested)
        {
            CommitPathEdit();
        }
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
        DrawPlayingPage(theme, scale);
    }
    else
    {
        library_.thumbnailsPending = thumbnails_.Pending();
        action = pages::DrawLibraryPage(ui_, localization_, theme, scale, badge_, roms_, artwork_,
                                        library_, applicationVersion, config_.romDirectory);
        if (library_.rescanRequested)
        {
            library_.rescanRequested = false;
            ScanLibrary();
        }
        if (library_.launchRequested)
        {
            [[maybe_unused]] const bool started = StartSelectedGame();
        }
    }
    if (action == PageAction::Settings)
    {
        ShowPage(Page::Settings);
    }
    else if (action == PageAction::Library)
    {
        ShowPage(Page::Library);
    }
    ui_.EndContainer();
    renderer_.SetOpacity(1.0F);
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
