#pragma once

#include "Config.hpp"
#include "Localization.hpp"
#include "PageAction.hpp"
#include "UI/TextEdit.hpp"
#include "UI/UI.hpp"

#include <string_view>

namespace gba::pages
{
enum class SettingsPathField
{
    None,
    RomDirectory,
    SaveDataDirectory
};

struct SettingsState
{
    bool localeDropdownOpen{false};
    SettingsPathField editingPathField{SettingsPathField::None};
    TextEdit pathEdit{4096};
    // Set when the user asks to save the edited path; the app validates and applies it.
    bool commitPathRequested{false};
    float scrollOffset{0.0F};
    // Measured on the previous frame so the scroll area fits whatever the sections need.
    float contentHeight{2000.0F};
};

[[nodiscard]] PageAction DrawSettingsPage(UI& ui, Localization& strings, AppConfig& config,
                                          const memory::String& configPath,
                                          const memory::String& localeDirectory,
                                          std::string_view appVersion, float scale,
                                          const UITheme& theme, SettingsState& state);
} // namespace gba::pages
