#pragma once

#include "Config.hpp"
#include "Localization.hpp"
#include "UI/Renderer2D.hpp"
#include "UI/UI.hpp"
#include "Window.hpp"
#include "pages/PageAction.hpp"

#include <array>
#include <string>

namespace gba {
class EmulatorApp {
public:
  EmulatorApp(AppConfig config, std::string configPath, Localization localization,
              std::string badgePath, std::string localeDirectory);
  void Run();

private:
  void OnKey(KeyCode key, KeyAction action);
  void OnScroll(double yOffset);
  void DrawFrame();

  enum class Page { Library, Settings };

  static constexpr std::array<const char*, 6> games_{"game.pokemon", "game.zelda",
                                                     "game.metroid", "game.advance_wars",
                                                     "game.kirby",   "game.mario_kart"};
  Window window_;
  Renderer2D renderer_;
  AppConfig config_;
  UI ui_;
  Localization localization_;
  std::string configPath_;
  std::string localeDirectory_;
  GLuint badge_{0};
  int selected_{0};
  bool launchRequested_{false};
  Page page_{Page::Library};
  bool themeDropdownOpen_{false};
  bool localeDropdownOpen_{false};
  float libraryScrollOffset_{0.0F};
  int libraryColumns_{3};
};
} // namespace gba
