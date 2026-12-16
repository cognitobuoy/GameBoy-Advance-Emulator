#pragma once

#include "Config.hpp"
#include "Logger.hpp"
#include "UI/Focus.hpp"
#include "UI/UI.hpp"

#include <cstddef>
#include <exception>
#include <string_view>
#include <utility>

namespace gba::pages
{
// Saves a changed copy of the config and adopts it only once it has been written.
template <typename Change>
void ApplyConfigChange(AppConfig& config, const memory::String& configPath, const char* what,
                       Change&& change)
{
    try
    {
        auto updatedConfig = config;
        change(updatedConfig);
        SaveConfig(configPath, updatedConfig);
        config = std::move(updatedConfig);
    }
    catch (const std::exception& error)
    {
        GBA_LOG_ERROR("Could not save %s: %s", what, error.what());
    }
}

// A section title with an accent bar before it and a rule after it.
void SectionHeader(UI& ui, std::string_view label, float scale, const UITheme& theme);
// The muted label above a setting.
void FieldLabel(UI& ui, std::string_view label, const UITheme& theme);
// A page heading with an accent underline and subtitle, and a back button on the right, which
// is the first control focus visits. Returns true when the back button is clicked or chosen.
[[nodiscard]] bool PageHeader(UI& ui, std::string_view heading, std::string_view subtitle,
                              std::string_view backLabel, float scale, const UITheme& theme,
                              FocusNavigation& focus);
} // namespace gba::pages
