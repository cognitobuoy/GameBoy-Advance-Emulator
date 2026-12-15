#pragma once

#include "AudioOutput.hpp"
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
#include <string>

namespace gba
{
class EmulatorApp
{
  public:
    EmulatorApp(AppConfig config, memory::String configPath, Localization localization,
                memory::String badgePath, memory::String localeDirectory);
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
    void DrawPlayingPage(const UITheme& theme, float scale, float contentHeight, float width);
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
    AppConfig config_;
    UI ui_;
    Localization localization_;
    EmulatorCore emulator_;
    AudioOutput audioOutput_;
    memory::String configPath_;
    memory::String localeDirectory_;
    memory::String thumbnailCacheDirectory_;
    GLuint badge_{0};
    GLuint gameFrameTexture_{0};
    std::uint32_t gameKeys_{0};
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
