#pragma once

#include "AudioOutput.hpp"
#include "Components/AppIconCache.hpp"
#include "Config.hpp"
#include "EmulatorCore.hpp"
#include "Localization.hpp"
#include "RomLibrary.hpp"
#include "RomThumbnails.hpp"
#include "UI/Renderer2D.hpp"
#include "UI/UI.hpp"
#include "Window.hpp"
#include "pages/LibraryPage.hpp"
#include "pages/PageAction.hpp"
#include "pages/SettingsPage.hpp"

#include <chrono>
#include <optional>
#include <string>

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
        Playing
    };

    void OnKey(KeyCode key, KeyAction action);
    void OnGameKey(KeyCode key, KeyAction action);
    [[nodiscard]] bool OnTextFieldKey(KeyCode key);
    void OnText(char32_t codepoint);
    void OnScroll(double yOffset);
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
        Restart
    };
    [[nodiscard]] PlayingAction DrawPlayingTopBar(const UITheme& theme, float scale);
    void DrawControlsPanel(const UITheme& theme, float scale, float width, float height);
    [[nodiscard]] PlayingAction DrawPauseMenu(const UITheme& theme, float scale,
                                              const Rect& screen);
    void SetPaused(bool paused);
    void ApplyPlayingAction(PlayingAction action);
    void RestartGame();
    void QuitGame();
    // Binds key to the button being rebound on the Settings page and saves the config.
    void ApplyKeyBinding(KeyCode key);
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
    Window window_;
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
    GLuint gameFrameTexture_{0};
    std::uint32_t gameKeys_{0};
    bool paused_{false};
    int pauseSelection_{0};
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
    float activeScrollWheelStep_{48.0F};
    Page page_{Page::Library};
    bool previousMousePressed_{false};
    // Declared last so its worker threads stop before anything else is torn down.
    ThumbnailLoader thumbnails_;
};
} // namespace gba
