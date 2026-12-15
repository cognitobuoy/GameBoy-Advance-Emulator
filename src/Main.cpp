#include "Config.hpp"
#include "EmulatorApp.hpp"
#include "Localization.hpp"
#include "Logger.hpp"
#include "SingleInstance.hpp"

#include <cstdlib>
#include <utility>

[[nodiscard]] int RunEmulatorApp(int argc, char** argv)
{
    try
    {
        // Only one copy may run, so two never write the same saves or settings. Opening the app
        // again brings the running copy to the front instead.
        const gba::SingleInstance instance(gba::applicationInstanceName);
        if (!instance.IsPrimary())
        {
            if (instance.ActivatePrimaryWindow())
            {
                GBA_LOG_INFO("The emulator is already running; showing its window");
            }
            else
            {
                GBA_LOG_ERROR("Game Boy Advance Emulator is already running.");
            }
            return EXIT_SUCCESS;
        }
        gba::AppConfig defaults;
        defaults.locale = gba::SystemLanguageFromEnvironment();
        const auto loadedConfig = gba::LoadConfigFromArgs(argc, argv, std::move(defaults));
        const auto locale = gba::LocaleFromArgs(argc, argv).value_or(loadedConfig.settings.locale);
        const auto localization = gba::LoadLocalization(locale, GBA_EMULATOR_LOCALE_DIR);
        GBA_LOG_INFO("Starting game library with locale %s", localization.Language().c_str());
        gba::EmulatorApp app(loadedConfig.settings, loadedConfig.path, localization,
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
