#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "Config.hpp"

#include <filesystem>
#include <sstream>
#include <stdexcept>
#include <string>

TEST_CASE("Light color theme resolves to the indigo light palette")
{
    std::istringstream config("color_theme = light\n");
    const auto settings = gba::ParseConfig(config);
    REQUIRE(settings.uiTheme.colorTheme == gba::UIColorTheme::Light);
    REQUIRE(settings.uiTheme.accent.r == Catch::Approx(79.0F / 255.0F));
    REQUIRE(settings.uiTheme.accent.g == Catch::Approx(70.0F / 255.0F));
    REQUIRE(settings.uiTheme.accent.b == Catch::Approx(229.0F / 255.0F));
}

TEST_CASE("Legacy Material config selects the replacement light theme")
{
    std::istringstream config("color_theme = material\n");
    const auto settings = gba::ParseConfig(config);
    REQUIRE(settings.uiTheme.colorTheme == gba::UIColorTheme::Light);
}

TEST_CASE("Nightly theme config loads the dark blue palette")
{
    std::istringstream config("color_theme = nightly\n");
    const auto settings = gba::ParseConfig(config);
    REQUIRE(settings.uiTheme.colorTheme == gba::UIColorTheme::Nightly);
    REQUIRE(settings.uiTheme.canvas.r == Catch::Approx(13.0F / 255.0F));
    REQUIRE(settings.uiTheme.canvas.g == Catch::Approx(17.0F / 255.0F));
    REQUIRE(settings.uiTheme.canvas.b == Catch::Approx(27.0F / 255.0F));
}

TEST_CASE("General config selects a palette and locale and ignores retired layout keys")
{
    std::istringstream config("locale=es\ncolor_theme = matrix\ncomponent_scale = 1.25\n"
                              "component_spacing=99\ncomponent_padding=18\nbutton_height=42\n"
                              "save_data_directory = /tmp/gba-saves\n");
    const auto settings = gba::ParseConfig(config);
    REQUIRE(settings.locale == "es");
    REQUIRE(settings.uiTheme.colorTheme == gba::UIColorTheme::Matrix);
    REQUIRE(settings.uiTheme.canvas.g == Catch::Approx(8.0F / 255.0F));
    // Layout comes from the theme now, whatever older files say.
    REQUIRE(settings.uiTheme.componentScale == Catch::Approx(1.0F));
    REQUIRE(settings.uiTheme.controlHeight == Catch::Approx(gba::defaultUITheme.controlHeight));
    REQUIRE(settings.uiTheme.componentSpacing ==
            Catch::Approx(gba::defaultUITheme.componentSpacing));
    REQUIRE(settings.uiTheme.componentPadding ==
            Catch::Approx(gba::defaultUITheme.componentPadding));
    REQUIRE(settings.saveDataDirectory == "/tmp/gba-saves");
}

TEST_CASE("Config path rejects the old UI config option as unknown")
{
    const char* configArgs[] = {"gba-emulator", "--config", "/tmp/custom.conf"};
    REQUIRE(gba::ResolveConfigFilePath(3, configArgs, "/home/example") == "/tmp/custom.conf");
    const char* oldEqualsArgs[] = {"gba-emulator", "--ui-config=/tmp/legacy.conf"};
    gba::memory::String errorMessage;
    try
    {
        static_cast<void>(gba::ResolveConfigFilePath(2, oldEqualsArgs, "/home/example"));
    }
    catch (const std::runtime_error& error)
    {
        errorMessage = error.what();
    }
    REQUIRE(errorMessage == "Unknown argument: --ui-config=/tmp/legacy.conf");
    const char* oldSeparatedArgs[] = {"gba-emulator", "--ui-config", "/tmp/legacy.conf"};
    REQUIRE_THROWS_AS(gba::ResolveConfigFilePath(3, oldSeparatedArgs, "/home/example"),
                      std::runtime_error);
    const char* defaultArgs[] = {"gba-emulator"};
    REQUIRE(std::string_view(gba::ResolveConfigFilePath(1, defaultArgs, "/home/example")) ==
            (std::filesystem::path("/home/example") / "config.conf").string());
}

TEST_CASE("First run writes a default config")
{
    const auto home =
        std::filesystem::temp_directory_path() / "gameboy-advance-emulator-config-test";
    std::filesystem::remove_all(home);
    std::filesystem::create_directories(home);
    const char* args[] = {"gba-emulator"};
    const auto defaults = gba::LoadConfigFromArgs(1, args, home.string());
    REQUIRE(std::string_view(defaults.path) == (home / "config.conf").string());
    REQUIRE(std::filesystem::exists(defaults.path.c_str()));
    REQUIRE(gba::LoadConfig(defaults.path).locale == "en");
    std::filesystem::remove_all(home);
}

TEST_CASE("User configuration directory uses the product display name")
{
    REQUIRE(std::filesystem::path(gba::UserConfigDirectory()).filename() ==
            "GameBoy Advance Emulator");
}

TEST_CASE("Default save data directory uses the platform data folder")
{
    const auto saveDirectory = std::filesystem::path(gba::DefaultSaveDataDirectory());
    REQUIRE(saveDirectory.is_absolute());
    REQUIRE(saveDirectory.filename() == "saves");
}

TEST_CASE("Config settings persist and reload")
{
    const auto path = std::filesystem::temp_directory_path() /
                      "gameboy-advance-emulator-save-test" / "config.conf";
    std::filesystem::remove_all(path.parent_path());
    gba::AppConfig settings;
    settings.locale = "es";
    settings.romDirectory = "/tmp/gba-roms";
    settings.saveDataDirectory = "/tmp/gba-saves";
    gba::SetColorTheme(settings.uiTheme, gba::UIColorTheme::CatppuccinMocha);
    gba::BindKey(settings.controls, gba::GbaButton::A, gba::KeyCode::K);
    gba::SaveConfig(path.string(), settings);
    const auto loaded = gba::LoadConfig(path.string());
    REQUIRE(loaded.locale == "es");
    REQUIRE(loaded.romDirectory == "/tmp/gba-roms");
    REQUIRE(loaded.saveDataDirectory == "/tmp/gba-saves");
    REQUIRE(loaded.uiTheme.colorTheme == gba::UIColorTheme::CatppuccinMocha);
    REQUIRE(loaded.uiTheme.componentSpacing == Catch::Approx(gba::defaultUITheme.componentSpacing));
    REQUIRE(loaded.controls == settings.controls);
    REQUIRE(loaded.controls.Key(gba::GbaButton::A) == gba::KeyCode::K);
    REQUIRE(loaded.uiTheme.canvas.r == Catch::Approx(30.0F / 255.0F));
    std::filesystem::remove_all(path.parent_path());
}

TEST_CASE("Config rejects unknown color themes")
{
    std::istringstream config("color_theme = ocean\n");
    REQUIRE_THROWS_AS(gba::ParseConfig(config), std::runtime_error);
}

TEST_CASE("Config rejects per-surface color overrides")
{
    std::istringstream canvasConfig("canvas = #FFFFFF\n");
    std::istringstream panelConfig("panel = #FFFFFF\n");
    REQUIRE_THROWS_AS(gba::ParseConfig(canvasConfig), std::runtime_error);
    REQUIRE_THROWS_AS(gba::ParseConfig(panelConfig), std::runtime_error);
}

TEST_CASE("Bundled Matrix theme config loads its palette and the shared layout")
{
    const auto settings =
        gba::LoadConfig(gba::memory::String(GBA_SOURCE_DIR) + "/config/matrix.conf");
    REQUIRE(settings.locale == "en");
    REQUIRE(settings.uiTheme.colorTheme == gba::UIColorTheme::Matrix);
    REQUIRE(settings.uiTheme.canvas.g == Catch::Approx(8.0F / 255.0F));
    REQUIRE(settings.uiTheme.borderSelected.g == Catch::Approx(1.0F));
    REQUIRE(settings.uiTheme.radius == Catch::Approx(gba::defaultUITheme.radius));
    REQUIRE(settings.uiTheme.componentSpacing ==
            Catch::Approx(gba::defaultUITheme.componentSpacing));
    REQUIRE(settings.uiTheme.componentPadding ==
            Catch::Approx(gba::defaultUITheme.componentPadding));
}

TEST_CASE("Bundled Catppuccin theme config loads its palette")
{
    const auto settings =
        gba::LoadConfig(gba::memory::String(GBA_SOURCE_DIR) + "/config/catppuccin-mocha.conf");
    REQUIRE(settings.uiTheme.colorTheme == gba::UIColorTheme::CatppuccinMocha);
    REQUIRE(settings.uiTheme.canvas.r == Catch::Approx(30.0F / 255.0F));
    REQUIRE(settings.uiTheme.accent.r == Catch::Approx(166.0F / 255.0F));
}
