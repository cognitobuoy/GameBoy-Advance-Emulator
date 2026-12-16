#pragma once

#include "Config.hpp"
#include "KeyBindings.hpp"
#include "Localization.hpp"
#include "PageAction.hpp"
#include "UI/Focus.hpp"
#include "UI/TextEdit.hpp"
#include "UI/UI.hpp"

#include <optional>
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
    // The GBA button waiting for a key press; the app routes the next key here.
    std::optional<GbaButton> rebinding;
    float scrollOffset{0.0F};
    // Measured on the previous frame so the scroll area fits whatever the sections need.
    float contentHeight{2000.0F};
    // The control the keyboard or a controller has highlighted.
    FocusNavigation focus;
    // Shown in the footer while a controller is connected, naming its buttons for this page.
    memory::String controllerHint;
};

[[nodiscard]] PageAction DrawSettingsPage(UI& ui, Localization& strings, AppConfig& config,
                                          const memory::String& configPath,
                                          const memory::String& localeDirectory,
                                          std::string_view appVersion, float scale,
                                          const UITheme& theme, SettingsState& state);
} // namespace gba::pages
