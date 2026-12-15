#pragma once

#include "AudioOutput.hpp"
#include "Config.hpp"
#include "EmulatorCore.hpp"
#include "Localization.hpp"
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
    void OnKey(KeyCode key, KeyAction action);
    void OnText(char32_t codepoint);
    void OnScroll(double yOffset);
    void DrawFrame();
    [[nodiscard]] bool StartSelectedGame();
    void CommitPathEdit();

    enum class Page
    {
        Library,
        Settings,
        Playing
    };

    memory::Vector<pages::LibraryGame> games_;
    Window window_;
    Renderer2D renderer_;
    AppConfig config_;
    UI ui_;
    Localization localization_;
    EmulatorCore emulator_;
    AudioOutput audioOutput_;
    memory::String configPath_;
    memory::String localeDirectory_;
    GLuint badge_{0};
    GLuint gameFrameTexture_{0};
    std::uint32_t gameKeys_{0};
    // When the next emulated frame is due; frames are paced against this deadline so the
    // emulator keeps the GBA's 59.73 Hz rate regardless of the display's refresh rate.
    std::chrono::steady_clock::time_point nextEmulatorFrame_{};
    int selected_{0};
    bool launchRequested_{false};
    Page page_{Page::Library};
    bool themeDropdownOpen_{false};
    bool localeDropdownOpen_{false};
    bool verticalSyncDropdownOpen_{false};
    pages::SettingsPathField editingPathField_{pages::SettingsPathField::None};
    memory::String pathEditBuffer_;
    float settingsScrollOffset_{0.0F};
    bool previousMousePressed_{false};
    float libraryScrollOffset_{0.0F};
    int libraryColumns_{3};
    float activeLibraryRowStride_{0.0F};
    float activeScrollWheelStep_{0.0F};
    std::chrono::steady_clock::time_point lastMemoryReport_{};
};
} // namespace gba
