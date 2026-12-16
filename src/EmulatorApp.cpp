#include "EmulatorApp.hpp"

#include "BuildInfo.hpp"
#include "Components/ChoiceDialog.hpp"
#include "Components/KeyCap.hpp"
#include "Components/TitleBar.hpp"
#include "Logger.hpp"
#include "MemoryArena.hpp"
#include "pages/ControllerPage.hpp"
#include "pages/LibraryPage.hpp"
#include "pages/SettingsPage.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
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
constexpr std::uint64_t pauseAnimationId = 0x7061757365646D6EULL;
constexpr std::uint64_t launchPromptAnimationId = 0x6C61756E63684470ULL;

// Moves a menu highlight one step up (-1) or down (+1), wrapping at either end.
[[nodiscard]] std::size_t StepSelection(std::size_t selection, std::size_t count, int step)
{
    return step < 0 ? (selection + count - 1U) % count : (selection + 1U) % count;
}
constexpr KeyCode saveStateKey = KeyCode::F5;
constexpr KeyCode loadStateKey = KeyCode::F8;
constexpr std::chrono::milliseconds playingMessageDuration{2000};
// A held controller direction moves a menu once, then repeats after a pause.
constexpr std::chrono::milliseconds gamepadRepeatDelay{400};
constexpr std::chrono::milliseconds gamepadRepeatInterval{110};

[[nodiscard]] constexpr bool Has(std::uint32_t buttons, GamepadButton button)
{
    return (buttons & GamepadMask(button)) != 0U;
}

// The lowest-numbered button in a set of controller buttons.
// Arrow keys move and adjust the highlighted control, and Enter or Space chooses it.
[[nodiscard]] bool FocusKey(FocusNavigation& focus, KeyCode key, KeyAction action)
{
    switch (key)
    {
    case KeyCode::Up:
        focus.move = -1;
        return true;
    case KeyCode::Down:
        focus.move = 1;
        return true;
    case KeyCode::Left:
        focus.adjust = -1;
        return true;
    case KeyCode::Right:
        focus.adjust = 1;
        return true;
    case KeyCode::Enter:
    case KeyCode::Space:
        if (action == KeyAction::Press)
        {
            focus.activate = true;
        }
        return true;
    default:
        return false;
    }
}

[[nodiscard]] std::optional<GamepadButton> FirstGamepadButton(std::uint32_t buttons)
{
    for (std::size_t index = 0; index < gamepadButtonCount; ++index)
    {
        const auto button = static_cast<GamepadButton>(index);
        if (Has(buttons, button))
        {
            return button;
        }
    }
    return std::nullopt;
}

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
                         memory::String localeDirectory)
    : window_(static_cast<int>(config.uiTheme.baseWindowWidth),
              static_cast<int>(config.uiTheme.baseWindowHeight), localization.Text("window.title"),
              WindowDecoration::Themed),
      renderer_(), appIcons_(renderer_), config_(std::move(config)),
      ui_(renderer_, config_.uiTheme), localization_(std::move(localization)), emulator_(),
      configPath_(std::move(configPath)), localeDirectory_(std::move(localeDirectory)),
      thumbnailCacheDirectory_(DefaultThumbnailCacheDirectory()),
      thumbnails_(ThumbnailWorkerCount())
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
    launchPromptOpen_ = false;
    library_.searchFocused = false;
    settings_.editingPathField = pages::SettingsPathField::None;
    settings_.localeDropdownOpen = false;
    settings_.rebinding.reset();
    pages::StopRebinding(controllerPage_);
    controllerTest_.backHoldProgress = 0.0F;
    ResetButtonHold(controllerTestBackHold_);
    // A page opened with keys or a controller shows its highlight on the first control.
    ResetFocus(settings_.focus);
    ResetFocus(controllerPage_.focus);
    ResetFocus(controllerTest_.focus);
    settings_.focus.visible = navigatingWithKeys_;
    controllerPage_.focus.visible = navigatingWithKeys_;
    controllerTest_.focus.visible = navigatingWithKeys_;
    ui_.Animations().Reset(pageTransitionId, 0.0F);
}

void EmulatorApp::HideFocusOnPointer(float mouseX, float mouseY, bool mouseClicked)
{
    constexpr float threshold = 3.0F;
    const bool moved = std::abs(mouseX - previousMouseX_) > threshold ||
                       std::abs(mouseY - previousMouseY_) > threshold;
    if (moved || mouseClicked)
    {
        previousMouseX_ = mouseX;
        previousMouseY_ = mouseY;
        navigatingWithKeys_ = false;
        settings_.focus.visible = false;
        controllerPage_.focus.visible = false;
        controllerTest_.focus.visible = false;
    }
}

void EmulatorApp::UpdateGamepadHints()
{
    const GamepadState& gamepad = gamepads_.State();
    const bool connected = gamepad.connected && config_.controllerEnabled;
    const GamepadLayout layout = ResolveGamepadLayout(config_.controllerStyle, gamepad.family);
    if (connected == hintsConnected_ && layout == hintsLayout_ &&
        localization_.Language() == hintsLanguage_)
    {
        return;
    }
    hintsConnected_ = connected;
    hintsLayout_ = layout;
    hintsLanguage_ = localization_.Language();
    library_.controllerHint.clear();
    settings_.controllerHint.clear();
    if (!connected)
    {
        return;
    }
    const auto label = [this, layout](GamepadButton button)
    { return memory::String(localization_.Text(GamepadButtonLabelKey(button, layout))); };
    const auto text = [this](const char* key) { return memory::String(localization_.Text(key)); };
    const memory::String separator = "   ";
    const memory::String move = text("hint.dpad") + " " + text("hint.move");
    library_.controllerHint = move + separator + label(GamepadButton::South) + " " +
                              text("hint.play") + separator + label(GamepadButton::LeftShoulder) +
                              "/" + label(GamepadButton::RightShoulder) + " " + text("hint.sort") +
                              separator + label(GamepadButton::West) + " " + text("hint.rescan") +
                              separator + label(GamepadButton::North) + " " + text("hint.settings");
    settings_.controllerHint = move + separator + text("hint.left_right") + " " +
                               text("hint.change") + separator + label(GamepadButton::South) + " " +
                               text("hint.select") + separator + label(GamepadButton::East) + " " +
                               text("hint.back");
}

void EmulatorApp::OnScroll(double yOffset)
{
    const float delta = static_cast<float>(yOffset) * activeScrollWheelStep_;
    if (page_ == Page::Library && !launchPromptOpen_)
    {
        library_.scrollTarget = std::max(0.0F, library_.scrollTarget - delta);
    }
    else if (page_ == Page::Settings)
    {
        settings_.scrollOffset = std::max(0.0F, settings_.scrollOffset - delta);
    }
    else if (page_ == Page::Controller)
    {
        controllerPage_.scrollOffset = std::max(0.0F, controllerPage_.scrollOffset - delta);
    }
    else if (page_ == Page::ControllerTest)
    {
        controllerTest_.scrollOffset = std::max(0.0F, controllerTest_.scrollOffset - delta);
    }
}

void EmulatorApp::OnGameKey(KeyCode key, KeyAction action)
{
    if (key == KeyCode::Escape)
    {
        if (action == KeyAction::Press)
        {
            SetPaused(!paused_);
        }
        return;
    }
    // F5 and F8 save and load the checkpoint, unless the player has bound them to a button.
    if ((key == saveStateKey || key == loadStateKey) && ButtonsForKey(config_.controls, key) == 0U)
    {
        if (action == KeyAction::Press)
        {
            ApplyPlayingAction(key == saveStateKey ? PlayingAction::SaveState
                                                   : PlayingAction::LoadState);
        }
        return;
    }
    if (paused_)
    {
        if (action == KeyAction::Release)
        {
            return;
        }
        if (key == KeyCode::Up)
        {
            pauseSelection_ = StepSelection(pauseSelection_, pauseItems_.size(), -1);
        }
        else if (key == KeyCode::Down)
        {
            pauseSelection_ = StepSelection(pauseSelection_, pauseItems_.size(), 1);
        }
        else if ((key == KeyCode::Enter || key == KeyCode::Space) && action == KeyAction::Press)
        {
            ApplyPlayingAction(pauseItems_[pauseSelection_].second);
        }
        return;
    }
    const std::uint32_t buttons = ButtonsForKey(config_.controls, key);
    if (buttons == 0U)
    {
        return;
    }
    const auto previousGameKeys = gameKeys_;
    if (action == KeyAction::Release)
    {
        gameKeys_ &= ~buttons;
    }
    else
    {
        gameKeys_ |= buttons;
    }
    if (gameKeys_ != previousGameKeys)
    {
        UpdateEmulatorKeys();
    }
}

void EmulatorApp::UpdateEmulatorKeys()
{
    emulator_.SetKeys(gameKeys_ | gamepadGameKeys_);
}

void EmulatorApp::PollGamepad()
{
    gamepads_.Poll(window_.IsFocused());
    const GamepadState& gamepad = gamepads_.State();
    const std::uint32_t buttons = config_.controllerEnabled ? gamepad.reading.buttons : 0U;
    const std::uint32_t pressed = buttons & ~previousGamepadButtons_;
    previousGamepadButtons_ = buttons;

    if (UpdateGamepadRebinding(buttons, pressed))
    {
        return;
    }
    if (page_ == Page::Playing)
    {
        // The Guide button, or Back and Start together on controllers without one, opens and
        // closes the pause menu.
        const bool backAndStart =
            Has(buttons, GamepadButton::Back) && Has(buttons, GamepadButton::Start) &&
            (Has(pressed, GamepadButton::Back) || Has(pressed, GamepadButton::Start));
        if (Has(pressed, GamepadButton::Guide) || backAndStart)
        {
            SetPaused(!paused_);
            return;
        }
        // A button still held from choosing a menu item reaches the game once it is let go.
        suppressedGamepadButtons_ &= buttons;
        const std::uint32_t gbaButtons =
            paused_ || backAndStart ? 0U
                                    : GbaButtonsForGamepad(config_.gamepadControls,
                                                           buttons & ~suppressedGamepadButtons_,
                                                           config_.stickMovesDpad);
        if (gbaButtons != gamepadGameKeys_)
        {
            gamepadGameKeys_ = gbaButtons;
            UpdateEmulatorKeys();
        }
        if (!paused_)
        {
            gamepadRepeatButton_.reset();
            return;
        }
    }
    else if (gamepadGameKeys_ != 0U)
    {
        gamepadGameKeys_ = 0U;
        UpdateEmulatorKeys();
    }
    // Keyboard rebinding waits for a key; the controller's back or Guide button cancels it.
    if (page_ == Page::Settings && settings_.rebinding.has_value())
    {
        if (Has(pressed, GamepadButton::East) || Has(pressed, GamepadButton::Guide))
        {
            settings_.rebinding.reset();
        }
        return;
    }
    // Menus move with the D-pad or the left stick, so a stick push counts as a D-pad press.
    const std::uint32_t menuButtons = WithStickAsDpad(buttons, true);
    const std::uint32_t heldBefore = WithStickAsDpad(buttons & ~pressed, true);
    NavigateWithGamepad(menuButtons, menuButtons & ~heldBefore);
}

bool EmulatorApp::UpdateGamepadRebinding(std::uint32_t buttons, std::uint32_t pressed)
{
    auto& state = controllerPage_;
    if (page_ != Page::Controller || !state.rebinding.has_value())
    {
        return false;
    }
    // The Guide button cancels, as Escape does on the keyboard.
    if (Has(pressed, GamepadButton::Guide))
    {
        pages::StopRebinding(state);
        return true;
    }
    // The newest press becomes the button held toward binding; letting it go starts over.
    // Buttons already held when the wait began, such as the one that chose the row, never
    // count until pressed again.
    if (const auto button = FirstGamepadButton(pressed); button.has_value())
    {
        state.rebindCandidate = *button;
    }
    if (!state.rebindCandidate.has_value())
    {
        return true;
    }
    const GamepadButton candidate = *state.rebindCandidate;
    const bool held = Has(buttons, candidate);
    const bool bound = UpdateButtonHold(state.rebindHold, Has(pressed, candidate), held,
                                        std::chrono::steady_clock::now());
    if (bound)
    {
        ApplyGamepadBinding(candidate);
    }
    else if (!held && candidate == GamepadButton::East)
    {
        // Tapping the back button cancels; holding it binds it like any other button.
        pages::StopRebinding(state);
    }
    else if (!held)
    {
        state.rebindCandidate.reset();
        ResetButtonHold(state.rebindHold);
    }
    return true;
}

void EmulatorApp::NavigateWithGamepad(std::uint32_t buttons, std::uint32_t pressed)
{
    constexpr std::array<std::pair<GamepadButton, KeyCode>, 4> directions{
        {{GamepadButton::DPadUp, KeyCode::Up},
         {GamepadButton::DPadDown, KeyCode::Down},
         {GamepadButton::DPadLeft, KeyCode::Left},
         {GamepadButton::DPadRight, KeyCode::Right}}};
    const auto now = std::chrono::steady_clock::now();
    if (page_ == Page::ControllerTest)
    {
        // Every press here is a button test, so only a held back button leaves the page.
        const bool leave =
            UpdateButtonHold(controllerTestBackHold_, Has(pressed, GamepadButton::East),
                             Has(buttons, GamepadButton::East), now);
        controllerTest_.backHoldProgress = controllerTestBackHold_.progress;
        if (leave)
        {
            navigatingWithKeys_ = true;
            ShowPage(Page::Controller);
        }
        return;
    }
    for (const auto& [button, key] : directions)
    {
        if (Has(pressed, button))
        {
            gamepadRepeatButton_ = button;
            gamepadRepeatTime_ = now + gamepadRepeatDelay;
            OnKey(key, KeyAction::Press);
        }
        else if (gamepadRepeatButton_ == button && Has(buttons, button) &&
                 now >= gamepadRepeatTime_)
        {
            gamepadRepeatTime_ = now + gamepadRepeatInterval;
            OnKey(key, KeyAction::Repeat);
        }
    }
    if (gamepadRepeatButton_.has_value() && !Has(buttons, *gamepadRepeatButton_))
    {
        gamepadRepeatButton_.reset();
    }

    // South confirms, East goes back, and North opens Settings from the library.
    if (Has(pressed, GamepadButton::South) || (Has(pressed, GamepadButton::Start) && !paused_))
    {
        OnKey(KeyCode::Enter, KeyAction::Press);
        return;
    }
    const bool back = Has(pressed, GamepadButton::East) ||
                      (Has(pressed, GamepadButton::Start) && page_ == Page::Playing);
    if (back)
    {
        // In the library, Escape with nothing to cancel would close the app; a controller
        // never does that.
        const bool libraryHasNothingToCancel = page_ == Page::Library && !launchPromptOpen_ &&
                                               !library_.searchFocused && library_.search.Empty();
        if (!libraryHasNothingToCancel)
        {
            OnKey(KeyCode::Escape, KeyAction::Press);
        }
        return;
    }
    if (page_ != Page::Library || launchPromptOpen_ || library_.searchFocused)
    {
        return;
    }
    if (Has(pressed, GamepadButton::North))
    {
        navigatingWithKeys_ = true;
        ShowPage(Page::Settings);
    }
    else if (Has(pressed, GamepadButton::West))
    {
        ScanLibrary();
    }
    else if (Has(pressed, GamepadButton::LeftShoulder) ||
             Has(pressed, GamepadButton::RightShoulder))
    {
        // The shoulder buttons step through the sort orders, as the toolbar does.
        constexpr int sortCount = 3;
        const int step = Has(pressed, GamepadButton::RightShoulder) ? 1 : sortCount - 1;
        library_.sort = static_cast<RomSort>((static_cast<int>(library_.sort) + step) % sortCount);
        pages::RefreshVisibleGames(library_, roms_);
        library_.scrollToSelection = true;
    }
}

void EmulatorApp::SetPaused(bool paused)
{
    if (paused_ == paused)
    {
        return;
    }
    paused_ = paused;
    pauseSelection_ = 0U;
    gameKeys_ = 0U;
    gamepadGameKeys_ = 0U;
    UpdateEmulatorKeys();
    if (paused)
    {
        audioOutput_.Stop();
        ui_.Animations().Reset(pauseAnimationId, 0.0F);
    }
    else
    {
        // Resume from now instead of catching up on the frames missed while paused.
        nextEmulatorFrame_ = {};
        suppressedGamepadButtons_ = previousGamepadButtons_;
    }
}

void EmulatorApp::QuitGame()
{
    paused_ = false;
    gameKeys_ = 0U;
    gamepadGameKeys_ = 0U;
    UpdateEmulatorKeys();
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

void EmulatorApp::RestartGame()
{
    audioOutput_.Stop();
    paused_ = false;
    if (!StartSelectedGame())
    {
        QuitGame();
    }
}

void EmulatorApp::ApplyPlayingAction(PlayingAction action)
{
    switch (action)
    {
    case PlayingAction::Quit:
        QuitGame();
        break;
    case PlayingAction::TogglePause:
        SetPaused(!paused_);
        break;
    case PlayingAction::ToggleControls:
        showControls_ = !showControls_;
        break;
    case PlayingAction::Resume:
        SetPaused(false);
        break;
    case PlayingAction::Restart:
        RestartGame();
        break;
    case PlayingAction::SaveState:
        SaveCheckpoint();
        break;
    case PlayingAction::LoadState:
        LoadCheckpoint();
        break;
    case PlayingAction::None:
        break;
    }
}

void EmulatorApp::SaveCheckpoint()
{
    if (library_.selected >= roms_.size())
    {
        return;
    }
    const auto statePath = RomStatePath(roms_[library_.selected].path, config_.saveDataDirectory);
    if (emulator_.SaveStateFile(statePath))
    {
        GBA_LOG_INFO("Saved state: %s", statePath.c_str());
        ShowPlayingMessage("play.state_saved");
    }
    else
    {
        GBA_LOG_WARNING("Could not save state: %s", statePath.c_str());
        ShowPlayingMessage("play.state_save_failed");
    }
}

void EmulatorApp::LoadCheckpoint()
{
    if (library_.selected >= roms_.size())
    {
        return;
    }
    const auto statePath = RomStatePath(roms_[library_.selected].path, config_.saveDataDirectory);
    std::error_code error;
    if (!std::filesystem::exists(std::filesystem::path(statePath), error))
    {
        ShowPlayingMessage("play.no_state");
        return;
    }
    if (!emulator_.LoadStateFile(statePath))
    {
        GBA_LOG_WARNING("Could not load state: %s", statePath.c_str());
        ShowPlayingMessage("play.state_load_failed");
        return;
    }
    GBA_LOG_INFO("Loaded state: %s", statePath.c_str());
    // The checkpoint holds the buttons held when it was saved; use the ones held now.
    gameKeys_ = 0U;
    gamepadGameKeys_ = 0U;
    UpdateEmulatorKeys();
    audioOutput_.Stop();
    renderer_.UpdateImage(gameFrameTexture_, static_cast<int>(emulator_.Width()),
                          static_cast<int>(emulator_.Height()), emulator_.Pixels().data());
    SetPaused(false);
    nextEmulatorFrame_ = {};
    ShowPlayingMessage("play.state_loaded");
}

void EmulatorApp::ShowPlayingMessage(const char* messageKey)
{
    playingMessageKey_ = messageKey;
    playingMessageTime_ = std::chrono::steady_clock::now();
}

void EmulatorApp::DrawPlayingMessage(const UITheme& theme, float scale, const Rect& screen)
{
    if (playingMessageKey_ == nullptr)
    {
        return;
    }
    const auto shown = std::chrono::steady_clock::now() - playingMessageTime_;
    if (shown >= playingMessageDuration)
    {
        playingMessageKey_ = nullptr;
        return;
    }
    // Fade out over the last quarter of the time on screen.
    const float remaining = std::chrono::duration<float>(playingMessageDuration - shown).count() /
                            std::chrono::duration<float>(playingMessageDuration).count();
    const float opacity = std::clamp(remaining * 4.0F, 0.0F, 1.0F);
    const Typography type = ui_.Type();
    const auto text = type.Fit(localization_.Text(playingMessageKey_), TextRole::Label,
                               std::max(0.0F, screen.width - 48.0F * scale));
    const float width = type.Width(text, TextRole::Label) + 32.0F * scale;
    const float height = type.Height(TextRole::Label) + 18.0F * scale;
    const float x = screen.x + (screen.width - width) * 0.5F;
    const float y = screen.y + screen.height - height - 16.0F * scale;
    const float previousOpacity = renderer_.Opacity();
    renderer_.SetOpacity(previousOpacity * opacity);
    const float radius = std::min(theme.radius, height * 0.5F);
    renderer_.DrawShadow(x, y + 4.0F * scale, width, height, radius, 12.0F * scale,
                         {0.0F, 0.0F, 0.0F, 0.45F});
    renderer_.DrawRoundedQuad(x, y, width, height, radius, theme.panel);
    renderer_.DrawRoundedOutline(x, y, width, height, radius, std::max(1.0F, theme.borderWidth),
                                 theme.accent);
    type.DrawCentered(renderer_, x + 16.0F * scale, y, height, text, TextRole::Label, theme.text);
    renderer_.SetOpacity(previousOpacity);
}

void EmulatorApp::ApplyKeyBinding(KeyCode key)
{
    if (!settings_.rebinding.has_value())
    {
        return;
    }
    const GbaButton button = *settings_.rebinding;
    settings_.rebinding.reset();
    if (key == KeyCode::Escape || !IsBindableKey(key))
    {
        return;
    }
    try
    {
        auto updatedConfig = config_;
        BindKey(updatedConfig.controls, button, key);
        SaveConfig(configPath_, updatedConfig);
        config_ = std::move(updatedConfig);
        GBA_LOG_INFO("Bound %s to %s", ButtonConfigKey(button).data(), KeyName(key).data());
    }
    catch (const std::exception& error)
    {
        GBA_LOG_ERROR("Could not save controls: %s", error.what());
    }
}

void EmulatorApp::ApplyGamepadBinding(GamepadButton button)
{
    if (!controllerPage_.rebinding.has_value())
    {
        return;
    }
    const GbaButton target = *controllerPage_.rebinding;
    pages::StopRebinding(controllerPage_);
    // The Guide button cancels, as Escape does on the keyboard.
    if (!IsBindableGamepadButton(button))
    {
        return;
    }
    try
    {
        auto updatedConfig = config_;
        BindGamepadButton(updatedConfig.gamepadControls, target, button);
        SaveConfig(configPath_, updatedConfig);
        config_ = std::move(updatedConfig);
        GBA_LOG_INFO("Bound %s to controller %s", GamepadConfigKey(target).data(),
                     GamepadButtonName(button).data());
    }
    catch (const std::exception& error)
    {
        GBA_LOG_ERROR("Could not save controller mapping: %s", error.what());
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
    if (action == KeyAction::Press)
    {
        navigatingWithKeys_ = true;
    }
    if (page_ == Page::Settings && settings_.rebinding.has_value())
    {
        if (action == KeyAction::Press)
        {
            ApplyKeyBinding(key);
        }
        return;
    }
    if (action != KeyAction::Press && action != KeyAction::Repeat)
    {
        return;
    }
    if (page_ == Page::Library && launchPromptOpen_)
    {
        if (key == KeyCode::Up || key == KeyCode::Down)
        {
            launchSelection_ =
                StepSelection(launchSelection_, launchItems_.size(), key == KeyCode::Up ? -1 : 1);
        }
        else if (action == KeyAction::Press && (key == KeyCode::Enter || key == KeyCode::Space))
        {
            ApplyLaunchChoice(launchItems_[launchSelection_].second);
        }
        else if (action == KeyAction::Press && key == KeyCode::Escape)
        {
            ApplyLaunchChoice(LaunchChoice::Cancel);
        }
        return;
    }
    if (OnTextFieldKey(key))
    {
        return;
    }
    if (page_ == Page::ControllerTest)
    {
        if (key == KeyCode::Escape || key == KeyCode::F1 || key == KeyCode::T)
        {
            ShowPage(Page::Controller);
        }
        else
        {
            [[maybe_unused]] const bool handled = FocusKey(controllerTest_.focus, key, action);
        }
        return;
    }
    if (page_ == Page::Controller)
    {
        if (key == KeyCode::Escape && controllerPage_.rebinding.has_value())
        {
            pages::StopRebinding(controllerPage_);
        }
        else if (key == KeyCode::Escape || key == KeyCode::F1)
        {
            ShowPage(Page::Settings);
        }
        else if (key == KeyCode::T && !controllerPage_.rebinding.has_value())
        {
            ShowPage(Page::ControllerTest);
        }
        else if (!controllerPage_.rebinding.has_value())
        {
            [[maybe_unused]] const bool handled = FocusKey(controllerPage_.focus, key, action);
        }
        return;
    }
    if (page_ == Page::Settings)
    {
        if (key == KeyCode::Escape && settings_.localeDropdownOpen)
        {
            settings_.localeDropdownOpen = false;
        }
        else if (key == KeyCode::Escape || key == KeyCode::S || key == KeyCode::F1)
        {
            ShowPage(Page::Library);
        }
        else if (key == KeyCode::C)
        {
            ShowPage(Page::Controller);
        }
        else
        {
            [[maybe_unused]] const bool handled = FocusKey(settings_.focus, key, action);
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
        if (action == KeyAction::Press)
        {
            RequestLaunch();
        }
        break;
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
    gamepadGameKeys_ = 0U;
    UpdateEmulatorKeys();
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
    suppressedGamepadButtons_ = previousGamepadButtons_;
    nextEmulatorFrame_ = {};
    paused_ = false;
    measuredFps_ = 0.0F;
    fpsFrames_ = 0;
    fpsWindowStart_ = std::chrono::steady_clock::now();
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

void EmulatorApp::RunDueFrames()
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
    fpsFrames_ += framesRun;
    const float elapsed = std::chrono::duration<float>(now - fpsWindowStart_).count();
    if (elapsed >= 0.5F)
    {
        measuredFps_ = static_cast<float>(fpsFrames_) / elapsed;
        fpsFrames_ = 0;
        fpsWindowStart_ = now;
    }
}

EmulatorApp::PlayingAction EmulatorApp::DrawPlayingTopBar(const UITheme& theme, float scale)
{
    PlayingAction action = PlayingAction::None;
    const Typography type = ui_.Type();
    const float height = theme.controlHeight;
    const float gap = theme.componentSpacing * 0.5F;
    ui_.BeginFlexContainer(FlexDirection::Row, 0.0F, height, gap, 0.0F, {0, 0, 0, 0}, 0.0F);
    const Rect bar = ui_.ContainerRect();

    const auto backLabel = localization_.Text("play.library");
    const auto controlsLabel = localization_.Text("play.controls");
    const auto pauseLabel = localization_.Text(paused_ ? "play.resume" : "play.pause");
    const float backWidth = type.Width(backLabel, TextRole::Label) + 44.0F * scale;
    const float controlsWidth = type.Width(controlsLabel, TextRole::Label) + 40.0F * scale;
    const float pauseWidth =
        std::max(type.Width(localization_.Text("play.pause"), TextRole::Label),
                 type.Width(localization_.Text("play.resume"), TextRole::Label)) +
        44.0F * scale;
    std::array<char, 32> fpsText{};
    const int fpsLength = std::snprintf(fpsText.data(), fpsText.size(), "%.1f %s",
                                        static_cast<double>(paused_ ? 0.0F : measuredFps_),
                                        localization_.Text("play.fps").data());
    const std::string_view fps(fpsText.data(), static_cast<std::size_t>(std::max(0, fpsLength)));
    const float fpsWidth = type.Width("00.0 FPS", TextRole::Caption) + 8.0F * scale;

    if (ui_.FlexButton(backLabel, backWidth, height, 0.0F, theme.card, theme.text))
    {
        action = PlayingAction::Quit;
    }
    const float titleWidth =
        std::max(0.0F, bar.width - backWidth - controlsWidth - pauseWidth - fpsWidth - 4.0F * gap);
    const Rect title = ui_.Reserve(titleWidth, height);
    if (library_.selected < roms_.size())
    {
        const auto& rom = roms_[library_.selected];
        const auto name = type.Fit(rom.displayName, TextRole::Title, title.width * 0.7F);
        type.DrawCentered(renderer_, title.x + 6.0F * scale, title.y, title.height, name,
                          TextRole::Title, theme.text);
        memory::String details;
        if (rom.header.gameCode.size() == 4U)
        {
            details = "AGB-" + rom.header.gameCode;
        }
        if (const auto region = RegionKey(rom.header.gameCode); !region.empty())
        {
            details +=
                (details.empty() ? "" : "  /  ") + memory::String(localization_.Text(region));
        }
        const float detailsX =
            title.x + 6.0F * scale + type.Width(name, TextRole::Title) + 14.0F * scale;
        type.DrawCentered(
            renderer_, detailsX, title.y, title.height,
            type.Fit(details, TextRole::Caption, std::max(0.0F, title.x + title.width - detailsX)),
            TextRole::Caption, theme.text);
    }
    const Rect fpsRect = ui_.Reserve(fpsWidth, height);
    type.DrawCentered(renderer_, fpsRect.x + fpsRect.width - type.Width(fps, TextRole::Caption),
                      fpsRect.y, fpsRect.height, fps, TextRole::Caption, theme.text);
    if (ui_.FlexButton(controlsLabel, controlsWidth, height, 0.0F,
                       showControls_ ? theme.cardSelected : theme.card, theme.text))
    {
        action = PlayingAction::ToggleControls;
    }
    if (ui_.FlexButton(pauseLabel, pauseWidth, height, 0.0F, theme.accent, theme.accentText))
    {
        action = PlayingAction::TogglePause;
    }
    ui_.EndContainer();
    return action;
}

void EmulatorApp::DrawControlsPanel(const UITheme& theme, float scale, float width, float height)
{
    const Typography type = ui_.Type();
    const float padding = 16.0F * scale;
    const float gap = 5.0F * scale;
    ui_.BeginFlexContainer(FlexDirection::Column, width, height, gap, padding, {0, 0, 0, 0},
                           theme.radius);
    const Rect panel = ui_.LastRect();
    renderer_.DrawGradient(panel.x, panel.y, panel.width, panel.height, theme.radius,
                           animation::Lerp(theme.card, theme.accent, 0.10F), theme.card);
    renderer_.DrawRoundedOutline(panel.x, panel.y, panel.width, panel.height, theme.radius,
                                 std::max(1.0F, theme.borderWidth), theme.border);

    struct Group
    {
        const char* label;
        std::array<GbaButton, 4> buttons;
        std::size_t count;
    };
    constexpr std::array<Group, 3> groups{
        {{"play.group_dpad",
          {GbaButton::Up, GbaButton::Down, GbaButton::Left, GbaButton::Right},
          4},
         {"play.group_buttons", {GbaButton::A, GbaButton::B, GbaButton::L, GbaButton::R}, 4},
         {"play.group_system",
          {GbaButton::Start, GbaButton::Select, GbaButton::A, GbaButton::A},
          2}}};
    const float groupMargin = 8.0F * scale;
    const float titleHeight = type.LineHeight(TextRole::Title);
    const float captionHeight = type.Height(TextRole::Caption);
    // The hints may wrap onto more lines at large text sizes.
    const float hintsWidth = ui_.ContainerRect().width;
    // With a controller connected, each row also shows its controller button.
    const GamepadState& gamepad = gamepads_.State();
    const bool showGamepad = gamepad.connected && config_.controllerEnabled;
    const GamepadLayout layout = ResolveGamepadLayout(config_.controllerStyle, gamepad.family);
    const auto pauseHint = localization_.Text(
        showGamepad
            ? (layout == GamepadLayout::PlayStation ? "play.pause_hint_ps" : "play.pause_hint_xbox")
            : "play.pause_hint");
    const float hintsHeight =
        ui_.TextBlockHeight(pauseHint, TextRole::Caption, hintsWidth) +
        ui_.TextBlockHeight(localization_.Text("play.state_hint"), TextRole::Caption, hintsWidth) +
        ui_.TextBlockHeight(localization_.Text("play.change_hint"), TextRole::Caption, hintsWidth) +
        2.0F * gap;
    const float fixed = titleHeight +
                        static_cast<float>(groups.size()) * (captionHeight + groupMargin) +
                        hintsHeight + 18.0F * gap;
    const float minimumRowHeight =
        std::max(16.0F * scale, type.Height(TextRole::Body) + 6.0F * scale);
    const float rowHeight =
        std::clamp((ui_.ContainerRect().height - fixed) / 10.0F, minimumRowHeight,
                   std::max(minimumRowHeight, theme.controlHeight * 0.85F));

    ui_.Text(localization_.Text("play.controls"), TextRole::Title, theme.text);
    for (const auto& group : groups)
    {
        ui_.Text(localization_.Text(group.label), TextRole::Caption, theme.text,
                 {groupMargin, 0.0F, 0.0F, 0.0F});
        for (std::size_t index = 0; index < group.count; ++index)
        {
            const GbaButton button = group.buttons[index];
            const Rect row = ui_.Reserve(ui_.ContainerRect().width, rowHeight);
            type.DrawCentered(renderer_, row.x, row.y, row.height,
                              localization_.Text(ButtonLabelKey(button)), TextRole::Body,
                              theme.text);
            const auto keyLabel = KeyName(config_.controls.Key(button));
            const float capWidth = std::min(components::KeyCapWidth(ui_, keyLabel, row.height),
                                            row.width * (showGamepad ? 0.3F : 0.5F));
            const bool pressed = ((gameKeys_ | gamepadGameKeys_) & ButtonMask(button)) != 0U;
            const float highlight = ui_.Animate(
                animation::Hash(ButtonConfigKey(button)) ^ 0x6B6579U, pressed ? 1.0F : 0.0F, 0.0F);
            components::DrawKeyCap(ui_, {row.x + row.width - capWidth, row.y, capWidth, row.height},
                                   keyLabel, highlight);
            if (showGamepad)
            {
                const auto padLabel = localization_.Text(
                    GamepadButtonLabelKey(config_.gamepadControls.Button(button), layout));
                const float padWidth =
                    std::min(components::KeyCapWidth(ui_, padLabel, row.height), row.width * 0.3F);
                components::DrawKeyCap(
                    ui_,
                    {row.x + row.width - capWidth - gap - padWidth, row.y, padWidth, row.height},
                    padLabel, highlight);
            }
        }
    }
    ui_.Spacer(std::max(0.0F, ui_.RemainingSpace() - hintsHeight));
    ui_.Text(pauseHint, TextRole::Caption, theme.text);
    ui_.Text(localization_.Text("play.state_hint"), TextRole::Caption, theme.text);
    ui_.Text(localization_.Text("play.change_hint"), TextRole::Caption, theme.text);
    ui_.EndContainer();
}

EmulatorApp::PlayingAction EmulatorApp::DrawPauseMenu(const Rect& screen)
{
    std::array<std::string_view, pauseItems_.size()> labels{};
    for (std::size_t index = 0U; index < pauseItems_.size(); ++index)
    {
        labels[index] = localization_.Text(pauseItems_[index].first);
    }
    const float reveal = animation::EaseOutCubic(ui_.Animate(pauseAnimationId, 1.0F, 0.0F));
    const auto chosen = components::ChoiceDialog(ui_, screen, localization_.Text("play.paused"),
                                                 localization_.Text("play.pause_menu_hint"), labels,
                                                 pauseSelection_, reveal);
    return chosen.has_value() ? pauseItems_[*chosen].second : PlayingAction::None;
}

void EmulatorApp::RequestLaunch()
{
    library_.launchRequested = false;
    if (library_.visible.empty() || library_.selected >= roms_.size())
    {
        return;
    }
    const std::filesystem::path statePath(
        RomStatePath(roms_[library_.selected].path, config_.saveDataDirectory));
    std::error_code error;
    if (!std::filesystem::exists(statePath, error))
    {
        [[maybe_unused]] const bool started = StartSelectedGame();
        return;
    }
    launchPromptOpen_ = true;
    launchSelection_ = 0U;
    ui_.Animations().Reset(launchPromptAnimationId, 0.0F);
}

void EmulatorApp::ApplyLaunchChoice(LaunchChoice choice)
{
    launchPromptOpen_ = false;
    switch (choice)
    {
    case LaunchChoice::ResumeState:
        if (StartSelectedGame())
        {
            LoadCheckpoint();
        }
        break;
    case LaunchChoice::StartFresh:
    {
        [[maybe_unused]] const bool started = StartSelectedGame();
        break;
    }
    case LaunchChoice::Cancel:
        break;
    }
}

void EmulatorApp::DrawLaunchPrompt(const Rect& area)
{
    std::array<std::string_view, launchItems_.size()> labels{};
    for (std::size_t index = 0U; index < launchItems_.size(); ++index)
    {
        labels[index] = localization_.Text(launchItems_[index].first);
    }
    const float reveal = animation::EaseOutCubic(ui_.Animate(launchPromptAnimationId, 1.0F, 0.0F));
    const auto chosen = components::ChoiceDialog(ui_, area, localization_.Text("launch.heading"),
                                                 localization_.Text("launch.hint"), labels,
                                                 launchSelection_, reveal);
    if (chosen.has_value())
    {
        ApplyLaunchChoice(launchItems_[*chosen].second);
    }
}

void EmulatorApp::DrawPlayingPage(const UITheme& theme, float scale)
{
    if (!paused_)
    {
        RunDueFrames();
    }
    PlayingAction action = DrawPlayingTopBar(theme, scale);

    // The screen fills the remaining space at the GBA's aspect ratio, with the controls panel
    // beside it when it is shown and the window is wide enough.
    const float gap = theme.componentSpacing;
    const float availableWidth = ui_.ContainerRect().width;
    const float availableHeight = ui_.RemainingSpace();
    // Larger text needs a wider panel to keep key names readable.
    const float textGrowth = std::max(1.0F, theme.textScale * 0.75F);
    const float panelWidth = showControls_ && availableWidth >= 760.0F * scale
                                 ? std::clamp(availableWidth * 0.26F, 260.0F * scale * textGrowth,
                                              340.0F * scale * textGrowth)
                                 : 0.0F;
    const float screenAreaWidth =
        std::max(0.0F, availableWidth - panelWidth - (panelWidth > 0.0F ? gap : 0.0F));
    const float displayScale =
        std::max(0.0F, std::min(screenAreaWidth / static_cast<float>(emulator_.Width()),
                                availableHeight / static_cast<float>(emulator_.Height())));
    const float imageWidth = static_cast<float>(emulator_.Width()) * displayScale;
    const float imageHeight = static_cast<float>(emulator_.Height()) * displayScale;

    ui_.BeginFlexContainer(FlexDirection::Row, 0.0F, availableHeight, gap, 0.0F, {0, 0, 0, 0},
                           0.0F);
    const Rect screenArea = ui_.Reserve(screenAreaWidth, availableHeight);
    const Rect screen{screenArea.x + (screenArea.width - imageWidth) * 0.5F,
                      screenArea.y + (screenArea.height - imageHeight) * 0.5F, imageWidth,
                      imageHeight};
    const float screenRadius = theme.radius * 0.5F;
    renderer_.DrawShadow(screen.x, screen.y + 8.0F * scale, screen.width, screen.height,
                         screenRadius, 22.0F * scale, {0.0F, 0.0F, 0.0F, 0.45F});
    renderer_.DrawImage(gameFrameTexture_, screen.x, screen.y, screen.width, screen.height,
                        {1.0F, 1.0F, 1.0F, 1.0F}, screenRadius);
    renderer_.DrawRoundedOutline(screen.x, screen.y, screen.width, screen.height, screenRadius,
                                 std::max(1.0F, theme.borderWidth), theme.border);
    if (panelWidth > 0.0F)
    {
        DrawControlsPanel(theme, scale, panelWidth, availableHeight);
    }
    ui_.EndContainer();
    if (paused_)
    {
        const PlayingAction menuAction = DrawPauseMenu(screen);
        if (menuAction != PlayingAction::None)
        {
            action = menuAction;
        }
    }
    DrawPlayingMessage(theme, scale, screen);
    ApplyPlayingAction(action);
}

void EmulatorApp::UpdateAppIcon()
{
    const AppIconColors colors = AppIconColorsFor(config_.uiTheme);
    appIcons_.SetColors(colors);
    if (windowIconColors_ == colors)
    {
        return;
    }
    windowIconColors_ = colors;
    // Sizes for the title bar, taskbar, and window switcher at common display scales.
    constexpr std::array<int, 7> sizes{16, 20, 24, 32, 40, 48, 64};
    std::array<memory::Vector<std::uint8_t>, sizes.size()> pixels;
    std::array<WindowIconImage, sizes.size()> images{};
    for (std::size_t index = 0; index < sizes.size(); ++index)
    {
        pixels[index] = RenderAppIcon(sizes[index], colors);
        images[index] = {sizes[index], sizes[index], pixels[index].data()};
    }
    window_.SetIcon(images);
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
    PollGamepad();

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
    // Only the pointer moving over the focused window hides the highlight, not the mouse moving
    // elsewhere on the screen.
    const bool pointerInWindow = cursorAvailable && mouseX >= 0.0 && mouseY >= 0.0 &&
                                 mouseX < static_cast<double>(width) &&
                                 mouseY < static_cast<double>(height);
    if (pointerInWindow && window_.IsFocused())
    {
        HideFocusOnPointer(static_cast<float>(mouseX), static_cast<float>(mouseY), mouseClicked);
    }
    UpdateGamepadHints();

    UpdateAppIcon();
    renderer_.BeginFrame(width, height, config_.uiTheme.canvas);
    ui_.BeginFrame(static_cast<float>(mouseX), static_cast<float>(mouseY), mousePressed,
                   static_cast<float>(width), static_cast<float>(height), deltaSeconds,
                   config_.animations);
    // Sizes follow the display's pixel density and the chosen text size, never the window's
    // size: a larger window fits more games and wider controls rather than larger ones.
    const UITheme theme = ThemeForDisplay(config_.uiTheme, std::min(scaleX, scaleY));
    const float scale = theme.componentScale;
    activeScrollWheelStep_ = config_.uiTheme.scrollWheelStep * scale;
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
        const GLuint badge =
            appIcons_.Texture(static_cast<int>(components::BadgeSize(theme, titleBarInput)));
        titleBar = components::DrawTitleBar(renderer_, theme, localization_.Text("window.title"),
                                            badge, titleBarInput);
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
    // Every page fills the window below the title bar: no surrounding gap and no card.
    ui_.BeginContainer(0.0F, titleBarHeight + rise, static_cast<float>(width), contentHeight,
                       FlexDirection::Column, theme.componentSpacing, theme.componentPadding,
                       theme.panel, 0.0F);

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
    else if (page_ == Page::Controller)
    {
        action = pages::DrawControllerPage(ui_, localization_, config_, configPath_,
                                           gamepads_.State(), scale, theme, controllerPage_);
    }
    else if (page_ == Page::ControllerTest)
    {
        action = pages::DrawControllerTestPage(ui_, localization_, config_, gamepads_.State(),
                                               scale, theme, controllerTest_);
    }
    else if (page_ == Page::Playing)
    {
        DrawPlayingPage(theme, scale);
    }
    else
    {
        library_.thumbnailsPending = thumbnails_.Pending();
        // While the launch prompt is open, the library is drawn but ignores the pointer.
        const Rect libraryArea = ui_.ContainerRect();
        if (launchPromptOpen_)
        {
            ui_.CapturePointer();
        }
        action =
            pages::DrawLibraryPage(ui_, localization_, theme, scale, appIcons_, roms_, artwork_,
                                   library_, applicationVersion, config_.romDirectory);
        if (launchPromptOpen_)
        {
            ui_.ReleasePointer();
            DrawLaunchPrompt(libraryArea);
        }
        if (library_.rescanRequested)
        {
            library_.rescanRequested = false;
            ScanLibrary();
        }
        if (library_.launchRequested)
        {
            RequestLaunch();
        }
    }
    if (action == PageAction::Settings)
    {
        ShowPage(Page::Settings);
    }
    else if (action == PageAction::Controller)
    {
        ShowPage(Page::Controller);
    }
    else if (action == PageAction::ControllerTest)
    {
        ShowPage(Page::ControllerTest);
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
