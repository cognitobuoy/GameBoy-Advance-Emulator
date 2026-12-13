#pragma once

#include "UI/UI.hpp"

#include <istream>
#include <string>

namespace gba {
struct AppConfig {
  UITheme uiTheme{defaultUITheme};
  std::string locale{"en"};
};

struct LoadedConfig {
  AppConfig settings;
  std::string path;
};

AppConfig ParseConfig(std::istream& input, AppConfig base = {});
AppConfig LoadConfig(const std::string& path, AppConfig base = {});
void SaveConfig(const std::string& path, const AppConfig& config);
void SetColorTheme(UITheme& theme, UIColorTheme colorTheme);
std::string UserConfigDirectory();
std::string ResolveConfigFilePath(int argc, const char* const argv[],
                                  const std::string& configDirectory);
LoadedConfig LoadConfigFromArgs(int argc, const char* const argv[],
                                const std::string& configDirectory, AppConfig base = {});
LoadedConfig LoadConfigFromArgs(int argc, const char* const argv[], AppConfig base = {});
} // namespace gba
