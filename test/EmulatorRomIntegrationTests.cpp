#include "EmulatorCore.hpp"

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <string>

namespace
{
void RunFixture(gba::EmulatorCore& emulator, const char* fileName, std::uint32_t frameCount)
{
    const std::string path = std::string(GBA_TEST_ROM_DIR) + "/" + fileName;
    REQUIRE(emulator.Load(path));
    for (std::uint32_t frame = 0; frame < frameCount; ++frame)
    {
        emulator.RunFrame();
    }
}

[[nodiscard]] std::size_t CountDifferentPixels(const gba::EmulatorCore& emulator,
                                               std::uint32_t color)
{
    std::size_t count = 0U;
    for (const auto pixel : emulator.Pixels())
    {
        count += pixel != color ? 1U : 0U;
    }
    return count;
}
} // namespace

TEST_CASE("Key IRQ integration ROM boots and renders its conformance screen")
{
    gba::EmulatorCore emulator;
    RunFixture(emulator, "keyirq.gba", 14U);
    const auto diagnostics = emulator.Diagnostics();

    REQUIRE(diagnostics.instructionsExecuted > 100000U);
    REQUIRE_FALSE(diagnostics.hasUnimplementedInstruction);
    REQUIRE(diagnostics.displayControl == 0x0100U);
    REQUIRE(CountDifferentPixels(emulator, 0xFF000000U) > 30000U);
}

TEST_CASE("Object wrap integration ROM draws its expected green test object")
{
    gba::EmulatorCore emulator;
    RunFixture(emulator, "obj-2d-wrap.gba", 2U);
    constexpr auto testPixel = 60U * gba::EmulatorCore::screenWidth + 120U;

    REQUIRE(emulator.Diagnostics().displayControl == 0x1000U);
    REQUIRE(emulator.Pixels()[testPixel] == 0xFF00FF00U);
}

TEST_CASE("Disabled background blend integration ROM renders more than its backdrop")
{
    gba::EmulatorCore emulator;
    RunFixture(emulator, "disabled-bg-semitrans-blend.gba", 11U);

    REQUIRE(emulator.Diagnostics().displayControl == 0x3444U);
    REQUIRE(CountDifferentPixels(emulator, emulator.Pixels().front()) > 1000U);
}
