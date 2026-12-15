#pragma once

#include "Config.hpp"
#include "Localization.hpp"
#include "PageAction.hpp"
#include "UI/UI.hpp"

#include <string>
#include <string_view>

namespace gba::pages
{
enum class SettingsPathField
{
    None,
    RomDirectory,
    SaveDataDirectory
};

[[nodiscard]] PageAction
DrawSettingsPage(UI& ui, Localization& strings, AppConfig& config, const memory::String& configPath,
                 const memory::String& localeDirectory, std::string_view appVersion, float scale,
                 const UITheme& theme, bool& themeDropdownOpen, bool& localeDropdownOpen,
                 bool& verticalSyncDropdownOpen, SettingsPathField& editingPathField,
                 memory::String& pathEditBuffer, float& settingsScrollOffset);
} // namespace gba::pages
