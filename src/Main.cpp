#include "Config.hpp"
#include "EmulatorApp.hpp"
#include "Localization.hpp"
#include "Logger.hpp"

#include <cstdlib>
#include <filesystem>
#include <string>
#include <utility>

int RunEmulatorApp(int argc, char** argv)
{
    try
    {
        gba::AppConfig defaults;
        defaults.locale = gba::SystemLanguageFromEnvironment();
        const auto loadedConfig = gba::LoadConfigFromArgs(argc, argv, std::move(defaults));
        const auto locale = gba::LocaleFromArgs(argc, argv).value_or(loadedConfig.settings.locale);
        const auto localization = gba::LoadLocalization(locale, GBA_EMULATOR_LOCALE_DIR);
        GBA_LOG_INFO("Starting game library with locale %s", localization.Language().c_str());
        const auto nativeBadgePath =
            (std::filesystem::path(GBA_EMULATOR_ASSET_DIR) / "gba_badge.ppm").string();
        const gba::memory::String badgePath(nativeBadgePath.begin(), nativeBadgePath.end());
        gba::EmulatorApp app(loadedConfig.settings, loadedConfig.path, localization, badgePath,
                             GBA_EMULATOR_LOCALE_DIR);
        app.Run();
    }
    catch (const std::exception& error)
    {
        GBA_LOG_ERROR("Application startup failed: %s", error.what());
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
