#pragma once

#include "Config.hpp"
#include "Localization.hpp"
#include "PageAction.hpp"
#include "UI/UI.hpp"

#include <string>
#include <string_view>

namespace gba::pages {
PageAction DrawSettingsPage(UI& ui, Localization& strings, AppConfig& config,
                            const std::string& configPath, const std::string& localeDirectory,
                            std::string_view appVersion, float scale, bool& themeDropdownOpen,
                            bool& localeDropdownOpen);
}
