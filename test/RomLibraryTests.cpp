#include "RomLibrary.hpp"
#include "RomThumbnails.hpp"

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <thread>

namespace
{
[[nodiscard]] std::array<std::uint8_t, gba::romHeaderSize> MakeHeader(std::string_view title,
                                                                      std::string_view gameCode,
                                                                      std::string_view makerCode,
                                                                      std::uint8_t version)
{
    std::array<std::uint8_t, gba::romHeaderSize> header{};
    for (std::size_t index = 0; index < title.size() && index < 12U; ++index)
    {
        header[0xA0U + index] = static_cast<std::uint8_t>(title[index]);
    }
    for (std::size_t index = 0; index < gameCode.size() && index < 4U; ++index)
    {
        header[0xACU + index] = static_cast<std::uint8_t>(gameCode[index]);
    }
    for (std::size_t index = 0; index < makerCode.size() && index < 2U; ++index)
    {
        header[0xB0U + index] = static_cast<std::uint8_t>(makerCode[index]);
    }
    header[0xB2U] = 0x96U;
    header[0xBCU] = version;
    std::uint8_t checksum = 0U;
    for (std::size_t index = 0xA0U; index <= 0xBCU; ++index)
    {
        checksum = static_cast<std::uint8_t>(checksum - header[index]);
    }
    header[0xBDU] = static_cast<std::uint8_t>(checksum - 0x19U);
    return header;
}

void WriteFile(const std::filesystem::path& path, std::span<const std::uint8_t> bytes,
               std::size_t totalSize)
{
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    REQUIRE(file.good());
    file.write(reinterpret_cast<const char*>(bytes.data()),
               static_cast<std::streamsize>(bytes.size()));
    for (std::size_t index = bytes.size(); index < totalSize; ++index)
    {
        file.put('\0');
    }
    REQUIRE(file.good());
}

[[nodiscard]] gba::RomEntry MakeEntry(std::string_view name, std::uintmax_t size,
                                      std::int64_t modified, std::string_view headerTitle = {},
                                      std::string_view gameCode = {})
{
    gba::RomEntry rom;
    rom.displayName = name;
    rom.path = gba::memory::String("/roms/") + gba::memory::String(name) + ".gba";
    rom.fileSize = size;
    rom.modifiedTime = modified;
    rom.header.title = headerTitle;
    rom.header.gameCode = gameCode;
    return rom;
}

[[nodiscard]] std::filesystem::path FreshDirectory(std::string_view name)
{
    const auto directory = std::filesystem::temp_directory_path() / name;
    std::filesystem::remove_all(directory);
    std::filesystem::create_directories(directory);
    return directory;
}
} // namespace

TEST_CASE("ROM headers yield title, game code, maker, version, and checksum state")
{
    auto bytes = MakeHeader("METROID4USA", "AMTE", "01", 2U);
    auto header = gba::ParseRomHeader(bytes);
    REQUIRE(header.title == "METROID4USA");
    REQUIRE(header.gameCode == "AMTE");
    REQUIRE(header.makerCode == "01");
    REQUIRE(header.version == 2U);
    REQUIRE(header.checksumValid);

    bytes[0xBDU] = static_cast<std::uint8_t>(bytes[0xBDU] + 1U);
    REQUIRE_FALSE(gba::ParseRomHeader(bytes).checksumValid);

    const std::array<std::uint8_t, 16> tooShort{};
    const auto empty = gba::ParseRomHeader(tooShort);
    REQUIRE(empty.title.empty());
    REQUIRE(empty.gameCode.empty());
    REQUIRE_FALSE(empty.checksumValid);
}

TEST_CASE("Display names drop dump tags and separators from file names")
{
    REQUIRE(gba::MakeDisplayName("Golden_Sun_(USA)_[!]") == "Golden Sun");
    REQUIRE(gba::MakeDisplayName("Crash Bandicoot - The Huge Adventure") ==
            "Crash Bandicoot - The Huge Adventure");
    REQUIRE(gba::MakeDisplayName("Advance Wars (Europe) (En,Fr,De)") == "Advance Wars");
    REQUIRE(gba::MakeDisplayName("Kirby   -  (USA)") == "Kirby");
    REQUIRE(gba::MakeDisplayName("Doom II") == "Doom II");
    // A name made only of tags keeps the original stem rather than becoming empty.
    REQUIRE(gba::MakeDisplayName("(USA)") == "(USA)");
}

TEST_CASE("Region keys follow the last letter of the game code")
{
    REQUIRE(gba::RegionKey("AMTE") == "region.usa");
    REQUIRE(gba::RegionKey("AMTJ") == "region.japan");
    REQUIRE(gba::RegionKey("AMTP") == "region.europe");
    REQUIRE(gba::RegionKey("AMTQ").empty());
    REQUIRE(gba::RegionKey("AMT").empty());
}

TEST_CASE("ROM sizes format as kilobytes or megabytes")
{
    REQUIRE(gba::FormatRomSize(0U) == "0 KB");
    REQUIRE(gba::FormatRomSize(1000U) == "1 KB");
    REQUIRE(gba::FormatRomSize(512U * 1024U) == "512 KB");
    REQUIRE(gba::FormatRomSize(8U * 1024U * 1024U) == "8 MB");
    REQUIRE(gba::FormatRomSize(3U * 512U * 1024U) == "1.5 MB");
    REQUIRE(gba::FormatRomSize(32U * 1024U * 1024U) == "32 MB");
}

TEST_CASE("Library search matches every term in names, header titles, and codes")
{
    const auto rom = MakeEntry("Sonic Advance 2", 16U, 0, "SONIC ADVANC", "A2NE");
    REQUIRE(gba::MatchesSearch(rom, ""));
    REQUIRE(gba::MatchesSearch(rom, "   "));
    REQUIRE(gba::MatchesSearch(rom, "sonic"));
    REQUIRE(gba::MatchesSearch(rom, "ADV 2"));
    REQUIRE(gba::MatchesSearch(rom, "a2ne"));
    REQUIRE(gba::MatchesSearch(rom, "advanc"));
    REQUIRE_FALSE(gba::MatchesSearch(rom, "sonic mario"));
    REQUIRE_FALSE(gba::MatchesSearch(rom, "zelda"));
}

TEST_CASE("Library filtering keeps matches in name, size, or recent order")
{
    const std::array<gba::RomEntry, 4> roms{MakeEntry("zelda", 16U, 10), MakeEntry("Doom", 8U, 30),
                                            MakeEntry("Aladdin", 4U, 20),
                                            MakeEntry("Doom II", 16U, 5)};

    const auto byName = gba::FilterRoms(roms, "", gba::RomSort::Name);
    REQUIRE(byName == gba::memory::Vector<std::size_t>{2U, 1U, 3U, 0U});

    const auto bySize = gba::FilterRoms(roms, "", gba::RomSort::Size);
    // Equal sizes keep name order: "Doom II" before "zelda".
    REQUIRE(bySize == gba::memory::Vector<std::size_t>{3U, 0U, 1U, 2U});

    const auto byRecent = gba::FilterRoms(roms, "", gba::RomSort::Recent);
    REQUIRE(byRecent == gba::memory::Vector<std::size_t>{1U, 2U, 0U, 3U});

    const auto doom = gba::FilterRoms(roms, "doom", gba::RomSort::Name);
    REQUIRE(doom == gba::memory::Vector<std::size_t>{1U, 3U});
    REQUIRE(gba::FilterRoms(roms, "metroid", gba::RomSort::Name).empty());
}

TEST_CASE("Scanning a ROM folder reads headers, names, sizes, and saves")
{
    const auto romDirectory = FreshDirectory("gba-emulator-library-scan");
    const auto saveDirectory = FreshDirectory("gba-emulator-library-scan-saves");
    const auto header = MakeHeader("ZELDA MINISH", "BZME", "01", 0U);
    WriteFile(romDirectory / "Zelda_Minish_Cap_(USA).gba", header, 4096U);
    WriteFile(romDirectory / "Advance Wars.AGB", MakeHeader("ADVANCEWARS", "AWRE", "01", 1U),
              2048U);
    WriteFile(romDirectory / "notes.txt", header, 256U);
    WriteFile(romDirectory / "tiny.gba", std::span(header.data(), 16U), 16U);
    WriteFile(saveDirectory / "Zelda_Minish_Cap_(USA).sav", header, 512U);

    const auto roms = gba::ScanRomDirectory(romDirectory.string(), saveDirectory.string());
    REQUIRE(roms.size() == 3U);
    REQUIRE(roms[0].displayName == "Advance Wars");
    REQUIRE(roms[0].header.gameCode == "AWRE");
    REQUIRE(roms[0].fileSize == 2048U);
    REQUIRE_FALSE(roms[0].hasSave);
    REQUIRE(roms[1].displayName == "tiny");
    REQUIRE(roms[1].header.title.empty());
    REQUIRE(roms[2].displayName == "Zelda Minish Cap");
    REQUIRE(roms[2].header.title == "ZELDA MINISH");
    REQUIRE(roms[2].header.checksumValid);
    REQUIRE(roms[2].hasSave);
    REQUIRE(gba::RomHasSave(roms[2].path, saveDirectory.string()));
    REQUIRE_FALSE(gba::RomHasSave(roms[2].path, romDirectory.string()));
    const std::filesystem::path statePath(gba::RomStatePath(roms[2].path, saveDirectory.string()));
    CHECK(statePath.parent_path() == saveDirectory / "states");
    CHECK(statePath.extension() == ".state");
    CHECK(statePath.stem() == std::filesystem::path(roms[2].path).stem());
    CHECK(std::filesystem::path(gba::RomStatePath(roms[2].path, {})).parent_path() ==
          std::filesystem::path(roms[2].path).parent_path() / "states");

    std::filesystem::remove_all(romDirectory);
    std::filesystem::remove_all(saveDirectory);
}

TEST_CASE("Thumbnail scores favour detailed frames over flat ones")
{
    gba::memory::Vector<std::uint32_t> blank(240U * 160U, 0xFF000000U);
    gba::memory::Vector<std::uint32_t> detailed(240U * 160U);
    for (std::size_t index = 0; index < detailed.size(); ++index)
    {
        const auto x = static_cast<std::uint32_t>(index % 240U);
        const auto y = static_cast<std::uint32_t>(index / 240U);
        detailed[index] = 0xFF000000U | ((x * 255U / 240U) << 16U) | ((y * 255U / 160U) << 8U) |
                          ((x ^ y) & 0xFFU);
    }
    gba::memory::Vector<std::uint32_t> mostlyBlank = blank;
    for (std::size_t index = 0; index < 400U; ++index)
    {
        mostlyBlank[index * 7U] = detailed[index * 7U];
    }
    const float blankScore = gba::ScoreThumbnailFrame(blank);
    const float sparseScore = gba::ScoreThumbnailFrame(mostlyBlank);
    const float detailedScore = gba::ScoreThumbnailFrame(detailed);
    REQUIRE(gba::ScoreThumbnailFrame({}) == 0.0F);
    REQUIRE(blankScore < 1.0F);
    REQUIRE(sparseScore > blankScore);
    REQUIRE(detailedScore > sparseScore);
}

TEST_CASE("Thumbnail captures tap START and A to get past intro screens")
{
    constexpr std::uint32_t buttonA = 1U << 0U;
    constexpr std::uint32_t buttonStart = 1U << 3U;
    REQUIRE(gba::ThumbnailCaptureKeys(10U, 240U) == 0U);
    REQUIRE(gba::ThumbnailCaptureKeys(239U, 240U) == 0U);
    REQUIRE(gba::ThumbnailCaptureKeys(240U, 240U) == buttonStart);
    REQUIRE(gba::ThumbnailCaptureKeys(243U, 240U) == buttonStart);
    REQUIRE(gba::ThumbnailCaptureKeys(244U, 240U) == 0U);
    REQUIRE(gba::ThumbnailCaptureKeys(315U, 240U) == buttonA);
    REQUIRE(gba::ThumbnailCaptureKeys(390U, 240U) == buttonStart);
    // Zero turns the taps off.
    REQUIRE(gba::ThumbnailCaptureKeys(390U, 0U) == 0U);
}

TEST_CASE("Thumbnails round-trip through the PPM cache")
{
    const auto directory = FreshDirectory("gba-emulator-thumbnail-cache");
    gba::RomThumbnail thumbnail{3U, 2U, {}};
    thumbnail.pixels = {0xFF102030U, 0xFFFFFFFFU, 0xFF000000U,
                        0xFFAA5500U, 0xFF00FF00U, 0xFF123456U};
    const auto path = gba::ThumbnailCachePath(directory.string(), "/roms/game.gba", 4096U, 77);
    REQUIRE(std::filesystem::path(path).parent_path() == directory);
    REQUIRE(std::filesystem::path(path).extension() == ".ppm");
    REQUIRE(gba::SaveThumbnail(path, thumbnail));
    REQUIRE_FALSE(std::filesystem::exists(std::string(path) + ".tmp"));

    const auto loaded = gba::LoadThumbnail(path);
    REQUIRE(loaded.has_value());
    REQUIRE(loaded->width == 3U);
    REQUIRE(loaded->height == 2U);
    REQUIRE(loaded->pixels == thumbnail.pixels);

    // Any change to the ROM file moves it to a different cache entry.
    REQUIRE(gba::ThumbnailCachePath(directory.string(), "/roms/game.gba", 4097U, 77) != path);
    REQUIRE(gba::ThumbnailCachePath(directory.string(), "/roms/game.gba", 4096U, 78) != path);
    REQUIRE(gba::ThumbnailCachePath(directory.string(), "/roms/other.gba", 4096U, 77) != path);

    {
        std::ofstream garbage(std::filesystem::path(path), std::ios::trunc);
        garbage << "P3\n1 1\n255\n0 0 0\n";
    }
    REQUIRE_FALSE(gba::LoadThumbnail(path).has_value());
    REQUIRE_FALSE(gba::LoadThumbnail((directory / "missing.ppm").string()).has_value());
    REQUIRE_FALSE(gba::SaveThumbnail(path, gba::RomThumbnail{2U, 2U, {0xFFFFFFFFU}}));
    std::filesystem::remove_all(directory);
}

TEST_CASE("Capturing a ROM thumbnail returns a frame and never writes a save")
{
    const auto directory = FreshDirectory("gba-emulator-thumbnail-capture");
    const auto romPath = directory / "obj-2d-wrap.gba";
    std::filesystem::copy_file(std::filesystem::path(GBA_TEST_ROM_DIR) / "obj-2d-wrap.gba",
                               romPath);

    const gba::ThumbnailCaptureOptions options{8U, 2U, 2U};
    const auto thumbnail = gba::CaptureRomThumbnail(romPath.string(), options);
    REQUIRE(thumbnail.has_value());
    REQUIRE(thumbnail->width == 240U);
    REQUIRE(thumbnail->height == 160U);
    REQUIRE(thumbnail->pixels.size() == 240U * 160U);
    REQUIRE(thumbnail->pixels[60U * 240U + 120U] == 0xFF00FF00U);
    REQUIRE_FALSE(std::filesystem::exists(directory / "obj-2d-wrap.sav"));

    int framesSeen = 0;
    const auto abandoned = gba::CaptureRomThumbnail(romPath.string(), options,
                                                    [&framesSeen] { return ++framesSeen < 3; });
    REQUIRE_FALSE(abandoned.has_value());
    REQUIRE(framesSeen == 3);
    REQUIRE_FALSE(
        gba::CaptureRomThumbnail((directory / "missing.gba").string(), options).has_value());
    std::filesystem::remove_all(directory);
}

TEST_CASE("The thumbnail loader captures, caches, and reports results")
{
    const auto directory = FreshDirectory("gba-emulator-thumbnail-loader");
    const auto romPath = (directory / "obj-2d-wrap.gba").string();
    std::filesystem::copy_file(std::filesystem::path(GBA_TEST_ROM_DIR) / "obj-2d-wrap.gba",
                               romPath);
    const auto cachePath = gba::ThumbnailCachePath((directory / "cache").string(), romPath, 1U, 2);

    const auto waitForResults = [](gba::ThumbnailLoader& loader, std::size_t count)
    {
        gba::memory::Vector<gba::ThumbnailResult> results;
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(60);
        while (results.size() < count && std::chrono::steady_clock::now() < deadline)
        {
            for (auto& result : loader.TakeResults())
            {
                results.push_back(std::move(result));
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        return results;
    };

    {
        gba::ThumbnailLoader loader(2U, {6U, 2U, 2U});
        loader.Enqueue({7U, gba::memory::String(romPath), cachePath});
        loader.Enqueue({9U, (directory / "missing.gba").string().c_str(), {}});
        const auto results = waitForResults(loader, 2U);
        REQUIRE(results.size() == 2U);
        for (const auto& result : results)
        {
            if (result.index == 7U)
            {
                REQUIRE(result.thumbnail.has_value());
                REQUIRE(result.thumbnail->pixels.size() == 240U * 160U);
            }
            else
            {
                REQUIRE(result.index == 9U);
                REQUIRE_FALSE(result.thumbnail.has_value());
            }
        }
        REQUIRE(loader.Pending() == 0U);
        REQUIRE(std::filesystem::exists(cachePath));
    }

    {
        // A cached image is served without running the ROM, even if the ROM is gone.
        std::filesystem::remove(romPath);
        gba::ThumbnailLoader loader(1U);
        loader.Enqueue({3U, gba::memory::String(romPath), cachePath});
        const auto results = waitForResults(loader, 1U);
        REQUIRE(results.size() == 1U);
        REQUIRE(results.front().index == 3U);
        REQUIRE(results.front().thumbnail.has_value());
    }

    {
        // Paused loaders do no work; Reset drops queued jobs.
        gba::ThumbnailLoader loader(1U);
        loader.SetPaused(true);
        loader.Enqueue({1U, gba::memory::String(romPath), cachePath});
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        REQUIRE(loader.TakeResults().empty());
        REQUIRE(loader.Pending() == 1U);
        loader.Reset();
        REQUIRE(loader.Pending() == 0U);
        loader.SetPaused(false);
    }
    std::filesystem::remove_all(directory);
}
