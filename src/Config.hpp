#pragma once

#include "Gamepad.hpp"
#include "KeyBindings.hpp"
#include "UI/UI.hpp"

#include <istream>
#include <string_view>

namespace gba
{
[[nodiscard]] memory::String DefaultSaveDataDirectory();
// Where library screenshots captured from ROMs are cached, beside the default save directory.
[[nodiscard]] memory::String DefaultThumbnailCacheDirectory();

struct AppConfig
{
    UITheme uiTheme{defaultUITheme};
    memory::String locale{"en"};
    memory::String romDirectory{"roms"};
    memory::String saveDataDirectory{DefaultSaveDataDirectory()};
    bool verticalSync{true};
    // Off makes hover, focus, and page transitions instant, for people who prefer less motion.
    bool animations{true};
    // Which keyboard key presses each GBA button.
    KeyBindings controls{};
    // Off ignores every controller.
    bool controllerEnabled{true};
    // On lets the left stick press the D-pad's bindings as well as its own.
    bool stickMovesDpad{true};
    // Which controller picture and button names to show.
    GamepadStyle controllerStyle{GamepadStyle::Automatic};
    // Which controller button presses each GBA button.
    GamepadBindings gamepadControls{};
};

struct LoadedConfig
{
    AppConfig settings;
    memory::String path;
};

[[nodiscard]] AppConfig ParseConfig(std::istream& input, AppConfig base = {});
[[nodiscard]] AppConfig LoadConfig(std::string_view path, AppConfig base = {});
void SaveConfig(std::string_view path, const AppConfig& config);
// Applies a theme's palette and its shape: corner radii, borders, spacing, and hover strength.
void SetColorTheme(UITheme& theme, UIColorTheme colorTheme);
[[nodiscard]] memory::String UserConfigDirectory();
[[nodiscard]] memory::String ResolveConfigFilePath(int argc, const char* const argv[],
                                                   std::string_view configDirectory);
[[nodiscard]] LoadedConfig LoadConfigFromArgs(int argc, const char* const argv[],
                                              std::string_view configDirectory,
                                              AppConfig base = {});
[[nodiscard]] LoadedConfig LoadConfigFromArgs(int argc, const char* const argv[],
                                              AppConfig base = {});
} // namespace gba
