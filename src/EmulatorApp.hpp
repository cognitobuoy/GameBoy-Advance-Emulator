#pragma once

#include "Config.hpp"
#include "Localization.hpp"
#include "UI/Renderer2D.hpp"
#include "UI/UI.hpp"
#include "Window.hpp"
#include "pages/LibraryPage.hpp"
#include "pages/PageAction.hpp"

#include <array>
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
    void OnScroll(double yOffset);
    void DrawFrame();

    enum class Page
    {
        Library,
        Settings
    };

    std::array<pages::LibraryGame, 6> games_{{
        {"game.pokemon", "genre.rpg", "emerald.ppm", 2004},
        {"game.zelda", "genre.adventure", "zelda.ppm", 2002},
        {"game.metroid", "genre.action", "metroid.ppm", 2002},
        {"game.advance_wars", "genre.strategy", "advance_wars.ppm", 2001},
        {"game.kirby", "genre.platform", "kirby.ppm", 2004},
        {"game.mario_kart", "genre.racing", "mario_kart.ppm", 2001},
    }};
    Window window_;
    Renderer2D renderer_;
    AppConfig config_;
    UI ui_;
    Localization localization_;
    memory::String configPath_;
    memory::String localeDirectory_;
    GLuint badge_{0};
    int selected_{0};
    bool launchRequested_{false};
    Page page_{Page::Library};
    bool themeDropdownOpen_{false};
    bool localeDropdownOpen_{false};
    bool verticalSyncDropdownOpen_{false};
    bool previousMousePressed_{false};
    float libraryScrollOffset_{0.0F};
    int libraryColumns_{3};
    float activeLibraryRowStride_{0.0F};
    float activeScrollWheelStep_{0.0F};
    std::chrono::steady_clock::time_point lastMemoryReport_{};
};
} // namespace gba
