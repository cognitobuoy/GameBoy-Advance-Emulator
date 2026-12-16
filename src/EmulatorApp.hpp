#pragma once

#include "AudioOutput.hpp"
#include "Components/AppIconCache.hpp"
#include "Config.hpp"
#include "EmulatorCore.hpp"
#include "GamepadInput.hpp"
#include "Localization.hpp"
#include "RomLibrary.hpp"
#include "RomThumbnails.hpp"
#include "UI/Renderer2D.hpp"
#include "UI/UI.hpp"
#include "Window.hpp"
#include "pages/ControllerPage.hpp"
#include "pages/LibraryPage.hpp"
#include "pages/PageAction.hpp"
#include "pages/SettingsPage.hpp"

#include <array>
#include <chrono>
#include <optional>
#include <string>
#include <utility>

namespace gba
{
class EmulatorApp
{
  public:
    EmulatorApp(AppConfig config, memory::String configPath, Localization localization,
                memory::String localeDirectory);
    EmulatorApp() = delete;
    EmulatorApp(const EmulatorApp&) = delete;
    EmulatorApp& operator=(const EmulatorApp&) = delete;
    void Run();

  private:
    enum class Page
    {
        Library,
        Settings,
        Controller,
        ControllerTest,
        Playing
    };

    void OnKey(KeyCode key, KeyAction action);
    void OnGameKey(KeyCode key, KeyAction action);
    [[nodiscard]] bool OnTextFieldKey(KeyCode key);
    void OnText(char32_t codepoint);
    void OnScroll(double yOffset);
    // Reads the controller and turns its presses into game input, menu navigation, or a new
    // binding on the controller page.
    void PollGamepad();
    // Sends a controller press to the pages as the keyboard key with the same meaning.
    void NavigateWithGamepad(std::uint32_t buttons, std::uint32_t pressed);
    // Gives the emulator the buttons held on the keyboard and the controller.
    void UpdateEmulatorKeys();
    // Names the connected controller's buttons in the page footers.
    void UpdateGamepadHints();
    // Hides the keyboard and controller highlight once the pointer moves or clicks.
    void HideFocusOnPointer(float mouseX, float mouseY, bool mouseClicked);
    void DrawFrame();
    // Matches the title bar, library, and window icons to the current theme.
    void UpdateAppIcon();
    void DrawPlayingPage(const UITheme& theme, float scale);
    // Runs the emulated frames that are due and uploads the latest picture.
    void RunDueFrames();
    // What the user asked for on the playing page, applied once the frame is drawn.
    enum class PlayingAction
    {
        None,
        Quit,
        TogglePause,
        ToggleControls,
        Resume,
        Restart,
        SaveState,
        LoadState
    };
    // The pause menu's items, top to bottom: their label keys and what choosing them does.
    static constexpr std::array<std::pair<const char*, PlayingAction>, 5U> pauseItems_{
        {{"play.resume", PlayingAction::Resume},
         {"play.save_state", PlayingAction::SaveState},
         {"play.load_state", PlayingAction::LoadState},
         {"play.restart", PlayingAction::Restart},
         {"play.quit", PlayingAction::Quit}}};
    // The choices offered when a game with a save state is launched.
    enum class LaunchChoice
    {
        ResumeState,
        StartFresh,
        Cancel
    };
    static constexpr std::array<std::pair<const char*, LaunchChoice>, 3U> launchItems_{
        {{"launch.resume", LaunchChoice::ResumeState},
         {"launch.fresh", LaunchChoice::StartFresh},
         {"launch.cancel", LaunchChoice::Cancel}}};
    [[nodiscard]] PlayingAction DrawPlayingTopBar(const UITheme& theme, float scale);
    void DrawControlsPanel(const UITheme& theme, float scale, float width, float height);
    [[nodiscard]] PlayingAction DrawPauseMenu(const Rect& screen);
    // Starts the selected game, first asking whether to resume its save state when it has one.
    void RequestLaunch();
    void ApplyLaunchChoice(LaunchChoice choice);
    void DrawLaunchPrompt(const Rect& area);
    void SetPaused(bool paused);
    void ApplyPlayingAction(PlayingAction action);
    void RestartGame();
    void QuitGame();
    // Saves or restores the running game's checkpoint and reports the result on screen.
    void SaveCheckpoint();
    void LoadCheckpoint();
    void ShowPlayingMessage(const char* messageKey);
    void DrawPlayingMessage(const UITheme& theme, float scale, const Rect& screen);
    // Binds key to the button being rebound on the Settings page and saves the config.
    void ApplyKeyBinding(KeyCode key);
    // Waits for a controller button held for a second, then binds it to the button being
    // rebound on the controller page. Returns true while a rebinding is waiting.
    [[nodiscard]] bool UpdateGamepadRebinding(std::uint32_t buttons, std::uint32_t pressed);
    // Binds a controller button to the button being rebound on the controller page.
    void ApplyGamepadBinding(GamepadButton button);
    [[nodiscard]] bool StartSelectedGame();
    void CommitPathEdit();
    // Rescans the ROM folder, keeping the selected game when it is still there, and queues
    // screenshots for every game.
    void ScanLibrary();
    // Uploads screenshots finished by the background loader.
    void CollectThumbnails();
    void ShowPage(Page page);

    memory::Vector<RomEntry> roms_;
    memory::Vector<pages::RomArtwork> artwork_;
    pages::LibraryState library_;
    pages::SettingsState settings_;
    pages::ControllerPageState controllerPage_;
    pages::ControllerTestState controllerTest_;
    Window window_;
    // Created after the window: on GLFW platforms the window initializes the joystick API.
    GamepadInput gamepads_;
    Renderer2D renderer_;
    // The app icon in the current theme's colors, for the title bar and the empty library.
    components::AppIconCache appIcons_;
    AppConfig config_;
    UI ui_;
    Localization localization_;
    EmulatorCore emulator_;
    AudioOutput audioOutput_;
    memory::String configPath_;
    memory::String localeDirectory_;
    memory::String thumbnailCacheDirectory_;
    // The colors of the icon last given to the window, so it is only rebuilt on theme changes.
    std::optional<AppIconColors> windowIconColors_;
    // When a held controller direction next repeats its menu move.
    std::chrono::steady_clock::time_point gamepadRepeatTime_{};
    // On the controller test page, the controller's back button must be held to leave, so
    // trying it out does not close the page.
    ButtonHold controllerTestBackHold_{};
    GLuint gameFrameTexture_{0};
    // GBA buttons held on the keyboard and on the controller.
    std::uint32_t gameKeys_{0};
    std::uint32_t gamepadGameKeys_{0};
    // Controller buttons held on the previous frame, to find new presses.
    std::uint32_t previousGamepadButtons_{0};
    // Controller buttons held when a game starts or resumes, ignored until they are let go.
    std::uint32_t suppressedGamepadButtons_{0};
    bool paused_{false};
    std::size_t pauseSelection_{0};
    // Open while asking whether to resume a launched game's save state.
    bool launchPromptOpen_{false};
    std::size_t launchSelection_{0};
    bool showControls_{true};
    // Emulated frames per second, measured over half-second windows.
    float measuredFps_{0.0F};
    int fpsFrames_{0};
    std::chrono::steady_clock::time_point fpsWindowStart_{};
    // When the next emulated frame is due; frames are paced against this deadline so the
    // emulator keeps the GBA's 59.73 Hz rate regardless of the display's refresh rate.
    std::chrono::steady_clock::time_point nextEmulatorFrame_{};
    std::chrono::steady_clock::time_point lastDrawTime_{};
    std::chrono::steady_clock::time_point lastMemoryReport_{};
    // A short confirmation shown over the game, such as "STATE SAVED", and when it appeared.
    const char* playingMessageKey_{nullptr};
    std::chrono::steady_clock::time_point playingMessageTime_{};
    float activeScrollWheelStep_{48.0F};
    // Where the pointer was on the previous frame, to notice when it moves.
    float previousMouseX_{0.0F};
    float previousMouseY_{0.0F};
    Page page_{Page::Library};
    bool previousMousePressed_{false};
    // True after a key or controller press, false after the pointer moves: pages opened by
    // keys start with their highlight showing.
    bool navigatingWithKeys_{false};
    // The controller layout and language the footer hints were written for.
    bool hintsConnected_{false};
    GamepadLayout hintsLayout_{GamepadLayout::Xbox};
    memory::String hintsLanguage_;
    // The held controller direction that repeats menu moves.
    std::optional<GamepadButton> gamepadRepeatButton_;
    // Declared last so its worker threads stop before anything else is torn down.
    ThumbnailLoader thumbnails_;
};
} // namespace gba
