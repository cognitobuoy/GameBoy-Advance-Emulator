#pragma once

#include "UI/UI.hpp"

#include <istream>
#include <string_view>

namespace gba
{
struct AppConfig
{
    UITheme uiTheme{defaultUITheme};
    memory::String locale{"en"};
};

struct LoadedConfig
{
    AppConfig settings;
    memory::String path;
};

AppConfig ParseConfig(std::istream& input, AppConfig base = {});
AppConfig LoadConfig(std::string_view path, AppConfig base = {});
void SaveConfig(std::string_view path, const AppConfig& config);
void SetColorTheme(UITheme& theme, UIColorTheme colorTheme);
memory::String UserConfigDirectory();
memory::String ResolveConfigFilePath(int argc, const char* const argv[],
                                  std::string_view configDirectory);
LoadedConfig LoadConfigFromArgs(int argc, const char* const argv[],
                                std::string_view configDirectory, AppConfig base = {});
LoadedConfig LoadConfigFromArgs(int argc, const char* const argv[], AppConfig base = {});
} // namespace gba
