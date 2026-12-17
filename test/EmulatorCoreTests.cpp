#include <catch2/catch_test_macros.hpp>

#include "EmulatorCore.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <span>
#include <stdexcept>
#include <string_view>

namespace
{
constexpr std::size_t romSize = 0x800U;
constexpr std::size_t literalPoolOffset = 0x300U;
constexpr std::uint32_t displayControlAddress = 0x04000000U;
constexpr std::uint32_t backgroundControlAddress = 0x04000008U;
constexpr std::uint32_t keypadAddress = 0x04000130U;
constexpr std::uint32_t paletteAddress = 0x05000000U;
constexpr std::uint32_t videoRamAddress = 0x06000000U;
constexpr std::uint32_t workRamAddress = 0x02000000U;

class ArmRomBuilder
{
  public:
    ArmRomBuilder()
    {
        Write32(0, 0xEA00002EU); // Real GBA entry branches past its 192-byte header to 0x080000C0.
    }

    void Emit(std::uint32_t instruction)
    {
        Write32(codeOffset_, instruction);
        codeOffset_ += 4U;
    }

    [[nodiscard]] std::uint32_t NextInstructionAddress() const
    {
        return 0x08000000U + static_cast<std::uint32_t>(codeOffset_);
    }

    void LoadLiteral(std::uint32_t destination, std::uint32_t value)
    {
        const auto instructionOffset = codeOffset_;
        const auto literalOffset = AddLiteral(value);
        Write32(instructionOffset,
                0xE59F0000U | (destination << 12U) |
                    static_cast<std::uint32_t>(literalOffset - instructionOffset - 8U));
        codeOffset_ += 4U;
    }

    [[nodiscard]] std::size_t AddLiteral(std::uint32_t value)
    {
        const auto literalOffset = nextLiteralOffset_;
        Write32(literalOffset, value);
        nextLiteralOffset_ += 4U;
        return literalOffset;
    }

    void EmitMode(std::uint32_t mode)
    {
        // Bitmap-mode fixtures display BG2 unless a test writes DISPCNT directly.
        const auto videoMode = mode & 7U;
        if (videoMode >= 3U && videoMode <= 5U)
        {
            mode |= 1U << 10U;
        }
        LoadLiteral(0, displayControlAddress);
        LoadLiteral(1, mode);
        Emit(Strh(1, 0));
    }

    void EmitSelfBranch()
    {
        Emit(0xEAFFFFFEU);
    }

    void WriteThumb(std::size_t offset, std::uint16_t instruction)
    {
        rom_[offset] = static_cast<std::uint8_t>(instruction);
        rom_[offset + 1U] = static_cast<std::uint8_t>(instruction >> 8U);
    }

    void WriteHalfword(std::size_t offset, std::uint16_t value)
    {
        rom_[offset] = static_cast<std::uint8_t>(value);
        rom_[offset + 1U] = static_cast<std::uint8_t>(value >> 8U);
    }

    void WriteWord(std::size_t offset, std::uint32_t value)
    {
        Write32(offset, value);
    }

    void WriteText(std::size_t offset, std::string_view value)
    {
        for (std::size_t index = 0U; index < value.size(); ++index)
        {
            rom_[offset + index] = static_cast<std::uint8_t>(value[index]);
        }
    }

    [[nodiscard]] const std::array<std::uint8_t, romSize>& Bytes() const
    {
        return rom_;
    }

    [[nodiscard]] static constexpr std::uint32_t MovImmediate(std::uint32_t destination,
                                                              std::uint32_t immediate)
    {
        return 0xE3A00000U | (destination << 12U) | immediate;
    }

    [[nodiscard]] static constexpr std::uint32_t
    AddImmediate(std::uint32_t destination, std::uint32_t source, std::uint32_t immediate)
    {
        return 0xE2800000U | (source << 16U) | (destination << 12U) | immediate;
    }

    [[nodiscard]] static constexpr std::uint32_t
    SubImmediate(std::uint32_t destination, std::uint32_t source, std::uint32_t immediate)
    {
        return 0xE2400000U | (source << 16U) | (destination << 12U) | immediate;
    }

    [[nodiscard]] static constexpr std::uint32_t Strh(std::uint32_t source, std::uint32_t base,
                                                      std::uint32_t offset = 0)
    {
        return 0xE1C000B0U | (base << 16U) | (source << 12U) | ((offset & 0xF0U) << 4U) |
               (offset & 0x0FU);
    }

    [[nodiscard]] static constexpr std::uint32_t Ldrh(std::uint32_t destination, std::uint32_t base)
    {
        return 0xE1D000B0U | (base << 16U) | (destination << 12U);
    }

    [[nodiscard]] static constexpr std::uint32_t StrWord(std::uint32_t source, std::uint32_t base,
                                                         std::uint32_t offset = 0)
    {
        return 0xE5800000U | (base << 16U) | (source << 12U) | offset;
    }

    [[nodiscard]] static constexpr std::uint32_t LdrWord(std::uint32_t destination,
                                                         std::uint32_t base)
    {
        return 0xE5900000U | (base << 16U) | (destination << 12U);
    }

    [[nodiscard]] static constexpr std::uint32_t StrByte(std::uint32_t source, std::uint32_t base,
                                                         std::uint32_t offset = 0)
    {
        return 0xE5C00000U | (base << 16U) | (source << 12U) | offset;
    }

    [[nodiscard]] static constexpr std::uint32_t LdrByte(std::uint32_t destination,
                                                         std::uint32_t base)
    {
        return 0xE5D00000U | (base << 16U) | (destination << 12U);
    }

  private:
    void Write32(std::size_t offset, std::uint32_t value)
    {
        rom_[offset] = static_cast<std::uint8_t>(value);
        rom_[offset + 1U] = static_cast<std::uint8_t>(value >> 8U);
        rom_[offset + 2U] = static_cast<std::uint8_t>(value >> 16U);
        rom_[offset + 3U] = static_cast<std::uint8_t>(value >> 24U);
    }

    std::array<std::uint8_t, romSize> rom_{};
    std::size_t codeOffset_{0xC0U};
    std::size_t nextLiteralOffset_{literalPoolOffset};
};

class TemporaryRom
{
  public:
    TemporaryRom(const ArmRomBuilder& builder, std::string_view name)
        : path_(std::filesystem::temp_directory_path() / name)
    {
        std::ofstream output(path_, std::ios::binary | std::ios::trunc);
        if (!output)
        {
            throw std::runtime_error("Could not create a synthetic GBA ROM for the test");
        }
        output.write(reinterpret_cast<const char*>(builder.Bytes().data()),
                     static_cast<std::streamsize>(builder.Bytes().size()));
        if (!output)
        {
            throw std::runtime_error("Could not write a synthetic GBA ROM for the test");
        }
    }

    ~TemporaryRom()
    {
        std::error_code error;
        std::filesystem::remove(path_, error);
        auto savePath = path_;
        savePath.replace_extension(".sav");
        std::filesystem::remove(savePath, error);
    }

    TemporaryRom(const TemporaryRom&) = delete;
    TemporaryRom& operator=(const TemporaryRom&) = delete;

    [[nodiscard]] const std::filesystem::path& Path() const
    {
        return path_;
    }

    void Rewrite(const ArmRomBuilder& builder) const
    {
        std::ofstream output(path_, std::ios::binary | std::ios::trunc);
        if (!output)
        {
            throw std::runtime_error("Could not rewrite a synthetic GBA ROM for the test");
        }
        output.write(reinterpret_cast<const char*>(builder.Bytes().data()),
                     static_cast<std::streamsize>(builder.Bytes().size()));
    }

  private:
    std::filesystem::path path_;
};

[[nodiscard]] gba::memory::Vector<std::uint32_t>
RunRom(const ArmRomBuilder& builder, std::string_view name, std::uint32_t keys = 0)
{
    const TemporaryRom rom(builder, name);
    gba::EmulatorCore emulator;
    if (!emulator.Load(rom.Path().string()))
    {
        throw std::runtime_error("The emulator rejected a synthetic GBA ROM");
    }
    emulator.SetKeys(keys);
    // Each line is drawn during its own scanline, so writes made after a line was drawn appear in
    // the next frame. Two frames show the program's final state on every line.
    emulator.RunFrame();
    emulator.RunFrame();
    return emulator.Pixels();
}

[[nodiscard]] std::uint32_t ExpandedColor(std::uint16_t color)
{
    const auto red = static_cast<std::uint32_t>(color & 31U);
    const auto green = static_cast<std::uint32_t>((color >> 5U) & 31U);
    const auto blue = static_cast<std::uint32_t>((color >> 10U) & 31U);
    return ((red << 3U | red >> 2U) << 16U) | ((green << 3U | green >> 2U) << 8U) |
           (blue << 3U | blue >> 2U) | 0xFF000000U;
}

void EmitMode3AndVRAM(ArmRomBuilder& builder)
{
    builder.EmitMode(3U);
    builder.LoadLiteral(0, videoRamAddress);
}

void BeginThumbWorkRamProgram(ArmRomBuilder& builder)
{
    builder.EmitMode(3);
    builder.LoadLiteral(0, workRamAddress);
    builder.Emit(ArmRomBuilder::MovImmediate(1, 31));
    builder.LoadLiteral(2, videoRamAddress);
    builder.LoadLiteral(7, 0x08000041U);
    builder.Emit(0xE12FFF17U);
}

// Memory helpers for I/O fixtures: r11 holds the address and r12 the value, leaving r0-r4 free for
// results that the tests read back through Diagnostics().generalRegisters.
void EmitStore8(ArmRomBuilder& builder, std::uint32_t address, std::uint32_t value)
{
    builder.LoadLiteral(11U, address);
    builder.LoadLiteral(12U, value);
    builder.Emit(ArmRomBuilder::StrByte(12U, 11U));
}

void EmitStore16(ArmRomBuilder& builder, std::uint32_t address, std::uint32_t value)
{
    builder.LoadLiteral(11U, address);
    builder.LoadLiteral(12U, value);
    builder.Emit(ArmRomBuilder::Strh(12U, 11U));
}

void EmitStore32(ArmRomBuilder& builder, std::uint32_t address, std::uint32_t value)
{
    builder.LoadLiteral(11U, address);
    builder.LoadLiteral(12U, value);
    builder.Emit(ArmRomBuilder::StrWord(12U, 11U));
}

void EmitLoad8(ArmRomBuilder& builder, std::uint32_t destination, std::uint32_t address)
{
    builder.LoadLiteral(11U, address);
    builder.Emit(ArmRomBuilder::LdrByte(destination, 11U));
}

void EmitLoad16(ArmRomBuilder& builder, std::uint32_t destination, std::uint32_t address)
{
    builder.LoadLiteral(11U, address);
    builder.Emit(ArmRomBuilder::Ldrh(destination, 11U));
}

void EmitLoad32(ArmRomBuilder& builder, std::uint32_t destination, std::uint32_t address)
{
    builder.LoadLiteral(11U, address);
    builder.Emit(ArmRomBuilder::LdrWord(destination, 11U));
}

// Repeatedly reloads a halfword into the destination register, so the register holds its value
// as of the end of the last frame.
void EmitPollLoad16(ArmRomBuilder& builder, std::uint32_t destination, std::uint32_t address)
{
    builder.LoadLiteral(11U, address);
    builder.Emit(ArmRomBuilder::Ldrh(destination, 11U));
    builder.Emit(0xEAFFFFFDU); // Branch back to the load.
}

constexpr std::uint32_t soundControlLowAddress = 0x04000080U;
constexpr std::uint32_t soundControlHighAddress = 0x04000082U;
constexpr std::uint32_t soundControlMasterAddress = 0x04000084U;
constexpr std::uint32_t soundBiasAddress = 0x04000088U;
constexpr std::uint32_t timer0Address = 0x04000100U;

void EmitSoundOn(ArmRomBuilder& builder)
{
    EmitStore16(builder, soundControlMasterAddress, 0x0080U);
}

// Reads a file's size through a stream. clang-tidy's analyzer misreports MSVC's
// std::filesystem::file_size (EnumCastOutOfRange on its internal stat flags).
[[nodiscard]] std::streamoff FileSize(const std::filesystem::path& path)
{
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    return file ? static_cast<std::streamoff>(file.tellg()) : -1;
}

[[nodiscard]] bool HasPositiveAndNegativeSamples(const gba::memory::Vector<std::int16_t>& samples)
{
    return std::any_of(samples.begin(), samples.end(),
                       [](std::int16_t sample) { return sample > 0; }) &&
           std::any_of(samples.begin(), samples.end(),
                       [](std::int16_t sample) { return sample < 0; });
}
} // namespace

TEST_CASE("ARM cartridge entry branch, data processing, flags, and framebuffer output")
{
    ArmRomBuilder builder;
    EmitMode3AndVRAM(builder);
    builder.Emit(ArmRomBuilder::MovImmediate(1, 5));
    builder.Emit(ArmRomBuilder::AddImmediate(1, 1, 3));
    builder.Emit(0xE2511001U); // SUBS r1, r1, #1 -> 7.
    builder.Emit(0xE3510007U); // CMP r1, #7 -> Z=1.
    builder.Emit(0x03A0201FU); // MOVEQ r2, #31.
    builder.Emit(0x13A02000U); // MOVNE r2, #0; must be skipped.
    builder.Emit(ArmRomBuilder::Strh(2, 0));
    builder.EmitSelfBranch();

    const auto pixels = RunRom(builder, "gba-emulator-arm-data-processing.gba");
    REQUIRE(pixels.size() == 240U * 160U);
    REQUIRE(pixels.front() == ExpandedColor(31));
}

TEST_CASE("ARM branch with link calls a subroutine and returns to the caller")
{
    ArmRomBuilder builder;
    EmitMode3AndVRAM(builder);
    builder.LoadLiteral(0, videoRamAddress);
    builder.Emit(0xEB000001U); // BL to the subroutine at offset 0x24.
    builder.Emit(ArmRomBuilder::Strh(1, 0));
    builder.EmitSelfBranch();
    builder.Emit(ArmRomBuilder::MovImmediate(1, 31));
    builder.Emit(0xE12FFF1EU); // BX lr returns to the caller.
    const auto pixels = RunRom(builder, "gba-emulator-arm-bl.gba");
    REQUIRE(pixels.front() == ExpandedColor(31));
}

TEST_CASE("ARM logical operations and immediate shifts return expected values")
{
    ArmRomBuilder builder;
    EmitMode3AndVRAM(builder);
    builder.Emit(ArmRomBuilder::MovImmediate(1, 15));
    builder.Emit(ArmRomBuilder::MovImmediate(2, 10));
    builder.Emit(0xE0013002U); // AND r3, r1, r2 -> 10.
    builder.Emit(0xE0234002U); // EOR r4, r3, r2 -> 0.
    builder.Emit(0xE1845001U); // ORR r5, r4, r1 -> 15.
    builder.Emit(0xE1C56001U); // BIC r6, r5, r1 -> 0.
    builder.Emit(0xE1E17001U); // MVN r7, r1 -> low five bits 16.
    builder.Emit(0xE1A08081U); // MOV r8, r1, LSL #1 -> 30.
    builder.Emit(ArmRomBuilder::Strh(8, 0));
    builder.EmitSelfBranch();

    const auto pixels = RunRom(builder, "gba-emulator-arm-logical-shift.gba");
    REQUIRE(pixels.front() == ExpandedColor(30));
}

TEST_CASE("ARM arithmetic carry flags control conditional execution")
{
    ArmRomBuilder builder;
    EmitMode3AndVRAM(builder);
    builder.Emit(ArmRomBuilder::MovImmediate(1, 5));
    builder.Emit(0xE3510005U); // CMP r1, #5 sets carry because no borrow occurred.
    builder.Emit(0x23A0201FU); // MOVCS r2, #31 executes when C=1.
    builder.Emit(0x33A02000U); // MOVCC r2, #0 must be skipped.
    builder.Emit(ArmRomBuilder::Strh(2, 0));
    builder.EmitSelfBranch();

    const auto pixels = RunRom(builder, "gba-emulator-arm-carry-condition.gba");
    REQUIRE(pixels.front() == ExpandedColor(31));
}

TEST_CASE("ARM register data processing applies logical right shifts")
{
    ArmRomBuilder builder;
    EmitMode3AndVRAM(builder);
    builder.Emit(ArmRomBuilder::MovImmediate(1, 0x80U));
    builder.Emit(0xE1A023A1U); // MOV r2, r1, LSR #7 -> 1.
    builder.Emit(ArmRomBuilder::Strh(2, 0));
    builder.EmitSelfBranch();

    const auto pixels = RunRom(builder, "gba-emulator-arm-logical-right-shift.gba");
    REQUIRE(pixels.front() == ExpandedColor(1));
}

TEST_CASE("ARM status-register reads expose the startup processor mode")
{
    ArmRomBuilder builder;
    EmitMode3AndVRAM(builder);
    builder.Emit(0xE10F1000U); // MRS r1, CPSR.
    builder.Emit(ArmRomBuilder::Strh(1, 0));
    builder.EmitSelfBranch();

    const auto pixels = RunRom(builder, "gba-emulator-arm-mrs.gba");
    REQUIRE(pixels.front() == ExpandedColor(0x001FU));
}

TEST_CASE("ARM word swap returns the old memory value and stores the new value")
{
    ArmRomBuilder builder;
    EmitMode3AndVRAM(builder);
    builder.LoadLiteral(4, workRamAddress);
    builder.Emit(ArmRomBuilder::MovImmediate(1, 13));
    builder.Emit(ArmRomBuilder::Strh(1, 4));
    builder.Emit(ArmRomBuilder::MovImmediate(1, 31));
    builder.Emit(0xE1042091U); // SWP r2, r1, [r4].
    builder.Emit(ArmRomBuilder::Strh(2, 0));
    builder.EmitSelfBranch();

    const auto pixels = RunRom(builder, "gba-emulator-arm-swp.gba");
    REQUIRE(pixels.front() == ExpandedColor(13));
}

TEST_CASE("ARM7 unaligned word loads and swaps rotate reads while stores align down")
{
    SECTION("LDR rotates the aligned word according to the byte address")
    {
        ArmRomBuilder builder;
        EmitMode3AndVRAM(builder);
        builder.LoadLiteral(4U, workRamAddress);
        builder.LoadLiteral(1U, 0x12345678U);
        builder.Emit(ArmRomBuilder::StrWord(1U, 4U));
        builder.Emit(ArmRomBuilder::AddImmediate(4U, 4U, 1U));
        builder.Emit(ArmRomBuilder::LdrWord(2U, 4U));
        builder.Emit(ArmRomBuilder::Strh(2U, 0U));
        builder.EmitSelfBranch();

        const auto pixels = RunRom(builder, "gba-emulator-arm-unaligned-ldr.gba");
        REQUIRE(pixels.front() == ExpandedColor(0x3456U));
    }
    SECTION("STR rounds down to a word address without rotating its value")
    {
        ArmRomBuilder builder;
        EmitMode3AndVRAM(builder);
        builder.LoadLiteral(4U, workRamAddress);
        builder.LoadLiteral(1U, 0x12345678U);
        builder.Emit(ArmRomBuilder::AddImmediate(4U, 4U, 1U));
        builder.Emit(ArmRomBuilder::StrWord(1U, 4U));
        builder.Emit(ArmRomBuilder::SubImmediate(4U, 4U, 1U));
        builder.Emit(ArmRomBuilder::LdrWord(2U, 4U));
        builder.Emit(ArmRomBuilder::Strh(2U, 0U));
        builder.EmitSelfBranch();

        const auto pixels = RunRom(builder, "gba-emulator-arm-unaligned-str.gba");
        REQUIRE(pixels.front() == ExpandedColor(0x5678U));
    }
    SECTION("SWP rotates its returned word but aligns the stored word")
    {
        ArmRomBuilder builder;
        EmitMode3AndVRAM(builder);
        builder.LoadLiteral(4U, workRamAddress);
        builder.Emit(0xE1A05004U); // MOV r5, r4 preserves the aligned RAM address.
        builder.LoadLiteral(1U, 0x12345678U);
        builder.Emit(ArmRomBuilder::StrWord(1U, 4U));
        builder.Emit(ArmRomBuilder::AddImmediate(4U, 4U, 1U));
        builder.LoadLiteral(1U, 0xABCDEF00U);
        builder.Emit(0xE1042091U); // SWP r2, r1, [r4].
        builder.Emit(ArmRomBuilder::Strh(2U, 0U));
        builder.Emit(ArmRomBuilder::LdrWord(3U, 5U));
        builder.Emit(ArmRomBuilder::Strh(3U, 0U, 2U));
        builder.EmitSelfBranch();

        const auto pixels = RunRom(builder, "gba-emulator-arm-unaligned-swp.gba");
        REQUIRE(pixels[0] == ExpandedColor(0x3456U));
        REQUIRE(pixels[1] == ExpandedColor(0xEF00U));
    }
}

TEST_CASE("ARM multiply, multiply-accumulate, and block transfers preserve register values")
{
    ArmRomBuilder builder;
    EmitMode3AndVRAM(builder);
    builder.Emit(ArmRomBuilder::MovImmediate(4, 3));
    builder.Emit(ArmRomBuilder::MovImmediate(5, 5));
    builder.Emit(ArmRomBuilder::MovImmediate(2, 2));
    builder.Emit(0xE0060594U); // MUL r6, r4, r5 -> 15.
    builder.Emit(0xE0262594U); // MLA r6, r4, r5, r2 -> 17.
    builder.Emit(ArmRomBuilder::Strh(6, 0));
    builder.EmitSelfBranch();

    const auto pixels = RunRom(builder, "gba-emulator-arm-multiply-block.gba");
    REQUIRE(pixels.front() == ExpandedColor(17));
}

TEST_CASE("ARM block transfers store and reload register lists")
{
    ArmRomBuilder builder;
    EmitMode3AndVRAM(builder);
    builder.LoadLiteral(4, workRamAddress);
    builder.Emit(ArmRomBuilder::MovImmediate(1, 31));
    builder.Emit(ArmRomBuilder::MovImmediate(2, 16));
    builder.Emit(0xE8840006U); // STMIA r4, {r1, r2}.
    builder.Emit(0xE8940018U); // LDMIA r4, {r3, r4}.
    builder.Emit(ArmRomBuilder::Strh(3, 0));
    builder.EmitSelfBranch();

    const auto pixels = RunRom(builder, "gba-emulator-arm-block-transfer.gba");
    REQUIRE(pixels.front() == ExpandedColor(31));
}

TEST_CASE("ARM byte, word, halfword, signed loads, and stores use the mapped work RAM")
{
    SECTION("Byte stores and loads")
    {
        ArmRomBuilder builder;
        EmitMode3AndVRAM(builder);
        builder.LoadLiteral(4, workRamAddress);
        builder.Emit(ArmRomBuilder::MovImmediate(1, 31));
        builder.Emit(ArmRomBuilder::StrByte(1, 4));
        builder.Emit(ArmRomBuilder::LdrByte(2, 4));
        builder.Emit(ArmRomBuilder::Strh(2, 0));
        builder.EmitSelfBranch();
        const auto pixels = RunRom(builder, "gba-emulator-arm-byte-memory.gba");
        REQUIRE(pixels.front() == ExpandedColor(31));
    }
    SECTION("Word stores and loads")
    {
        ArmRomBuilder builder;
        EmitMode3AndVRAM(builder);
        builder.LoadLiteral(4, workRamAddress);
        builder.LoadLiteral(1, 0x12345678U);
        builder.Emit(ArmRomBuilder::StrWord(1, 4));
        builder.Emit(ArmRomBuilder::LdrWord(2, 4));
        builder.Emit(ArmRomBuilder::Strh(2, 0));
        builder.EmitSelfBranch();
        const auto pixels = RunRom(builder, "gba-emulator-arm-word-memory.gba");
        REQUIRE(pixels.front() == ExpandedColor(0x5678U));
    }
    SECTION("Signed halfword loads preserve the sign bits")
    {
        ArmRomBuilder builder;
        EmitMode3AndVRAM(builder);
        builder.LoadLiteral(4, workRamAddress);
        builder.LoadLiteral(1, 0x000080FFU);
        builder.Emit(ArmRomBuilder::Strh(1, 4));
        builder.Emit(0xE1D420F0U); // LDRSH r2, [r4].
        builder.Emit(ArmRomBuilder::Strh(2, 0));
        builder.EmitSelfBranch();
        const auto pixels = RunRom(builder, "gba-emulator-arm-signed-memory.gba");
        REQUIRE(pixels.front() == ExpandedColor(0x80FFU));
    }
    SECTION("Signed byte loads sign-extend the value")
    {
        ArmRomBuilder builder;
        EmitMode3AndVRAM(builder);
        builder.LoadLiteral(4, workRamAddress);
        builder.Emit(ArmRomBuilder::MovImmediate(1, 0xFFU));
        builder.Emit(ArmRomBuilder::StrByte(1, 4));
        builder.Emit(0xE1D430D0U); // LDRSB r3, [r4].
        builder.Emit(ArmRomBuilder::Strh(3, 0));
        builder.EmitSelfBranch();
        const auto pixels = RunRom(builder, "gba-emulator-arm-signed-byte.gba");
        REQUIRE(pixels.front() == ExpandedColor(0xFFFFU));
    }
}

TEST_CASE("ARM keypad register reports active-low button state")
{
    ArmRomBuilder builder;
    EmitMode3AndVRAM(builder);
    builder.LoadLiteral(4, keypadAddress);
    builder.Emit(ArmRomBuilder::Ldrh(1, 4));
    builder.Emit(ArmRomBuilder::Strh(1, 0));
    builder.EmitSelfBranch();

    const auto pixels = RunRom(builder, "gba-emulator-arm-keypad.gba", 1U);
    REQUIRE(pixels.front() == ExpandedColor(0x03FEU));
}

TEST_CASE("Keypad state masks buttons, replaces held inputs, and ignores repeated states")
{
    ArmRomBuilder builder;
    builder.EmitSelfBranch();
    const TemporaryRom rom(builder, "gba-emulator-keypad-state.gba");
    gba::EmulatorCore emulator;
    REQUIRE(emulator.Load(rom.Path().string()));

    emulator.SetKeys((1U << 0U) | (1U << 9U) | (1U << 15U));
    REQUIRE(emulator.Diagnostics().keyInput == 0x01FEU);

    emulator.SetKeys(1U << 1U);
    REQUIRE(emulator.Diagnostics().keyInput == 0x03FDU);

    emulator.SetKeys(1U << 1U);
    REQUIRE(emulator.Diagnostics().keyInput == 0x03FDU);
}

TEST_CASE("Bitmap modes 4 and 5 render indexed and bounded direct-color pixels")
{
    SECTION("Mode 4 uses palette indices and the selected page")
    {
        ArmRomBuilder builder;
        builder.EmitMode(0x14U);
        builder.LoadLiteral(0, paletteAddress);
        builder.Emit(ArmRomBuilder::MovImmediate(1, 31));
        builder.Emit(ArmRomBuilder::Strh(1, 0, 2));
        builder.LoadLiteral(0, videoRamAddress + 0xA000U);
        builder.Emit(ArmRomBuilder::MovImmediate(1, 1));
        builder.Emit(ArmRomBuilder::Strh(1, 0));
        builder.EmitSelfBranch();
        const auto pixels = RunRom(builder, "gba-emulator-mode4-page1.gba");
        REQUIRE(pixels.front() == ExpandedColor(31));
    }
    SECTION("Mode 5 leaves pixels outside its 160 by 128 image black")
    {
        ArmRomBuilder builder;
        builder.EmitMode(5);
        builder.LoadLiteral(0, videoRamAddress);
        builder.Emit(ArmRomBuilder::MovImmediate(1, 31));
        builder.Emit(ArmRomBuilder::Strh(1, 0));
        builder.EmitSelfBranch();
        const auto pixels = RunRom(builder, "gba-emulator-mode5.gba");
        REQUIRE(pixels[0] == ExpandedColor(31));
        REQUIRE(pixels[160] == 0xFF000000U);
        REQUIRE(pixels[128U * 240U] == 0xFF000000U);
    }
}

TEST_CASE("Bitmap transparency preserves the palette backdrop")
{
    SECTION("Mode 4 index zero is transparent")
    {
        ArmRomBuilder builder;
        builder.EmitMode(4U | (1U << 10U));
        builder.LoadLiteral(0U, paletteAddress);
        builder.Emit(ArmRomBuilder::MovImmediate(1U, 31U));
        builder.Emit(ArmRomBuilder::Strh(1U, 0U));
        builder.EmitSelfBranch();
        const auto pixels = RunRom(builder, "gba-emulator-mode4-transparent.gba");
        REQUIRE(pixels.front() == ExpandedColor(31U));
    }

    SECTION("Mode 5 pixels outside the bitmap are transparent")
    {
        ArmRomBuilder builder;
        builder.EmitMode(5U | (1U << 10U));
        builder.LoadLiteral(0U, paletteAddress);
        builder.Emit(ArmRomBuilder::MovImmediate(1U, 31U));
        builder.Emit(ArmRomBuilder::Strh(1U, 0U));
        builder.EmitSelfBranch();
        const auto pixels = RunRom(builder, "gba-emulator-mode5-transparent.gba");
        REQUIRE(pixels[160U] == ExpandedColor(31U));
        REQUIRE(pixels[128U * 240U] == ExpandedColor(31U));
    }
}

TEST_CASE("Odd-address ARM halfword loads rotate the word right by eight bits")
{
    constexpr std::uint32_t sourceAddress = workRamAddress + 1U;
    ArmRomBuilder builder;
    builder.EmitMode(3U);
    builder.LoadLiteral(0U, workRamAddress);
    builder.Emit(ArmRomBuilder::MovImmediate(1U, 0x34U));
    builder.Emit(ArmRomBuilder::StrByte(1U, 0U));
    builder.Emit(ArmRomBuilder::AddImmediate(0U, 0U, 1U));
    builder.Emit(ArmRomBuilder::MovImmediate(1U, 0x12U));
    builder.Emit(ArmRomBuilder::StrByte(1U, 0U));
    builder.LoadLiteral(0U, sourceAddress);
    builder.Emit(ArmRomBuilder::Ldrh(2U, 0U)); // Reads 0x1234 at the aligned address.
    builder.LoadLiteral(3U, videoRamAddress);
    builder.Emit(ArmRomBuilder::Strh(2U, 3U));
    builder.Emit(0xE1A04822U); // MOV r4, r2, LSR #16.
    builder.Emit(ArmRomBuilder::Strh(4U, 3U, 2U));
    builder.EmitSelfBranch();

    // ROR(0x00001234, 8) = 0x34000012: the low byte moves to bits 24-31, not bits 8-15.
    const auto pixels = RunRom(builder, "gba-emulator-odd-halfword-load.gba");
    REQUIRE(pixels[0] == ExpandedColor(0x0012U));
    REQUIRE(pixels[1] == ExpandedColor(0x3400U));
}

TEST_CASE("RCNT starts at the post-BIOS value 0x8000")
{
    // Games such as Sonic Advance 2 treat any other value as a link-cable (multiboot) start.
    ArmRomBuilder builder;
    builder.EmitMode(3U);
    builder.LoadLiteral(0U, 0x04000134U);
    builder.Emit(ArmRomBuilder::Ldrh(1U, 0U));
    builder.Emit(0xE1A01421U); // MOV r1, r1, LSR #8 keeps bit 15 visible in the pixel.
    builder.LoadLiteral(3U, videoRamAddress);
    builder.Emit(ArmRomBuilder::Strh(1U, 3U));
    builder.EmitSelfBranch();

    const auto pixels = RunRom(builder, "gba-emulator-rcnt-boot.gba");
    REQUIRE(pixels.front() == ExpandedColor(0x0080U));
}

TEST_CASE("ARM misaligned word stores write the word-aligned address")
{
    ArmRomBuilder builder;
    builder.EmitMode(3U);
    builder.LoadLiteral(0U, workRamAddress);
    builder.LoadLiteral(1U, 0x00001234U);
    builder.Emit(ArmRomBuilder::StrWord(1U, 0U, 3U)); // STR r1, [r0, #3] stores at r0.
    builder.Emit(ArmRomBuilder::LdrWord(2U, 0U));
    builder.Emit(0xE5904004U); // LDR r4, [r0, #4]: the next word must stay untouched.
    builder.LoadLiteral(3U, videoRamAddress);
    builder.Emit(ArmRomBuilder::Strh(2U, 3U));
    builder.Emit(ArmRomBuilder::Strh(4U, 3U, 2U));
    builder.EmitSelfBranch();

    const auto pixels = RunRom(builder, "gba-emulator-arm-misaligned-str.gba");
    REQUIRE(pixels[0] == ExpandedColor(0x1234U));
    REQUIRE(pixels[1] == ExpandedColor(0U));
}

TEST_CASE("ARM loads with write-back to their own base register keep the loaded value")
{
    SECTION("LDR")
    {
        ArmRomBuilder builder;
        builder.EmitMode(3U);
        builder.LoadLiteral(0U, workRamAddress);
        builder.Emit(ArmRomBuilder::MovImmediate(1U, 0x77U));
        builder.Emit(ArmRomBuilder::StrWord(1U, 0U, 4U));
        builder.Emit(0xE5B00004U); // LDR r0, [r0, #4]!
        builder.LoadLiteral(3U, videoRamAddress);
        builder.Emit(ArmRomBuilder::Strh(0U, 3U));
        builder.EmitSelfBranch();

        const auto pixels = RunRom(builder, "gba-emulator-arm-ldr-writeback-self.gba");
        REQUIRE(pixels.front() == ExpandedColor(0x77U));
    }
    SECTION("LDRH")
    {
        ArmRomBuilder builder;
        builder.EmitMode(3U);
        builder.LoadLiteral(0U, workRamAddress);
        builder.Emit(ArmRomBuilder::MovImmediate(1U, 0x66U));
        builder.Emit(ArmRomBuilder::Strh(1U, 0U, 4U));
        builder.Emit(0xE1F000B4U); // LDRH r0, [r0, #4]!
        builder.LoadLiteral(3U, videoRamAddress);
        builder.Emit(ArmRomBuilder::Strh(0U, 3U));
        builder.EmitSelfBranch();

        const auto pixels = RunRom(builder, "gba-emulator-arm-ldrh-writeback-self.gba");
        REQUIRE(pixels.front() == ExpandedColor(0x66U));
    }
}

TEST_CASE("ARM register-specified shifts read PC as the instruction address plus twelve")
{
    ArmRomBuilder builder;
    builder.EmitMode(3U);
    builder.Emit(ArmRomBuilder::MovImmediate(0U, 0U));
    builder.Emit(0xE1A0101FU); // MOV r1, pc, LSL r0: PC reads as this address + 12.
    builder.Emit(0xE041200FU); // SUB r2, r1, pc: PC reads as this address + 8, the same value.
    builder.Emit(ArmRomBuilder::AddImmediate(2U, 2U, 5U));
    builder.LoadLiteral(3U, videoRamAddress);
    builder.Emit(ArmRomBuilder::Strh(2U, 3U));
    builder.EmitSelfBranch();

    const auto pixels = RunRom(builder, "gba-emulator-arm-register-shift-pc.gba");
    REQUIRE(pixels.front() == ExpandedColor(5U));
}

TEST_CASE("ARM block transfers handle empty lists and a listed base register")
{
    SECTION("An empty list moves the base by 0x40")
    {
        ArmRomBuilder builder;
        builder.EmitMode(3U);
        builder.LoadLiteral(0U, workRamAddress);
        builder.Emit(0xE8A00000U); // STMIA r0!, {} stores PC and adds 0x40 to r0.
        builder.LoadLiteral(1U, workRamAddress);
        builder.Emit(0xE0400001U); // SUB r0, r0, r1.
        builder.LoadLiteral(3U, videoRamAddress);
        builder.Emit(ArmRomBuilder::Strh(0U, 3U));
        builder.EmitSelfBranch();

        const auto pixels = RunRom(builder, "gba-emulator-arm-stm-empty-list.gba");
        REQUIRE(pixels.front() == ExpandedColor(0x40U));
    }
    SECTION("STM stores the updated base when it is not the first listed register")
    {
        ArmRomBuilder builder;
        builder.EmitMode(3U);
        builder.LoadLiteral(1U, workRamAddress + 0x20U);
        builder.Emit(0xE921000FU); // STMDB r1!, {r0-r3}: r1 becomes workRam + 0x10.
        builder.Emit(0xE5914004U); // LDR r4, [r1, #4] reads the value stored for r1.
        builder.Emit(0xE0444001U); // SUB r4, r4, r1 is zero when the updated base was stored.
        builder.Emit(ArmRomBuilder::AddImmediate(4U, 4U, 7U));
        builder.LoadLiteral(3U, videoRamAddress);
        builder.Emit(ArmRomBuilder::Strh(4U, 3U));
        builder.EmitSelfBranch();

        const auto pixels = RunRom(builder, "gba-emulator-arm-stm-base-in-list.gba");
        REQUIRE(pixels.front() == ExpandedColor(7U));
    }
}

TEST_CASE("ARM compare with PC as destination restores CPSR from SPSR")
{
    ArmRomBuilder builder;
    builder.EmitMode(3U);
    builder.LoadLiteral(3U, videoRamAddress);
    builder.Emit(0xE321F011U); // MSR CPSR_c, #0x11 enters FIQ mode.
    builder.Emit(0xE361F01FU); // MSR SPSR_c, #0x1F saves System mode as the return mode.
    builder.Emit(0xE15FF000U); // CMP pc, pc, r0 with Rd = PC copies SPSR to CPSR.
    builder.Emit(0xE10F1000U); // MRS r1, CPSR.
    builder.Emit(0xE201101FU); // AND r1, r1, #0x1F keeps the mode bits.
    builder.Emit(ArmRomBuilder::Strh(1U, 3U));
    builder.EmitSelfBranch();

    const auto pixels = RunRom(builder, "gba-emulator-arm-cmp-pc-spsr.gba");
    REQUIRE(pixels.front() == ExpandedColor(0x1FU));
}

TEST_CASE("Unmapped I/O does not mirror the beginning of the register block")
{
    ArmRomBuilder builder;
    builder.EmitMode(3U);
    builder.LoadLiteral(0U, 0x04000400U); // Unmapped I/O must not alias DISPCNT.
    builder.Emit(ArmRomBuilder::Ldrh(1U, 0U));
    builder.LoadLiteral(2U, videoRamAddress);
    builder.Emit(ArmRomBuilder::Strh(1U, 2U));
    builder.EmitSelfBranch();

    const auto pixels = RunRom(builder, "gba-emulator-unmapped-io.gba");
    REQUIRE(pixels.front() == ExpandedColor(0U));
}

TEST_CASE("Bitmap modes show the backdrop when BG2 is disabled")
{
    ArmRomBuilder builder;
    builder.LoadLiteral(0U, displayControlAddress);
    builder.LoadLiteral(1U, 3U); // Mode 3 selected, but the BG2 display bit stays clear.
    builder.Emit(ArmRomBuilder::Strh(1U, 0U));
    builder.LoadLiteral(0U, videoRamAddress);
    builder.Emit(ArmRomBuilder::MovImmediate(1U, 31U));
    builder.Emit(ArmRomBuilder::Strh(1U, 0U)); // A set VRAM pixel remains hidden.
    builder.EmitSelfBranch();

    const auto pixels = RunRom(builder, "gba-emulator-bitmap-bg2-disabled.gba");
    REQUIRE(pixels.front() == ExpandedColor(0U));
}

TEST_CASE("GBA byte stores to palette RAM duplicate the value across a halfword")
{
    ArmRomBuilder builder;
    builder.EmitMode(0x0404U); // Mode 4 with BG2 enabled.
    builder.LoadLiteral(0U, paletteAddress + 2U);
    builder.Emit(ArmRomBuilder::MovImmediate(1U, 0x1FU));
    builder.Emit(ArmRomBuilder::StrByte(1U, 0U));
    builder.LoadLiteral(0U, videoRamAddress);
    builder.Emit(ArmRomBuilder::MovImmediate(1U, 1U));
    builder.Emit(ArmRomBuilder::Strh(1U, 0U)); // Pixel zero selects palette entry one.
    builder.EmitSelfBranch();

    const auto pixels = RunRom(builder, "gba-emulator-palette-byte-store.gba");
    REQUIRE(pixels.front() == ExpandedColor(0x1F1FU));
}

TEST_CASE("GBA byte stores to bitmap background VRAM duplicate into both pixel bytes")
{
    ArmRomBuilder builder;
    builder.EmitMode(0x0404U); // Mode 4 with BG2 enabled.
    builder.LoadLiteral(0U, paletteAddress + 2U);
    builder.Emit(ArmRomBuilder::MovImmediate(1U, 31U));
    builder.Emit(ArmRomBuilder::Strh(1U, 0U)); // Palette entry one is red.
    builder.LoadLiteral(0U, videoRamAddress);
    builder.Emit(ArmRomBuilder::MovImmediate(1U, 1U));
    builder.Emit(ArmRomBuilder::StrByte(1U, 0U)); // Hardware drives both VRAM byte lanes.
    builder.EmitSelfBranch();

    const auto pixels = RunRom(builder, "gba-emulator-vram-byte-store.gba");
    REQUIRE(pixels[0] == ExpandedColor(31U));
    REQUIRE(pixels[1] == ExpandedColor(31U));
}

TEST_CASE("GBA byte stores to OBJ VRAM are ignored")
{
    ArmRomBuilder builder;
    builder.EmitMode(1U << 12U); // Enable OBJ rendering in text mode.
    builder.LoadLiteral(0U, paletteAddress + 0x202U);
    builder.Emit(ArmRomBuilder::MovImmediate(1U, 31U));
    builder.Emit(ArmRomBuilder::Strh(1U, 0U)); // OBJ palette entry one is red.
    builder.LoadLiteral(0U, videoRamAddress + 0x10000U);
    builder.Emit(ArmRomBuilder::MovImmediate(1U, 0x11U));
    builder.Emit(ArmRomBuilder::Strh(1U, 0U)); // First two packed OBJ pixels use index one.
    builder.Emit(ArmRomBuilder::MovImmediate(1U, 0U));
    builder.Emit(ArmRomBuilder::StrByte(1U, 0U)); // OBJ VRAM rejects byte stores.
    builder.EmitSelfBranch();

    const auto pixels = RunRom(builder, "gba-emulator-obj-vram-byte-store.gba");
    REQUIRE(pixels.front() == ExpandedColor(31U));
}

TEST_CASE("GBA byte stores to OAM are ignored")
{
    ArmRomBuilder builder;
    builder.EmitMode(1U << 12U); // Enable OBJ rendering in text mode.
    builder.LoadLiteral(0U, 0x07000000U);
    builder.LoadLiteral(1U, 0x0200U); // Give every unused OAM entry the documented disable flag.
    builder.Emit(ArmRomBuilder::MovImmediate(2U, 128U));
    const auto disableLoopAddress = builder.NextInstructionAddress();
    builder.Emit(ArmRomBuilder::Strh(1U, 0U));
    builder.Emit(ArmRomBuilder::AddImmediate(0U, 0U, 8U));
    builder.Emit(0xE2502001U); // SUBS r2, r2, #1 for the loop's BNE condition.
    const auto branchAddress = builder.NextInstructionAddress();
    const auto branchDisplacement = (static_cast<std::int32_t>(disableLoopAddress) -
                                     static_cast<std::int32_t>(branchAddress + 8U)) /
                                    4;
    builder.Emit(0x1A000000U | (static_cast<std::uint32_t>(branchDisplacement) & 0x00FFFFFFU));
    builder.LoadLiteral(0U, paletteAddress + 0x202U);
    builder.Emit(ArmRomBuilder::MovImmediate(1U, 31U));
    builder.Emit(ArmRomBuilder::Strh(1U, 0U)); // OBJ palette entry one is red.
    builder.LoadLiteral(0U, videoRamAddress + 0x10000U);
    builder.Emit(ArmRomBuilder::MovImmediate(1U, 1U));
    builder.Emit(ArmRomBuilder::Strh(1U, 0U)); // Initialize OBJ tile data legally.
    builder.LoadLiteral(0U, 0x07000000U);
    builder.LoadLiteral(1U, 0x0200U); // Disable OBJ0 using its halfword attribute.
    builder.Emit(ArmRomBuilder::Strh(1U, 0U));
    builder.Emit(ArmRomBuilder::MovImmediate(1U, 0U));
    builder.Emit(ArmRomBuilder::StrByte(1U, 0U, 1U)); // This cannot clear the disable bit.
    builder.EmitSelfBranch();

    const auto pixels = RunRom(builder, "gba-emulator-oam-byte-store.gba");
    REQUIRE(pixels.front() == ExpandedColor(0U));
}

TEST_CASE("Mode 0 renders a palette-colored text tile")
{
    ArmRomBuilder builder;
    builder.EmitMode(0x100U);
    builder.LoadLiteral(0, backgroundControlAddress);
    builder.LoadLiteral(1, 4); // Character block 1, 4bpp tiles.
    builder.Emit(ArmRomBuilder::Strh(1, 0));
    builder.LoadLiteral(0, paletteAddress);
    builder.Emit(ArmRomBuilder::MovImmediate(1, 31));
    builder.Emit(ArmRomBuilder::Strh(1, 0, 2));
    builder.LoadLiteral(0, videoRamAddress);
    builder.Emit(ArmRomBuilder::MovImmediate(1, 0));
    builder.Emit(ArmRomBuilder::Strh(1, 0)); // Screen map entry selects tile zero.
    builder.LoadLiteral(0, videoRamAddress + 0x4000U);
    builder.Emit(ArmRomBuilder::MovImmediate(1, 1));
    builder.Emit(ArmRomBuilder::Strh(1, 0)); // Initialize the packed tile through a halfword store.
    builder.EmitSelfBranch();

    const auto pixels = RunRom(builder, "gba-emulator-mode0-tile.gba");
    REQUIRE(pixels.front() == ExpandedColor(31));
}

TEST_CASE("Mode 0 text tiles take their palette bank from map entry bits 12-15")
{
    ArmRomBuilder builder;
    builder.EmitMode(0x100U);
    builder.LoadLiteral(0U, backgroundControlAddress);
    builder.LoadLiteral(1U, 4U); // Character block 1, 4bpp tiles, screen block 0.
    builder.Emit(ArmRomBuilder::Strh(1U, 0U));
    builder.LoadLiteral(0U, paletteAddress);
    builder.LoadLiteral(1U, 31U);
    builder.Emit(ArmRomBuilder::Strh(1U, 0U, 0x02U)); // Bank 0, color 1 is red.
    builder.LoadLiteral(1U, 0x03E0U);
    builder.Emit(ArmRomBuilder::Strh(1U, 0U, 0x62U)); // Bank 3, color 1 is green.
    builder.LoadLiteral(0U, videoRamAddress + 0x4000U);
    builder.LoadLiteral(1U, 0x0001U);
    builder.Emit(ArmRomBuilder::Strh(1U, 0U)); // Tile 0, pixel (0, 0) uses color 1.
    builder.LoadLiteral(1U, 0x1000U);
    builder.Emit(ArmRomBuilder::Strh(1U, 0U, 0x1EU)); // Tile 0, pixel (7, 7) uses color 1.
    builder.LoadLiteral(0U, videoRamAddress);
    builder.LoadLiteral(1U, 0x3000U);
    builder.Emit(ArmRomBuilder::Strh(1U, 0U)); // Map (0, 0): tile 0, palette bank 3.
    builder.LoadLiteral(1U, 0x0C00U);
    // Map (1, 0): tile 0 flipped both ways, palette bank 0. The flip bits are not bank bits.
    builder.Emit(ArmRomBuilder::Strh(1U, 0U, 0x02U));
    builder.EmitSelfBranch();

    const auto pixels = RunRom(builder, "gba-emulator-mode0-palette-bank.gba");
    REQUIRE(pixels[0] == ExpandedColor(0x03E0U));
    REQUIRE(pixels[8] == ExpandedColor(31U));
}

TEST_CASE("Mode 1 renders an affine tiled background")
{
    ArmRomBuilder builder;
    builder.EmitMode(0x0401U); // Enable affine BG2 in video mode 1.
    builder.LoadLiteral(0U, 0x0400000CU);
    builder.LoadLiteral(1U, 4U); // BG2 uses character block 1.
    builder.Emit(ArmRomBuilder::Strh(1U, 0U));
    builder.LoadLiteral(0U, 0x04000020U);
    builder.LoadLiteral(1U, 0x0100U);
    builder.Emit(ArmRomBuilder::Strh(1U, 0U)); // PA = 1.0.
    builder.LoadLiteral(0U, 0x04000026U);
    builder.Emit(ArmRomBuilder::Strh(1U, 0U)); // PD = 1.0.
    builder.LoadLiteral(0U, paletteAddress);
    builder.LoadLiteral(1U, 31U);
    builder.Emit(ArmRomBuilder::Strh(1U, 0U, 2U));
    builder.LoadLiteral(0U, videoRamAddress + 0x4000U);
    builder.LoadLiteral(1U, 1U);
    builder.Emit(ArmRomBuilder::Strh(1U, 0U));
    builder.EmitSelfBranch();

    const auto pixels = RunRom(builder, "gba-emulator-mode1-affine-background.gba");
    REQUIRE(pixels.front() == ExpandedColor(31U));
}

TEST_CASE("Mode 0 composites multiple tile backgrounds using their priority")
{
    ArmRomBuilder builder;
    builder.EmitMode(0x300U); // Enable BG0 and BG1 in text mode.
    builder.LoadLiteral(0, backgroundControlAddress);
    builder.Emit(ArmRomBuilder::MovImmediate(1, 1)); // BG0 priority 1.
    builder.Emit(ArmRomBuilder::Strh(1, 0));
    builder.LoadLiteral(1, 0x0104U); // BG1 priority 0, character block 1, screen block 1.
    builder.Emit(ArmRomBuilder::Strh(1, 0, 2));
    builder.LoadLiteral(0, paletteAddress);
    builder.Emit(ArmRomBuilder::MovImmediate(1, 31));
    builder.Emit(ArmRomBuilder::Strh(1, 0, 2)); // Palette index 1 is red.
    builder.LoadLiteral(1, 31U << 5U);
    builder.Emit(ArmRomBuilder::Strh(1, 0, 4)); // Palette index 2 is green.
    builder.LoadLiteral(0, videoRamAddress);
    builder.Emit(ArmRomBuilder::MovImmediate(1, 1));
    builder.Emit(ArmRomBuilder::Strh(1, 0)); // BG0 tile pixel uses index 1.
    builder.LoadLiteral(0, videoRamAddress + 0x4000U);
    builder.Emit(ArmRomBuilder::MovImmediate(1, 2));
    builder.Emit(ArmRomBuilder::Strh(1, 0)); // Higher-priority BG1 pixel uses index 2.
    builder.EmitSelfBranch();

    const auto pixels = RunRom(builder, "gba-emulator-mode0-background-priority.gba");
    REQUIRE(pixels.front() == ExpandedColor(static_cast<std::uint16_t>(31U << 5U)));
}

TEST_CASE("Mode 0 renders an enabled 4-bit object using object palette RAM")
{
    ArmRomBuilder builder;
    builder.EmitMode(1U << 12U); // Enable OBJ rendering in display mode 0.
    builder.LoadLiteral(0, paletteAddress + 0x200U);
    builder.Emit(ArmRomBuilder::MovImmediate(1, 31));
    builder.Emit(ArmRomBuilder::Strh(1, 0, 2)); // OBJ palette index 1 is red.
    builder.LoadLiteral(0, videoRamAddress + 0x10000U);
    builder.Emit(ArmRomBuilder::MovImmediate(1, 1));
    builder.Emit(ArmRomBuilder::Strh(1, 0)); // First OBJ tile pixel uses index 1.
    builder.EmitSelfBranch();

    const auto pixels = RunRom(builder, "gba-emulator-object-4bit.gba");
    REQUIRE(pixels.front() == ExpandedColor(31));
}

TEST_CASE("Bitmap modes do not interpret bitmap memory as OBJ tile data")
{
    ArmRomBuilder builder;
    builder.EmitMode(3U | (1U << 10U) | (1U << 12U));
    builder.LoadLiteral(0U, paletteAddress + 0x202U);
    builder.Emit(ArmRomBuilder::MovImmediate(1U, 31U));
    builder.Emit(ArmRomBuilder::Strh(1U, 0U)); // OBJ palette index 1 is red.
    builder.LoadLiteral(0U, videoRamAddress + 0x10000U);
    builder.Emit(ArmRomBuilder::MovImmediate(1U, 1U));
    builder.Emit(ArmRomBuilder::Strh(1U, 0U)); // Invalid bitmap-mode OBJ tile 0.
    builder.EmitSelfBranch();

    const auto pixels = RunRom(builder, "gba-emulator-bitmap-object-memory.gba");
    REQUIRE(pixels.front() == ExpandedColor(0U));
}

TEST_CASE("Lower-priority objects render behind opaque backgrounds")
{
    ArmRomBuilder builder;
    builder.EmitMode(0x1100U); // Enable BG0 and OBJ in text mode.
    builder.LoadLiteral(0U, backgroundControlAddress);
    builder.LoadLiteral(1U, 4U); // BG0 uses character block 1 and priority 0.
    builder.Emit(ArmRomBuilder::Strh(1U, 0U));
    builder.LoadLiteral(0U, paletteAddress);
    builder.LoadLiteral(1U, 31U << 5U);
    builder.Emit(ArmRomBuilder::Strh(1U, 0U, 2U)); // BG palette index 1 is green.
    builder.LoadLiteral(0U, paletteAddress + 0x200U);
    builder.LoadLiteral(1U, 31U);
    builder.Emit(ArmRomBuilder::Strh(1U, 0U, 2U)); // OBJ palette index 1 is red.
    builder.LoadLiteral(0U, videoRamAddress + 0x4000U);
    builder.LoadLiteral(1U, 1U);
    builder.Emit(ArmRomBuilder::Strh(1U, 0U)); // BG0 tile pixel uses index 1.
    builder.LoadLiteral(0U, videoRamAddress + 0x10020U);
    builder.Emit(ArmRomBuilder::Strh(1U, 0U)); // OBJ tile pixel uses index 1.
    builder.LoadLiteral(0U, 0x07000004U);
    builder.LoadLiteral(1U, 0x0401U); // Tile 1, priority 1, behind BG0 priority 0.
    builder.Emit(ArmRomBuilder::Strh(1U, 0U));
    builder.EmitSelfBranch();

    const auto pixels = RunRom(builder, "gba-emulator-object-background-priority.gba");
    REQUIRE(pixels.front() == ExpandedColor(static_cast<std::uint16_t>(31U << 5U)));
}

namespace
{
constexpr std::uint32_t windowRegistersAddress = 0x04000040U;
constexpr std::uint32_t blendRegistersAddress = 0x04000050U;
constexpr std::uint16_t blueColor = 31U << 10U;

// Displays BG0 with a red pixel at the top-left corner over a blue backdrop.
void EmitRedBackgroundPixelOverBlue(ArmRomBuilder& builder, std::uint32_t displayControl)
{
    builder.EmitMode(displayControl | 0x0100U);
    builder.LoadLiteral(0U, backgroundControlAddress);
    builder.LoadLiteral(1U, 4U); // BG0 uses character block 1 and priority 0.
    builder.Emit(ArmRomBuilder::Strh(1U, 0U));
    builder.LoadLiteral(0U, paletteAddress);
    builder.LoadLiteral(1U, blueColor);
    builder.Emit(ArmRomBuilder::Strh(1U, 0U)); // The backdrop is blue.
    builder.LoadLiteral(1U, 31U);
    builder.Emit(ArmRomBuilder::Strh(1U, 0U, 2U)); // BG palette index 1 is red.
    builder.LoadLiteral(0U, videoRamAddress + 0x4000U);
    builder.LoadLiteral(1U, 1U);
    builder.Emit(ArmRomBuilder::Strh(1U, 0U)); // The first BG0 tile pixel uses index 1.
}
} // namespace

TEST_CASE("Color effects blend and brighten first-target backgrounds")
{
    SECTION("Alpha blending mixes BG0 with the backdrop")
    {
        ArmRomBuilder builder;
        EmitRedBackgroundPixelOverBlue(builder, 0U);
        builder.LoadLiteral(0U, blendRegistersAddress);
        builder.LoadLiteral(1U, 0x2041U); // BG0 first target, alpha, backdrop second target.
        builder.Emit(ArmRomBuilder::Strh(1U, 0U));
        builder.LoadLiteral(1U, 0x0808U); // Half of each layer.
        builder.Emit(ArmRomBuilder::Strh(1U, 0U, 2U));
        builder.EmitSelfBranch();

        const auto pixels = RunRom(builder, "gba-emulator-alpha-blend.gba");
        REQUIRE(pixels.front() == ExpandedColor(static_cast<std::uint16_t>(15U | (15U << 10U))));
        // Pixels without BG0 show the backdrop, which is not a first target.
        REQUIRE(pixels[1] == ExpandedColor(blueColor));
    }

    SECTION("Brightness increase lightens BG0")
    {
        ArmRomBuilder builder;
        EmitRedBackgroundPixelOverBlue(builder, 0U);
        builder.LoadLiteral(0U, blendRegistersAddress);
        builder.LoadLiteral(1U, 0x0081U); // BG0 first target, brightness increase.
        builder.Emit(ArmRomBuilder::Strh(1U, 0U));
        builder.LoadLiteral(1U, 8U);
        builder.Emit(ArmRomBuilder::Strh(1U, 0U, 4U)); // Halfway to white.
        builder.EmitSelfBranch();

        const auto pixels = RunRom(builder, "gba-emulator-brighten.gba");
        REQUIRE(pixels.front() ==
                ExpandedColor(static_cast<std::uint16_t>(31U | (15U << 5U) | (15U << 10U))));
    }

    SECTION("Brightness decrease darkens BG0")
    {
        ArmRomBuilder builder;
        EmitRedBackgroundPixelOverBlue(builder, 0U);
        builder.LoadLiteral(0U, blendRegistersAddress);
        builder.LoadLiteral(1U, 0x00C1U); // BG0 first target, brightness decrease.
        builder.Emit(ArmRomBuilder::Strh(1U, 0U));
        builder.LoadLiteral(1U, 8U);
        builder.Emit(ArmRomBuilder::Strh(1U, 0U, 4U));
        builder.EmitSelfBranch();

        const auto pixels = RunRom(builder, "gba-emulator-darken.gba");
        REQUIRE(pixels.front() == ExpandedColor(16U));
    }
}

TEST_CASE("Windows choose which layers and effects each pixel shows")
{
    SECTION("A pixel inside WIN0 hides layers WININ leaves out")
    {
        ArmRomBuilder builder;
        EmitRedBackgroundPixelOverBlue(builder, 1U << 13U);
        builder.LoadLiteral(0U, windowRegistersAddress);
        builder.LoadLiteral(1U, 0x0008U); // WIN0 spans columns 0-7.
        builder.Emit(ArmRomBuilder::Strh(1U, 0U));
        builder.Emit(ArmRomBuilder::Strh(1U, 0U, 4U)); // And lines 0-7.
        builder.LoadLiteral(1U, 0x3F00U);              // Nothing inside WIN0; everything outside.
        builder.Emit(ArmRomBuilder::Strh(1U, 0U, 8U));
        builder.LoadLiteral(1U, 0x003FU);
        builder.Emit(ArmRomBuilder::Strh(1U, 0U, 10U));
        builder.EmitSelfBranch();

        const auto pixels = RunRom(builder, "gba-emulator-window-hides-background.gba");
        REQUIRE(pixels.front() == ExpandedColor(blueColor));
    }

    SECTION("A window without the effect bit leaves its pixels unblended")
    {
        ArmRomBuilder builder;
        EmitRedBackgroundPixelOverBlue(builder, 1U << 13U);
        builder.LoadLiteral(0U, windowRegistersAddress);
        builder.LoadLiteral(1U, 0x0008U);
        builder.Emit(ArmRomBuilder::Strh(1U, 0U));
        builder.Emit(ArmRomBuilder::Strh(1U, 0U, 4U));
        builder.LoadLiteral(1U, 0x0001U); // BG0 inside WIN0, without color effects.
        builder.Emit(ArmRomBuilder::Strh(1U, 0U, 8U));
        builder.LoadLiteral(0U, blendRegistersAddress);
        builder.LoadLiteral(1U, 0x00C1U); // BG0 first target, brightness decrease.
        builder.Emit(ArmRomBuilder::Strh(1U, 0U));
        builder.LoadLiteral(1U, 16U);
        builder.Emit(ArmRomBuilder::Strh(1U, 0U, 4U));
        builder.EmitSelfBranch();

        const auto pixels = RunRom(builder, "gba-emulator-window-effects-disabled.gba");
        REQUIRE(pixels.front() == ExpandedColor(31U));
    }

    SECTION("Object-window sprites reveal layers through WINOUT's object field")
    {
        ArmRomBuilder builder;
        EmitRedBackgroundPixelOverBlue(builder, (1U << 12U) | (1U << 15U));
        builder.LoadLiteral(0U, windowRegistersAddress);
        builder.LoadLiteral(1U, 0x0100U); // Outside shows nothing; the object window shows BG0.
        builder.Emit(ArmRomBuilder::Strh(1U, 0U, 10U));
        builder.LoadLiteral(0U, videoRamAddress + 0x10020U);
        builder.LoadLiteral(1U, 1U);
        builder.Emit(ArmRomBuilder::Strh(1U, 0U)); // OBJ tile 1 has one opaque pixel.
        builder.LoadLiteral(0U, 0x07000000U);
        builder.LoadLiteral(1U, 0x0800U); // Object-window mode at the origin.
        builder.Emit(ArmRomBuilder::Strh(1U, 0U));
        builder.LoadLiteral(1U, 1U); // Tile 1.
        builder.Emit(ArmRomBuilder::Strh(1U, 0U, 4U));
        builder.EmitSelfBranch();

        const auto pixels = RunRom(builder, "gba-emulator-object-window.gba");
        // The window sprite is not drawn: BG0 shows through it.
        REQUIRE(pixels.front() == ExpandedColor(31U));
        // A transparent window-sprite pixel falls outside the window, where BG0 is hidden.
        REQUIRE(pixels[1] == ExpandedColor(blueColor));
    }
}

TEST_CASE("Background mosaic repeats the first pixel of each block")
{
    ArmRomBuilder builder;
    EmitRedBackgroundPixelOverBlue(builder, 0U);
    builder.LoadLiteral(0U, backgroundControlAddress);
    builder.LoadLiteral(1U, 0x0044U); // BG0 with mosaic enabled.
    builder.Emit(ArmRomBuilder::Strh(1U, 0U));
    builder.LoadLiteral(0U, 0x0400004CU);
    builder.LoadLiteral(1U, 0x0033U); // 4x4 blocks.
    builder.Emit(ArmRomBuilder::Strh(1U, 0U));
    builder.EmitSelfBranch();

    const auto pixels = RunRom(builder, "gba-emulator-background-mosaic.gba");
    REQUIRE(pixels[3] == ExpandedColor(31U));
    REQUIRE(pixels[3U * 240U + 3U] == ExpandedColor(31U));
    REQUIRE(pixels[4] == ExpandedColor(blueColor));
}

TEST_CASE("BIOS CpuSet copies words and reset applies forced blank")
{
    SECTION("CpuSet copies a work RAM word into video memory")
    {
        ArmRomBuilder builder;
        builder.EmitMode(3);
        builder.LoadLiteral(0, workRamAddress);
        builder.Emit(ArmRomBuilder::MovImmediate(3, 31));
        builder.Emit(ArmRomBuilder::Strh(3, 0));
        builder.LoadLiteral(1, videoRamAddress);
        builder.LoadLiteral(2, 0x04000001U); // One 32-bit CpuSet transfer.
        builder.Emit(0xEF0B0000U);           // SWI CpuSet.
        builder.EmitSelfBranch();
        const auto pixels = RunRom(builder, "gba-emulator-cpuset.gba");
        REQUIRE(pixels.front() == ExpandedColor(31));
    }
    SECTION("RegisterRamReset enables the forced blank color")
    {
        ArmRomBuilder builder;
        builder.EmitMode(3);
        builder.Emit(0xEF010000U); // SWI RegisterRamReset.
        builder.EmitSelfBranch();
        const auto pixels = RunRom(builder, "gba-emulator-register-ram-reset.gba");
        REQUIRE(pixels.front() == 0xFFFFFFFFU);
    }
    SECTION("CpuFastSet rounds the transfer count to a full block")
    {
        ArmRomBuilder builder;
        builder.EmitMode(3);
        builder.LoadLiteral(0, workRamAddress);
        builder.Emit(ArmRomBuilder::MovImmediate(3, 31));
        builder.Emit(ArmRomBuilder::Strh(3, 0));
        builder.LoadLiteral(1, videoRamAddress);
        builder.LoadLiteral(2, 1U);
        builder.Emit(0xEF0C0000U); // SWI CpuFastSet; GBA rounds 1 word up to 8.
        builder.EmitSelfBranch();
        const auto pixels = RunRom(builder, "gba-emulator-cpufastset.gba");
        REQUIRE(pixels.front() == ExpandedColor(31));
    }
}

TEST_CASE("Immediate 32-bit DMA copies work RAM to video RAM")
{
    ArmRomBuilder builder;
    builder.EmitMode(3);
    builder.LoadLiteral(4, workRamAddress);
    builder.Emit(ArmRomBuilder::MovImmediate(1, 31));
    builder.Emit(ArmRomBuilder::Strh(1, 4));
    builder.LoadLiteral(0, 0x040000D4U); // DMA channel 3 source address register.
    builder.LoadLiteral(1, workRamAddress);
    builder.Emit(ArmRomBuilder::StrWord(1, 0));
    builder.LoadLiteral(1, videoRamAddress);
    builder.Emit(ArmRomBuilder::StrWord(1, 0, 4));
    builder.Emit(ArmRomBuilder::MovImmediate(1, 1));
    builder.Emit(ArmRomBuilder::Strh(1, 0, 8));
    builder.LoadLiteral(1, 0xC400U); // Enable 32-bit DMA and request its completion IRQ.
    builder.Emit(ArmRomBuilder::Strh(1, 0, 10));
    builder.LoadLiteral(0U, 0x04000202U);
    builder.Emit(ArmRomBuilder::Ldrh(1U, 0U)); // IF keeps DMA3's bit until software clears it.
    builder.LoadLiteral(2U, videoRamAddress + 2U);
    builder.Emit(ArmRomBuilder::Strh(1U, 2U));
    builder.EmitSelfBranch();

    const auto pixels = RunRom(builder, "gba-emulator-dma3-immediate.gba");
    REQUIRE(pixels.front() == ExpandedColor(31));
    REQUIRE(pixels[1] == ExpandedColor(1U << 11U));
}

TEST_CASE("ARM STR PC stores the documented instruction address plus twelve")
{
    ArmRomBuilder builder;
    builder.EmitMode(3U);
    builder.LoadLiteral(0U, videoRamAddress);
    const auto storeAddress = builder.NextInstructionAddress();
    builder.Emit(0xE580F000U); // STR pc, [r0]
    builder.EmitSelfBranch();

    const auto pixels = RunRom(builder, "gba-emulator-arm-str-pc.gba");
    REQUIRE(pixels.front() == ExpandedColor(static_cast<std::uint16_t>(storeAddress + 12U)));
}

TEST_CASE("BIOS BitUnPack expands packed source units into destination words")
{
    constexpr std::size_t sourceOffset = 0x200U;
    constexpr std::size_t infoOffset = 0x210U;
    ArmRomBuilder builder;
    builder.EmitMode(3U);
    builder.WriteWord(sourceOffset, 0x000000AAU);    // Eight alternating one-bit source units.
    builder.WriteWord(infoOffset, 0x04010001U);      // 1 byte input, 1-bit to 4-bit units.
    builder.WriteWord(infoOffset + 4U, 0x80000001U); // Add one to zero and nonzero units.
    builder.LoadLiteral(0U, 0x08000000U + static_cast<std::uint32_t>(sourceOffset));
    builder.LoadLiteral(1U, videoRamAddress);
    builder.LoadLiteral(2U, 0x08000000U + static_cast<std::uint32_t>(infoOffset));
    builder.Emit(0xEF100000U); // SWI BitUnPack.
    builder.EmitSelfBranch();

    const auto pixels = RunRom(builder, "gba-emulator-bit-unpack.gba");
    REQUIRE(pixels.front() == ExpandedColor(0x2121U));
}

TEST_CASE("BIOS arithmetic services return quotient, remainder, and integer square root")
{
    SECTION("Signed division")
    {
        ArmRomBuilder builder;
        builder.EmitMode(3);
        builder.Emit(ArmRomBuilder::MovImmediate(0, 31));
        builder.Emit(ArmRomBuilder::MovImmediate(1, 5));
        builder.Emit(0xEF060000U); // SWI Div: quotient is 6, remainder is 1.
        builder.LoadLiteral(2, videoRamAddress);
        builder.Emit(ArmRomBuilder::Strh(0, 2));
        builder.EmitSelfBranch();
        const auto pixels = RunRom(builder, "gba-emulator-bios-div.gba");
        REQUIRE(pixels.front() == ExpandedColor(6));
    }
    SECTION("Square root")
    {
        ArmRomBuilder builder;
        builder.EmitMode(3);
        builder.Emit(ArmRomBuilder::MovImmediate(0, 81));
        builder.Emit(0xEF080000U); // SWI Sqrt returns 9 in r0.
        builder.Emit(0xE1A02000U); // MOV r2, r0.
        builder.LoadLiteral(0, videoRamAddress);
        builder.Emit(ArmRomBuilder::Strh(2, 0));
        builder.EmitSelfBranch();
        const auto pixels = RunRom(builder, "gba-emulator-bios-sqrt.gba");
        REQUIRE(pixels.front() == ExpandedColor(9));
    }
}

// Mode 3 shows each VRAM halfword as one pixel, so the first scanline exposes BIOS output.
void RequireLeadingHalfwords(const gba::memory::Vector<std::uint32_t>& pixels,
                             std::initializer_list<std::uint16_t> expected)
{
    std::size_t index = 0U;
    for (const auto value : expected)
    {
        INFO("halfword " << index);
        REQUIRE(pixels[index] == ExpandedColor(value));
        ++index;
    }
}

TEST_CASE("BIOS BgAffineSet builds background rotation and reference-point parameters")
{
    constexpr std::size_t sourceOffset = 0x200U;
    ArmRomBuilder builder;
    builder.EmitMode(3U);
    // Entry 0: no rotation at 1x scale. Texture center (64, 32) sits at screen (120, 80).
    builder.WriteWord(sourceOffset, 0x00004000U);
    builder.WriteWord(sourceOffset + 4U, 0x00002000U);
    builder.WriteHalfword(sourceOffset + 8U, 120U);
    builder.WriteHalfword(sourceOffset + 10U, 80U);
    builder.WriteHalfword(sourceOffset + 12U, 0x0100U);
    builder.WriteHalfword(sourceOffset + 14U, 0x0100U);
    builder.WriteHalfword(sourceOffset + 16U, 0x0000U);
    // Entry 1: a quarter turn with 2x X scale and 0.5x Y scale, centered at screen (8, 4).
    builder.WriteWord(sourceOffset + 20U, 0x00001000U);
    builder.WriteWord(sourceOffset + 24U, 0x00000800U);
    builder.WriteHalfword(sourceOffset + 28U, 8U);
    builder.WriteHalfword(sourceOffset + 30U, 4U);
    builder.WriteHalfword(sourceOffset + 32U, 0x0200U);
    builder.WriteHalfword(sourceOffset + 34U, 0x0080U);
    builder.WriteHalfword(sourceOffset + 36U, 0x4000U);
    builder.LoadLiteral(0U, 0x08000000U + static_cast<std::uint32_t>(sourceOffset));
    builder.LoadLiteral(1U, videoRamAddress);
    builder.Emit(ArmRomBuilder::MovImmediate(2U, 2U));
    builder.Emit(0xEF0E0000U); // SWI BgAffineSet.
    builder.EmitSelfBranch();

    const TemporaryRom rom(builder, "gba-emulator-bg-affine-set.gba");
    gba::EmulatorCore emulator;
    REQUIRE(emulator.Load(rom.Path().string()));
    emulator.RunFrame();
    emulator.RunFrame();

    REQUIRE(!emulator.Diagnostics().hasUnsupportedSoftwareInterrupt);
    RequireLeadingHalfwords(
        emulator.Pixels(),
        {
            // Entry 0: identity matrix; reference = (64 - 120, 32 - 80).
            0x0100U,
            0x0000U,
            0x0000U,
            0x0100U, // PA, PB, PC, PD
            0xC800U,
            0xFFFFU,
            0xD000U,
            0xFFFFU, // X = -56.0, Y = -48.0
                     // Entry 1: PB = -2.0 and PC = 0.5; reference = (16 + 8, 8 - 4).
            0x0000U,
            0xFE00U,
            0x0080U,
            0x0000U, // PA, PB, PC, PD
            0x1800U,
            0x0000U,
            0x0400U,
            0x0000U, // X = 24.0, Y = 4.0
        });
}

TEST_CASE("BIOS ObjAffineSet writes object matrices with the requested stride")
{
    constexpr std::size_t sourceOffset = 0x200U;
    ArmRomBuilder builder;
    builder.EmitMode(3U);
    builder.WriteHalfword(sourceOffset, 0x0100U);      // 1x X scale.
    builder.WriteHalfword(sourceOffset + 2U, 0x0100U); // 1x Y scale.
    builder.WriteHalfword(sourceOffset + 4U, 0x4000U); // Quarter turn.
    builder.LoadLiteral(0U, 0x08000000U + static_cast<std::uint32_t>(sourceOffset));
    builder.LoadLiteral(1U, videoRamAddress);
    builder.Emit(ArmRomBuilder::MovImmediate(2U, 1U));
    builder.Emit(ArmRomBuilder::MovImmediate(3U, 8U)); // OAM layout: parameters 8 bytes apart.
    builder.Emit(0xEF0F0000U);                         // SWI ObjAffineSet.
    builder.EmitSelfBranch();

    const auto pixels = RunRom(builder, "gba-emulator-obj-affine-set.gba");
    RequireLeadingHalfwords(pixels, {
                                        0x0000U,
                                        0x0000U,
                                        0x0000U,
                                        0x0000U, // PA = 0
                                        0xFF00U,
                                        0x0000U,
                                        0x0000U,
                                        0x0000U, // PB = -1.0
                                        0x0100U,
                                        0x0000U,
                                        0x0000U,
                                        0x0000U, // PC = 1.0
                                        0x0000U, // PD = 0
                                    });
}

TEST_CASE("Thumb arithmetic, multiply, conditional branch, and ARM interworking execute")
{
    ArmRomBuilder builder;
    builder.EmitMode(3);
    builder.LoadLiteral(0, videoRamAddress);
    builder.LoadLiteral(1, 0x08000041U);
    builder.Emit(0xE12FFF11U);          // BX r1 switches into Thumb state at offset 0x40.
    builder.WriteThumb(0x40U, 0x2105U); // MOV r1, #5.
    builder.WriteThumb(0x42U, 0x0049U); // LSL r1, r1, #1 -> 10.
    builder.WriteThumb(0x44U, 0x3105U); // ADD r1, #5 -> 15.
    builder.WriteThumb(0x46U, 0x2203U); // MOV r2, #3.
    builder.WriteThumb(0x48U, 0x4351U); // MUL r1, r2 -> 45.
    builder.WriteThumb(0x4AU, 0x292DU); // CMP r1, #45.
    builder.WriteThumb(0x4CU, 0xD000U); // BEQ to the store at 0x50.
    builder.WriteThumb(0x4EU, 0x2101U); // Must be skipped by BEQ.
    builder.WriteThumb(0x50U, 0x8001U); // STRH r1, [r0].
    builder.WriteThumb(0x52U, 0xE7FEU); // Loop forever.

    const auto pixels = RunRom(builder, "gba-emulator-thumb-arithmetic.gba");
    REQUIRE(pixels.front() == ExpandedColor(45));
}

TEST_CASE("Thumb three-register subtraction uses the encoded source and destination fields")
{
    ArmRomBuilder builder;
    EmitMode3AndVRAM(builder);
    builder.Emit(ArmRomBuilder::MovImmediate(1, 13));
    builder.Emit(ArmRomBuilder::MovImmediate(2, 5));
    builder.LoadLiteral(7, 0x08000041U);
    builder.Emit(0xE12FFF17U);          // BX r7 enters Thumb at offset 0x40.
    builder.WriteThumb(0x40U, 0x1A8BU); // SUBS r3, r1, r2 -> 8.
    builder.WriteThumb(0x42U, 0x8003U); // STRH r3, [r0].
    builder.WriteThumb(0x44U, 0xE7FEU); // B to self.

    const auto pixels = RunRom(builder, "gba-emulator-thumb-register-subtract.gba");
    REQUIRE(pixels.front() == ExpandedColor(8));
}

TEST_CASE("Thumb high-register moves and stack push/pop preserve values")
{
    ArmRomBuilder builder;
    builder.EmitMode(3);
    builder.LoadLiteral(0, videoRamAddress);
    builder.LoadLiteral(3, workRamAddress);
    builder.LoadLiteral(1, 0x08000041U);
    builder.Emit(0xE12FFF11U);
    builder.WriteThumb(0x40U, 0x211FU); // MOV r1, #31.
    builder.WriteThumb(0x42U, 0xB402U); // PUSH {r1}.
    builder.WriteThumb(0x44U, 0x2100U); // MOV r1, #0.
    builder.WriteThumb(0x46U, 0xBC04U); // POP {r2}.
    builder.WriteThumb(0x48U, 0x4613U); // MOV r3, r2.
    builder.WriteThumb(0x4AU, 0x8003U); // STRH r3, [r0].
    builder.WriteThumb(0x4CU, 0xE7FEU);

    const auto pixels = RunRom(builder, "gba-emulator-thumb-stack-highreg.gba");
    REQUIRE(pixels.front() == ExpandedColor(31));
}

TEST_CASE("Thumb register-offset and multiple transfers operate on work RAM")
{
    ArmRomBuilder builder;
    builder.EmitMode(3);
    builder.LoadLiteral(0, workRamAddress);
    builder.Emit(ArmRomBuilder::MovImmediate(1, 31));
    builder.Emit(0xE1A03000U); // MOV r3, r0; preserve the work RAM base for Thumb.
    builder.LoadLiteral(2, videoRamAddress);
    builder.LoadLiteral(7, 0x08000041U);
    builder.Emit(0xE12FFF17U);          // BX r7.
    builder.WriteThumb(0x40U, 0xC002U); // STMIA r0!, {r1}.
    builder.WriteThumb(0x42U, 0x4618U); // MOV r0, r3 (r3 initialized below).
    builder.WriteThumb(0x44U, 0xC802U); // LDMIA r0!, {r1}.
    builder.WriteThumb(0x46U, 0x4610U); // MOV r0, r2 (video memory base).
    builder.WriteThumb(0x48U, 0x8001U); // STRH r1, [r0].
    builder.WriteThumb(0x4AU, 0xE7FEU);

    const auto pixels = RunRom(builder, "gba-emulator-thumb-multiple.gba");
    REQUIRE(pixels.front() == ExpandedColor(31));
}

TEST_CASE("Thumb immediate memory transfers and signed register-offset loads work")
{
    SECTION("Immediate byte, halfword, word, and SP-relative transfers")
    {
        ArmRomBuilder builder;
        BeginThumbWorkRamProgram(builder);
        builder.WriteThumb(0x40U, 0x6041U); // STR r1, [r0, #4].
        builder.WriteThumb(0x42U, 0x2100U); // Clear r1 before reloading the word.
        builder.WriteThumb(0x44U, 0x6841U); // LDR r1, [r0, #4].
        builder.WriteThumb(0x46U, 0x4610U); // MOV r0, r2 (video memory).
        builder.WriteThumb(0x48U, 0x8001U); // STRH r1, [r0].
        builder.WriteThumb(0x4AU, 0xE7FEU);
        const auto pixels = RunRom(builder, "gba-emulator-thumb-immediate-memory.gba");
        REQUIRE(pixels.front() == ExpandedColor(31));
    }
    SECTION("Byte loads and stores")
    {
        ArmRomBuilder builder;
        BeginThumbWorkRamProgram(builder);
        builder.WriteThumb(0x40U, 0x7041U); // STRB r1, [r0, #1].
        builder.WriteThumb(0x42U, 0x2100U);
        builder.WriteThumb(0x44U, 0x7841U); // LDRB r1, [r0, #1].
        builder.WriteThumb(0x46U, 0x4610U);
        builder.WriteThumb(0x48U, 0x8001U);
        builder.WriteThumb(0x4AU, 0xE7FEU);
        const auto pixels = RunRom(builder, "gba-emulator-thumb-byte-immediate.gba");
        REQUIRE(pixels.front() == ExpandedColor(31));
    }
    SECTION("Halfword loads and stores")
    {
        ArmRomBuilder builder;
        BeginThumbWorkRamProgram(builder);
        builder.WriteThumb(0x40U, 0x8041U); // STRH r1, [r0, #2].
        builder.WriteThumb(0x42U, 0x2100U);
        builder.WriteThumb(0x44U, 0x8841U); // LDRH r1, [r0, #2].
        builder.WriteThumb(0x46U, 0x4610U);
        builder.WriteThumb(0x48U, 0x8001U);
        builder.WriteThumb(0x4AU, 0xE7FEU);
        const auto pixels = RunRom(builder, "gba-emulator-thumb-halfword-immediate.gba");
        REQUIRE(pixels.front() == ExpandedColor(31));
    }
    SECTION("Stack-relative word loads and stores")
    {
        ArmRomBuilder builder;
        BeginThumbWorkRamProgram(builder);
        builder.WriteThumb(0x40U, 0x9101U); // STR r1, [sp, #4].
        builder.WriteThumb(0x42U, 0x2100U);
        builder.WriteThumb(0x44U, 0x9901U); // LDR r1, [sp, #4].
        builder.WriteThumb(0x46U, 0x4610U);
        builder.WriteThumb(0x48U, 0x8001U);
        builder.WriteThumb(0x4AU, 0xE7FEU);
        const auto pixels = RunRom(builder, "gba-emulator-thumb-stack-relative.gba");
        REQUIRE(pixels.front() == ExpandedColor(31));
    }
    SECTION("Signed register-offset byte and halfword loads")
    {
        ArmRomBuilder builder;
        builder.EmitMode(3);
        builder.LoadLiteral(0, workRamAddress);
        builder.LoadLiteral(1, 0x000080FFU);
        builder.Emit(ArmRomBuilder::Strh(1, 0));
        builder.LoadLiteral(4, 0);
        builder.LoadLiteral(2, videoRamAddress);
        builder.LoadLiteral(7, 0x08000041U);
        builder.Emit(0xE12FFF17U);
        builder.WriteThumb(0x40U, 0x5705U); // LDRSB r5, [r0, r4].
        builder.WriteThumb(0x42U, 0x4610U); // MOV r0, r2.
        builder.WriteThumb(0x44U, 0x8005U); // STRH r5, [r0].
        builder.WriteThumb(0x46U, 0xE7FEU);
        const auto pixels = RunRom(builder, "gba-emulator-thumb-signed-register-memory.gba");
        REQUIRE(pixels.front() == ExpandedColor(0xFFFFU));
    }
    SECTION("Signed register-offset halfword loads")
    {
        ArmRomBuilder builder;
        builder.EmitMode(3);
        builder.LoadLiteral(0, workRamAddress);
        builder.LoadLiteral(1, 0x000080FFU);
        builder.Emit(ArmRomBuilder::Strh(1, 0));
        builder.LoadLiteral(4, 0);
        builder.LoadLiteral(2, videoRamAddress);
        builder.LoadLiteral(7, 0x08000041U);
        builder.Emit(0xE12FFF17U);
        builder.WriteThumb(0x40U, 0x5F05U); // LDRSH r5, [r0, r4].
        builder.WriteThumb(0x42U, 0x4610U);
        builder.WriteThumb(0x44U, 0x8005U);
        builder.WriteThumb(0x46U, 0xE7FEU);
        const auto pixels = RunRom(builder, "gba-emulator-thumb-signed-halfword.gba");
        REQUIRE(pixels.front() == ExpandedColor(0x80FFU));
    }
}

TEST_CASE("Thumb PC-relative literal load reads cartridge data")
{
    ArmRomBuilder builder;
    builder.EmitMode(3);
    builder.LoadLiteral(2, videoRamAddress);
    builder.LoadLiteral(7, 0x08000041U);
    builder.Emit(0xE12FFF17U);
    const auto thumbLiteralOffset = builder.AddLiteral(31U);
    const auto thumbLiteralImmediate =
        static_cast<std::uint16_t>((thumbLiteralOffset - 0x44U) / 4U);
    builder.WriteThumb(0x40U, static_cast<std::uint16_t>(0x4800U | thumbLiteralImmediate));
    builder.WriteThumb(0x42U, 0x4601U); // MOV r1, r0.
    builder.WriteThumb(0x44U, 0x4610U); // MOV r0, r2.
    builder.WriteThumb(0x46U, 0x8001U); // STRH r1, [r0].
    builder.WriteThumb(0x48U, 0xE7FEU);
    const auto pixels = RunRom(builder, "gba-emulator-thumb-literal.gba");
    REQUIRE(pixels.front() == ExpandedColor(31));
}

TEST_CASE("Thumb BIOS software interrupt copies memory through CpuSet")
{
    ArmRomBuilder builder;
    builder.EmitMode(3);
    builder.LoadLiteral(0, workRamAddress);
    builder.Emit(ArmRomBuilder::MovImmediate(3, 31));
    builder.Emit(ArmRomBuilder::Strh(3, 0));
    builder.LoadLiteral(1, videoRamAddress);
    builder.LoadLiteral(2, 0x04000001U);
    builder.LoadLiteral(7, 0x08000041U);
    builder.Emit(0xE12FFF17U);
    builder.WriteThumb(0x40U, 0xDF0BU); // SWI CpuSet.
    builder.WriteThumb(0x42U, 0xE7FEU);

    const auto pixels = RunRom(builder, "gba-emulator-thumb-cpuset.gba");
    REQUIRE(pixels.front() == ExpandedColor(31));
}

TEST_CASE("Thumb long branch with link returns to the instruction after the call")
{
    ArmRomBuilder builder;
    builder.EmitMode(3);
    builder.LoadLiteral(0, videoRamAddress);
    builder.LoadLiteral(7, 0x08000041U);
    builder.Emit(0xE12FFF17U);
    builder.WriteThumb(0x40U, 0xF000U); // BL high half, zero high displacement.
    builder.WriteThumb(0x42U, 0xF802U); // BL low half branches to the function at 0x48.
    builder.WriteThumb(0x44U, 0x8001U); // Return address stores the function result.
    builder.WriteThumb(0x46U, 0xE7FEU);
    builder.WriteThumb(0x48U, 0x211FU); // MOV r1, #31.
    builder.WriteThumb(0x4AU, 0x4770U); // BX lr.

    const auto pixels = RunRom(builder, "gba-emulator-thumb-bl.gba");
    REQUIRE(pixels.front() == ExpandedColor(31));
}

TEST_CASE("Thumb register arithmetic, right shift, and logical operations return expected values")
{
    ArmRomBuilder builder;
    builder.EmitMode(3);
    builder.LoadLiteral(0, videoRamAddress);
    builder.LoadLiteral(7, 0x08000041U);
    builder.Emit(0xE12FFF17U);
    builder.WriteThumb(0x40U, 0x211FU); // MOV r1, #31.
    builder.WriteThumb(0x42U, 0x0849U); // LSR r1, r1, #1 -> 15.
    builder.WriteThumb(0x44U, 0x2203U); // MOV r2, #3.
    builder.WriteThumb(0x46U, 0x1889U); // ADD r1, r2 -> 18.
    builder.WriteThumb(0x48U, 0x1C89U); // SUB r1, r2 -> 15.
    builder.WriteThumb(0x4AU, 0x4051U); // EOR r1, r2 -> 12.
    builder.WriteThumb(0x4CU, 0x4311U); // ORR r1, r2 -> 15.
    builder.WriteThumb(0x4EU, 0x4391U); // BIC r1, r2 -> 12.
    builder.WriteThumb(0x50U, 0x43D1U); // MVN r1, r2 -> low bits 28.
    builder.WriteThumb(0x52U, 0x3901U); // SUB r1, #1.
    builder.WriteThumb(0x54U, 0x8001U);
    builder.WriteThumb(0x56U, 0xE7FEU);

    const auto pixels = RunRom(builder, "gba-emulator-thumb-register-alu.gba");
    REQUIRE(pixels.front() == ExpandedColor(0xFFFB));
}

TEST_CASE("Thumb high-register add, compare, and move use high-register operands")
{
    ArmRomBuilder builder;
    builder.EmitMode(3);
    builder.LoadLiteral(0, videoRamAddress);
    builder.LoadLiteral(7, 0x08000041U);
    builder.Emit(0xE12FFF17U);
    builder.WriteThumb(0x40U, 0x2105U); // MOV r1, #5.
    builder.WriteThumb(0x42U, 0x2203U); // MOV r2, #3.
    builder.WriteThumb(0x44U, 0x4411U); // ADD r1, r2 -> 8.
    builder.WriteThumb(0x46U, 0x4511U); // CMP r1, r2.
    builder.WriteThumb(0x48U, 0x460BU); // MOV r3, r1.
    builder.WriteThumb(0x4AU, 0x8003U); // STRH r3, [r0].
    builder.WriteThumb(0x4CU, 0xE7FEU);

    const auto pixels = RunRom(builder, "gba-emulator-thumb-high-register.gba");
    REQUIRE(pixels.front() == ExpandedColor(8));
}

TEST_CASE("Thumb stack adjustment and SP-relative address generation produce valid pointers")
{
    ArmRomBuilder builder;
    builder.EmitMode(3);
    builder.LoadLiteral(2, videoRamAddress);
    builder.LoadLiteral(7, 0x08000041U);
    builder.Emit(0xE12FFF17U);
    builder.WriteThumb(0x40U, 0xB081U); // SUB sp, #4.
    builder.WriteThumb(0x42U, 0xA900U); // ADD r1, sp, #0.
    builder.WriteThumb(0x44U, 0xB001U); // ADD sp, #4.
    builder.WriteThumb(0x46U, 0x4610U); // MOV r0, r2.
    builder.WriteThumb(0x48U, 0x8001U); // STRH r1, [r0].
    builder.WriteThumb(0x4AU, 0xE7FEU);

    const auto pixels = RunRom(builder, "gba-emulator-thumb-stack-pointer.gba");
    REQUIRE(pixels.front() == ExpandedColor(0x7EFCU));
}

TEST_CASE("ARM CMN updates flags without writing its destination register")
{
    ArmRomBuilder builder;
    builder.EmitMode(3);
    builder.LoadLiteral(1, videoRamAddress);
    builder.LoadLiteral(3, 0xFFFFFFFFU);
    builder.Emit(0xE3730001U); // CMN r3, #1 -> Z=1 and C=1.
    builder.Emit(0x13A0001FU); // MOVNE r0, #31; must be skipped.
    builder.Emit(0x03A00007U); // MOVEQ r0, #7; must execute.
    builder.Emit(ArmRomBuilder::Strh(0, 1));
    builder.EmitSelfBranch();

    const auto pixels = RunRom(builder, "gba-emulator-arm-cmn.gba");
    REQUIRE(pixels.front() == ExpandedColor(7U));
}

TEST_CASE("VCOUNT advances through visible scanlines and reaches VBlank")
{
    ArmRomBuilder builder;
    builder.EmitMode(3);
    builder.LoadLiteral(0, 0x04000006U);
    builder.LoadLiteral(1, videoRamAddress);
    builder.Emit(0xE1D020B0U);               // LDRH r2, [r0] -> VCOUNT.
    builder.Emit(0xE35200A0U);               // CMP r2, #160.
    builder.Emit(0x1AFFFFFCU);               // BNE back to the VCOUNT read.
    builder.Emit(ArmRomBuilder::Strh(2, 1)); // Preserve the first VBlank line in VRAM.
    builder.EmitSelfBranch();

    const auto pixels = RunRom(builder, "gba-emulator-vcount.gba");
    REQUIRE(pixels.front() == ExpandedColor(160U));
}

TEST_CASE("DISPSTAT clears the VBlank flag on the final scanline")
{
    ArmRomBuilder builder;
    builder.EmitMode(3U);
    builder.LoadLiteral(0U, 0x04000006U);
    builder.LoadLiteral(1U, 0x04000004U);
    builder.LoadLiteral(3U, videoRamAddress);
    builder.Emit(0xE1D020B0U); // LDRH r2, [r0] reads VCOUNT.
    builder.Emit(0xE35200E3U); // CMP r2, #227.
    builder.Emit(0x1AFFFFFCU); // Wait until the final (non-VBlank) line.
    builder.Emit(0xE1D120B0U); // LDRH r2, [r1] reads DISPSTAT.
    builder.Emit(0xE2022001U); // Keep only DISPSTAT's VBlank flag.
    builder.Emit(ArmRomBuilder::Strh(2U, 3U));
    builder.EmitSelfBranch();

    const auto pixels = RunRom(builder, "gba-emulator-dispstat-vblank-end.gba");
    REQUIRE(pixels.front() == ExpandedColor(0U));
}

TEST_CASE("VBlank timed DMA copies data when the visible frame ends")
{
    constexpr std::uint32_t dma3Source = 0x040000D4U;
    constexpr std::uint32_t dma3Destination = 0x040000D8U;
    constexpr std::uint32_t dma3CountControl = 0x040000DCU;
    constexpr std::size_t sourceOffset = 0x200U;
    ArmRomBuilder builder;
    builder.EmitMode(3U);
    builder.WriteWord(sourceOffset, 0x00007FFFU);
    builder.LoadLiteral(0U, dma3Source);
    builder.LoadLiteral(1U, 0x08000000U + static_cast<std::uint32_t>(sourceOffset));
    builder.Emit(ArmRomBuilder::StrWord(1U, 0U));
    builder.LoadLiteral(0U, dma3Destination);
    builder.LoadLiteral(1U, videoRamAddress);
    builder.Emit(ArmRomBuilder::StrWord(1U, 0U));
    builder.LoadLiteral(0U, dma3CountControl);
    builder.LoadLiteral(1U, 0x94000001U); // Enable 32-bit DMA3 on VBlank, one word.
    builder.Emit(ArmRomBuilder::StrWord(1U, 0U));
    builder.EmitSelfBranch();

    const TemporaryRom rom(builder, "gba-emulator-vblank-dma.gba");
    gba::EmulatorCore emulator;
    REQUIRE(emulator.Load(rom.Path().string()));
    emulator.RunFrame();
    emulator.RunFrame(); // The DMA runs after line 0 is drawn, so it shows in the next frame.

    REQUIRE(emulator.Pixels().front() == ExpandedColor(0x7FFFU));
}

TEST_CASE("HBlank timed DMA copies data during scanline blanking")
{
    constexpr std::uint32_t dma3Source = 0x040000D4U;
    constexpr std::uint32_t dma3Destination = 0x040000D8U;
    constexpr std::uint32_t dma3CountControl = 0x040000DCU;
    constexpr std::size_t sourceOffset = 0x200U;
    ArmRomBuilder builder;
    builder.EmitMode(3U);
    builder.WriteWord(sourceOffset, 0x00007FFFU);
    builder.LoadLiteral(0U, dma3Source);
    builder.LoadLiteral(1U, 0x08000000U + static_cast<std::uint32_t>(sourceOffset));
    builder.Emit(ArmRomBuilder::StrWord(1U, 0U));
    builder.LoadLiteral(0U, dma3Destination);
    builder.LoadLiteral(1U, videoRamAddress);
    builder.Emit(ArmRomBuilder::StrWord(1U, 0U));
    builder.LoadLiteral(0U, dma3CountControl);
    builder.LoadLiteral(1U, 0xA4000001U); // Enable 32-bit DMA3 on HBlank, one word.
    builder.Emit(ArmRomBuilder::StrWord(1U, 0U));
    builder.EmitSelfBranch();

    const TemporaryRom rom(builder, "gba-emulator-hblank-dma.gba");
    gba::EmulatorCore emulator;
    REQUIRE(emulator.Load(rom.Path().string()));
    emulator.RunFrame();
    emulator.RunFrame(); // The DMA runs after line 0 is drawn, so it shows in the next frame.

    REQUIRE(emulator.Pixels().front() == ExpandedColor(0x7FFFU));
}

TEST_CASE("Repeating HBlank DMA transfers on successive scanlines")
{
    constexpr std::uint32_t dma3Source = 0x040000D4U;
    constexpr std::uint32_t dma3Destination = 0x040000D8U;
    constexpr std::uint32_t dma3CountControl = 0x040000DCU;
    constexpr std::size_t sourceOffset = 0x200U;
    ArmRomBuilder builder;
    builder.EmitMode(3U);
    builder.WriteWord(sourceOffset, 0x00007FFFU);
    builder.WriteWord(sourceOffset + 4U, 0x000003E0U);
    builder.LoadLiteral(0U, dma3Source);
    builder.LoadLiteral(1U, 0x08000000U + static_cast<std::uint32_t>(sourceOffset));
    builder.Emit(ArmRomBuilder::StrWord(1U, 0U));
    builder.LoadLiteral(0U, dma3Destination);
    builder.LoadLiteral(1U, videoRamAddress);
    builder.Emit(ArmRomBuilder::StrWord(1U, 0U));
    builder.LoadLiteral(0U, dma3CountControl);
    builder.LoadLiteral(1U, 0xA6000001U); // Repeat one 32-bit transfer on every HBlank.
    builder.Emit(ArmRomBuilder::StrWord(1U, 0U));
    builder.EmitSelfBranch();

    const TemporaryRom rom(builder, "gba-emulator-hblank-dma-repeat.gba");
    gba::EmulatorCore emulator;
    REQUIRE(emulator.Load(rom.Path().string()));
    emulator.RunFrame();
    emulator.RunFrame(); // The DMA runs after line 0 is drawn, so it shows in the next frame.

    REQUIRE(emulator.Pixels()[0] == ExpandedColor(0x7FFFU));
    REQUIRE(emulator.Pixels()[2] == ExpandedColor(0x03E0U));
}

TEST_CASE("BIOS LZ77 VRAM decompression writes decompressed halfwords")
{
    ArmRomBuilder builder;
    builder.EmitMode(3);
    builder.LoadLiteral(0, 0x08000200U);
    builder.LoadLiteral(1, videoRamAddress);
    builder.Emit(0xEF120000U); // SWI LZ77UnCompVram.
    builder.EmitSelfBranch();
    builder.WriteWord(0x200U, 0x00000210U); // LZ77 header: two output bytes.
    builder.WriteWord(0x204U, 0x00123400U); // One literal run: 0x34, 0x12.

    const auto pixels = RunRom(builder, "gba-emulator-lz77-vram.gba");
    REQUIRE(pixels.front() == ExpandedColor(0x1234U));
}

TEST_CASE("Diagnostics identify an unimplemented BIOS software interrupt")
{
    ArmRomBuilder builder;
    builder.Emit(0xEF090000U); // SWI ArcTan is not implemented yet.
    builder.EmitSelfBranch();
    const TemporaryRom rom(builder, "gba-emulator-unimplemented-swi.gba");
    gba::EmulatorCore emulator;
    REQUIRE(emulator.Load(rom.Path().string()));

    emulator.RunInstructions(2U);

    const auto diagnostics = emulator.Diagnostics();
    REQUIRE(diagnostics.hasUnsupportedSoftwareInterrupt);
    REQUIRE(diagnostics.unsupportedSoftwareInterruptAddress == 0x080000C0U);
    REQUIRE(diagnostics.unsupportedSoftwareInterruptNumber == 0x09U);
}

TEST_CASE("BIOS run-length VRAM decompression repeats the encoded byte")
{
    ArmRomBuilder builder;
    builder.EmitMode(3);
    builder.LoadLiteral(0, 0x08000200U);
    builder.LoadLiteral(1, videoRamAddress);
    builder.Emit(0xEF150000U); // SWI RLUnCompVram.
    builder.EmitSelfBranch();
    builder.WriteWord(0x200U, 0x000230U);   // RLE header: two output bytes.
    builder.WriteWord(0x204U, 0x00001F80U); // Repeat byte 0x1F at least twice.

    const auto pixels = RunRom(builder, "gba-emulator-rle-vram.gba");
    REQUIRE(pixels.front() == ExpandedColor(0x1F1FU));
}

TEST_CASE("BIOS HuffUnComp decodes 8-bit data through a multi-level tree")
{
    // Codes: 0 -> 'A', 10 -> 'B', 11 -> 'C'. The tree table is padded to 8 bytes so the
    // bitstream stays word-aligned, as real encoders do.
    ArmRomBuilder builder;
    builder.EmitMode(3U);
    builder.LoadLiteral(0U, 0x08000200U);
    builder.LoadLiteral(1U, videoRamAddress);
    builder.Emit(0xEF130000U); // SWI HuffUnComp.
    builder.EmitSelfBranch();
    builder.WriteWord(0x200U, 0x00000428U); // 8-bit units, Huffman, four output bytes.
    // Bytes 0x204-0x207: table size byte 3 (8 bytes), root 0x80, 'A', and node 0xC0. The
    // root's child 0 at 0x206 is data; child 1 at 0x207 is a node with offset 0, so its data
    // children sit at 0x208 ('B') and 0x209 ('C').
    builder.WriteWord(0x204U, 0xC0418003U);
    builder.WriteWord(0x208U, 0x00004342U);
    builder.WriteWord(0x20CU, 0x58000000U); // Bits 0 10 11 0: A, B, C, A.

    const TemporaryRom rom(builder, "gba-emulator-huffman-8bit.gba");
    gba::EmulatorCore emulator;
    REQUIRE(emulator.Load(rom.Path().string()));
    emulator.RunFrame();
    emulator.RunFrame();

    REQUIRE(!emulator.Diagnostics().hasUnsupportedSoftwareInterrupt);
    const auto& pixels = emulator.Pixels();
    REQUIRE(pixels[0] == ExpandedColor(0x4241U)); // 'A', 'B'
    REQUIRE(pixels[1] == ExpandedColor(0x4143U)); // 'C', 'A'
}

TEST_CASE("BIOS HuffUnComp packs 4-bit data from the lowest nibble up")
{
    ArmRomBuilder builder;
    builder.EmitMode(3U);
    builder.LoadLiteral(0U, 0x08000200U);
    builder.LoadLiteral(1U, videoRamAddress);
    builder.Emit(0xEF130000U); // SWI HuffUnComp.
    builder.EmitSelfBranch();
    builder.WriteWord(0x200U, 0x00000424U); // 4-bit units, Huffman, four output bytes.
    // Table size byte 1 (4 bytes); the root (0xC0) has data children 3 (bit 0) and 5 (bit 1).
    builder.WriteWord(0x204U, 0x0503C001U);
    builder.WriteWord(0x208U, 0x9D000000U); // Bits 1 0 0 1 1 1 0 1: nibbles 5 3 3 5 5 5 3 5.

    const auto pixels = RunRom(builder, "gba-emulator-huffman-4bit.gba");
    REQUIRE(pixels[0] == ExpandedColor(0x5335U));
    REQUIRE(pixels[1] == ExpandedColor(0x5355U));
}

TEST_CASE("BIOS Halt services the registered ARM VBlank interrupt handler")
{
    constexpr std::uint32_t interruptHandlerPointerAddress = 0x03007FFCU;
    ArmRomBuilder builder;
    builder.EmitMode(3);
    builder.LoadLiteral(0, 0x04000200U); // Enable the VBlank interrupt in IE.
    builder.LoadLiteral(1, 1U);
    builder.Emit(ArmRomBuilder::Strh(1, 0));
    builder.LoadLiteral(0, 0x04000004U); // Enable the VBlank interrupt in DISPSTAT.
    builder.LoadLiteral(1, 8U);
    builder.Emit(ArmRomBuilder::Strh(1, 0));
    builder.LoadLiteral(0, 0x04000208U); // Enable interrupt delivery in IME.
    builder.LoadLiteral(1, 1U);
    builder.Emit(ArmRomBuilder::Strh(1, 0));
    builder.LoadLiteral(0, interruptHandlerPointerAddress);
    builder.LoadLiteral(1, 0x08000100U);
    builder.Emit(ArmRomBuilder::StrWord(1, 0));
    builder.Emit(0xEF020000U); // SWI Halt waits for the next interrupt.
    builder.EmitSelfBranch();
    builder.WriteWord(0x100U, 0xE3A02001U);                 // IRQ callback: MOV r2, #1.
    builder.WriteWord(0x104U, 0xE59F3004U);                 // LDR r3, [pc, #4] -> VRAM.
    builder.WriteWord(0x108U, ArmRomBuilder::Strh(2U, 3U)); // Draw from inside the callback.
    builder.WriteWord(0x10CU, 0xE12FFF1EU);                 // BX lr.
    builder.WriteWord(0x110U, videoRamAddress);

    const TemporaryRom rom(builder, "gba-emulator-vblank-irq.gba");
    gba::EmulatorCore emulator;
    REQUIRE(emulator.Load(rom.Path().string()));
    emulator.RunFrame();
    emulator.RunFrame();

    REQUIRE(emulator.Pixels().front() == ExpandedColor(1U));
}

TEST_CASE("Interrupts are taken on time during a long BIOS call")
{
    // A CpuFastSet fill of all of EWRAM takes longer than a frame. As on hardware, where the BIOS
    // keeps the caller's interrupts enabled, the VBlank handler must run when VBlank starts, not
    // after the copy.
    constexpr std::uint32_t interruptHandlerPointerAddress = 0x03007FFCU;
    ArmRomBuilder builder;
    builder.EmitMode(3);
    builder.LoadLiteral(0, 0x04000200U); // Enable the VBlank interrupt in IE.
    builder.LoadLiteral(1, 1U);
    builder.Emit(ArmRomBuilder::Strh(1, 0));
    builder.LoadLiteral(0, 0x04000004U); // Enable the VBlank interrupt in DISPSTAT.
    builder.LoadLiteral(1, 8U);
    builder.Emit(ArmRomBuilder::Strh(1, 0));
    builder.LoadLiteral(0, 0x04000208U); // Enable interrupt delivery in IME.
    builder.LoadLiteral(1, 1U);
    builder.Emit(ArmRomBuilder::Strh(1, 0));
    builder.LoadLiteral(0, interruptHandlerPointerAddress);
    builder.LoadLiteral(1, 0x08000200U); // The callback sits past the main code.
    builder.Emit(ArmRomBuilder::StrWord(1, 0));
    builder.LoadLiteral(0, 0x03000100U); // Fill from a zero word in IWRAM...
    builder.LoadLiteral(1, 0x02000000U); // ...over EWRAM...
    builder.LoadLiteral(2, 0x01010000U); // ...with a fixed source, 0x10000 words.
    builder.Emit(0xEF0C0000U);           // SWI CpuFastSet.
    builder.LoadLiteral(0, 0x04000208U); // Stop interrupts once the call returns.
    builder.LoadLiteral(1, 0U);
    builder.Emit(ArmRomBuilder::Strh(1, 0));
    builder.EmitSelfBranch();
    builder.WriteWord(0x200U, 0xE59F0018U);                 // IRQ callback: LDR r0, VCOUNT.
    builder.WriteWord(0x204U, ArmRomBuilder::Ldrh(1U, 0U)); // Read the current line.
    builder.WriteWord(0x208U, 0xE59F0014U);                 // LDR r0, VRAM.
    builder.WriteWord(0x20CU, ArmRomBuilder::Strh(1U, 0U)); // Draw it as the first pixel.
    builder.WriteWord(0x210U, 0xE59F0010U);                 // LDR r0, IF.
    builder.WriteWord(0x214U, ArmRomBuilder::MovImmediate(1U, 1U));
    builder.WriteWord(0x218U, ArmRomBuilder::Strh(1U, 0U)); // Acknowledge VBlank.
    builder.WriteWord(0x21CU, 0xE12FFF1EU);                 // BX lr.
    builder.WriteWord(0x220U, 0x04000006U);
    builder.WriteWord(0x224U, videoRamAddress);
    builder.WriteWord(0x228U, 0x04000202U);

    const TemporaryRom rom(builder, "gba-emulator-bios-call-interrupt.gba");
    gba::EmulatorCore emulator;
    REQUIRE(emulator.Load(rom.Path().string()));
    for (int frame = 0; frame < 4; ++frame)
    {
        emulator.RunFrame();
    }

    // VBlank starts at line 160.
    REQUIRE(emulator.Pixels().front() == ExpandedColor(160U));
}

TEST_CASE("Keypad input services the registered ARM keypad interrupt handler")
{
    constexpr std::uint32_t interruptHandlerPointerAddress = 0x03007FFCU;
    constexpr std::uint32_t keypadControlAddress = 0x04000132U;
    constexpr std::uint32_t interruptEnableAddress = 0x04000200U;
    constexpr std::uint32_t interruptMasterEnableAddress = 0x04000208U;
    ArmRomBuilder builder;
    EmitMode3AndVRAM(builder);
    builder.LoadLiteral(0U, interruptEnableAddress);
    builder.LoadLiteral(1U, 1U << 12U);
    builder.Emit(ArmRomBuilder::Strh(1U, 0U));
    builder.LoadLiteral(0U, keypadControlAddress);
    builder.LoadLiteral(1U, 0x4001U); // Enable an IRQ when A is pressed.
    builder.Emit(ArmRomBuilder::Strh(1U, 0U));
    builder.LoadLiteral(0U, interruptMasterEnableAddress);
    builder.Emit(ArmRomBuilder::Strh(1U, 0U));
    builder.LoadLiteral(0U, interruptHandlerPointerAddress);
    builder.LoadLiteral(1U, 0x08000100U);
    builder.Emit(ArmRomBuilder::StrWord(1U, 0U));
    builder.EmitSelfBranch();
    builder.WriteWord(0x100U, 0xE3A02001U);                 // IRQ callback: MOV r2, #1.
    builder.WriteWord(0x104U, 0xE59F3004U);                 // LDR r3, [pc, #4] -> VRAM.
    builder.WriteWord(0x108U, ArmRomBuilder::Strh(2U, 3U)); // Draw from inside the callback.
    builder.WriteWord(0x10CU, 0xE12FFF1EU);                 // BX lr.
    builder.WriteWord(0x110U, videoRamAddress);

    const TemporaryRom rom(builder, "gba-emulator-keypad-irq.gba");
    gba::EmulatorCore emulator;
    REQUIRE(emulator.Load(rom.Path().string()));
    emulator.RunFrame();
    REQUIRE(emulator.Pixels().front() == 0xFF000000U);

    emulator.SetKeys(1U);
    emulator.RunFrame();
    REQUIRE(emulator.Pixels().front() == ExpandedColor(1U));
}

TEST_CASE("BIOS VBlankIntrWait resumes when the requested flag is set")
{
    ArmRomBuilder builder;
    EmitMode3AndVRAM(builder);
    builder.LoadLiteral(0U, 0x04000200U); // Enable the VBlank interrupt in IE.
    builder.Emit(ArmRomBuilder::MovImmediate(1U, 1U));
    builder.Emit(ArmRomBuilder::Strh(1U, 0U));
    builder.LoadLiteral(0U, 0x04000004U); // Enable the VBlank interrupt in DISPSTAT.
    builder.Emit(ArmRomBuilder::MovImmediate(1U, 8U));
    builder.Emit(ArmRomBuilder::Strh(1U, 0U));
    builder.LoadLiteral(0U, 0x03007FFCU);
    builder.LoadLiteral(1U, 0x08000180U);
    builder.Emit(ArmRomBuilder::StrWord(1U, 0U));
    builder.Emit(0xEF050000U); // SWI VBlankIntrWait.
    builder.LoadLiteral(0U, videoRamAddress);
    builder.Emit(ArmRomBuilder::MovImmediate(1U, 31U));
    builder.Emit(ArmRomBuilder::Strh(1U, 0U));
    builder.EmitSelfBranch();

    // As on hardware, IntrWait ends only after the IRQ handler acknowledges the interrupt in IF
    // and records it in the BIOS check flags at 0x03007FF8.
    builder.WriteWord(0x180U, 0xE3A01001U);                 // MOV r1, #1
    builder.WriteWord(0x184U, 0xE59F200CU);                 // LDR r2, [pc, #12] -> IF.
    builder.WriteWord(0x188U, ArmRomBuilder::Strh(1U, 2U)); // Acknowledge VBlank.
    builder.WriteWord(0x18CU, 0xE59F2008U);                 // LDR r2, [pc, #8] -> BIOS flags.
    builder.WriteWord(0x190U, ArmRomBuilder::Strh(1U, 2U)); // Report VBlank to IntrWait.
    builder.WriteWord(0x194U, 0xE12FFF1EU);                 // BX lr
    builder.WriteWord(0x198U, 0x04000202U);
    builder.WriteWord(0x19CU, 0x03007FF8U);

    const TemporaryRom rom(builder, "gba-emulator-vblank-intr-wait.gba");
    gba::EmulatorCore emulator;
    REQUIRE(emulator.Load(rom.Path().string()));
    emulator.RunFrame();
    REQUIRE(emulator.Pixels().front() == 0xFF000000U);
    emulator.RunFrame();
    REQUIRE(emulator.Pixels().front() == ExpandedColor(31U));
}

TEST_CASE("BIOS IntrWait accepts an existing BIOS interrupt check flag")
{
    constexpr std::uint32_t biosInterruptFlags = 0x03007FF8U;
    ArmRomBuilder builder;
    builder.LoadLiteral(0U, biosInterruptFlags);
    builder.LoadLiteral(1U, 1U);
    builder.Emit(ArmRomBuilder::StrWord(1U, 0U));
    builder.Emit(ArmRomBuilder::MovImmediate(0U, 0U));
    builder.Emit(ArmRomBuilder::MovImmediate(1U, 1U));
    builder.Emit(0xEF040000U); // SWI IntrWait returns immediately for the preexisting flag.
    builder.EmitMode(3U);
    builder.LoadLiteral(0U, videoRamAddress);
    builder.Emit(ArmRomBuilder::MovImmediate(1U, 31U));
    builder.Emit(ArmRomBuilder::Strh(1U, 0U));
    builder.EmitSelfBranch();

    const TemporaryRom rom(builder, "gba-emulator-intrwait-bios-flags.gba");
    gba::EmulatorCore emulator;
    REQUIRE(emulator.Load(rom.Path().string()));
    emulator.RunFrame();

    REQUIRE(emulator.Pixels().front() == ExpandedColor(31U));
    REQUIRE(emulator.Diagnostics().biosInterruptCheckFlags == 0U);
}

TEST_CASE("SRAM cartridge saves persist across emulator reloads")
{
    ArmRomBuilder writeBuilder;
    writeBuilder.LoadLiteral(0U, 0x0E000000U);
    writeBuilder.LoadLiteral(1U, 0x5AU);
    writeBuilder.Emit(ArmRomBuilder::StrByte(1U, 0U));
    writeBuilder.EmitSelfBranch();
    const TemporaryRom rom(writeBuilder, "gba-emulator-sram-persistence.gba");
    const auto saveDirectory =
        std::filesystem::temp_directory_path() / "gba-emulator-custom-save-directory";
    std::filesystem::remove_all(saveDirectory);
    {
        gba::EmulatorCore emulator;
        REQUIRE(emulator.Load(rom.Path().string(), saveDirectory.string()));
        emulator.RunFrame();
        REQUIRE(emulator.Unload());
        REQUIRE(emulator.Pixels().empty());
    }
    REQUIRE(std::filesystem::exists(saveDirectory / "gba-emulator-sram-persistence.sav"));

    ArmRomBuilder readBuilder;
    readBuilder.LoadLiteral(0U, 0x0E000000U);
    readBuilder.Emit(ArmRomBuilder::LdrByte(2U, 0U));
    readBuilder.EmitMode(3U);
    readBuilder.LoadLiteral(1U, videoRamAddress);
    readBuilder.Emit(ArmRomBuilder::Strh(2U, 1U));
    readBuilder.EmitSelfBranch();
    rom.Rewrite(readBuilder);

    gba::EmulatorCore emulator;
    REQUIRE(emulator.Load(rom.Path().string(), saveDirectory.string()));
    emulator.RunFrame();
    REQUIRE(emulator.Pixels().front() == ExpandedColor(0x5AU));
    std::filesystem::remove_all(saveDirectory);
}

TEST_CASE("Discarded saves leave no save file and still unload")
{
    ArmRomBuilder builder;
    builder.LoadLiteral(0U, 0x0E000000U);
    builder.LoadLiteral(1U, 0x5AU);
    builder.Emit(ArmRomBuilder::StrByte(1U, 0U));
    builder.EmitSelfBranch();
    const TemporaryRom rom(builder, "gba-emulator-sram-discarded.gba");
    const auto saveDirectory =
        std::filesystem::temp_directory_path() / "gba-emulator-discarded-save-directory";
    std::filesystem::remove_all(saveDirectory);

    gba::EmulatorCore emulator;
    REQUIRE(emulator.Load(rom.Path().string(), saveDirectory.string(), gba::SaveMode::Discard));
    // Long enough for the debounced writer to flush a persistent save.
    for (int frame = 0; frame < 400; ++frame)
    {
        emulator.RunFrame();
    }
    REQUIRE(emulator.Unload());
    REQUIRE_FALSE(std::filesystem::exists(saveDirectory / "gba-emulator-sram-discarded.sav"));
    REQUIRE_FALSE(
        std::filesystem::exists(rom.Path().parent_path() / "gba-emulator-sram-discarded.sav"));

    // A later persistent load of the same ROM saves normally again.
    REQUIRE(emulator.Load(rom.Path().string(), saveDirectory.string()));
    emulator.RunFrame();
    REQUIRE(emulator.Unload());
    REQUIRE(std::filesystem::exists(saveDirectory / "gba-emulator-sram-discarded.sav"));
    std::filesystem::remove_all(saveDirectory);
}

TEST_CASE("Failed save writes prevent unloading the cartridge")
{
    ArmRomBuilder builder;
    builder.LoadLiteral(0U, 0x0E000000U);
    builder.LoadLiteral(1U, 0x5AU);
    builder.Emit(ArmRomBuilder::StrByte(1U, 0U));
    builder.EmitSelfBranch();
    const TemporaryRom rom(builder, "gba-emulator-sram-unload-failure.gba");
    const auto savePath = std::filesystem::temp_directory_path() / "gba-emulator-save-path-blocker";
    std::filesystem::remove(savePath);
    {
        std::ofstream blocker(savePath);
        REQUIRE(blocker.good());
    }

    gba::EmulatorCore emulator;
    REQUIRE(emulator.Load(rom.Path().string(), savePath.string()));
    emulator.RunFrame();
    REQUIRE_FALSE(emulator.Unload());
    REQUIRE_FALSE(emulator.Load(rom.Path().string(), savePath.string()));
    REQUIRE_FALSE(emulator.Pixels().empty());
    const auto instructionsBeforeResume = emulator.Diagnostics().instructionsExecuted;
    emulator.RunInstructions(1U);
    REQUIRE(emulator.Diagnostics().instructionsExecuted == instructionsBeforeResume + 1U);

    std::filesystem::remove(savePath);
    REQUIRE(emulator.Unload());
    REQUIRE(emulator.Pixels().empty());
    REQUIRE(std::filesystem::exists(savePath / "gba-emulator-sram-unload-failure.sav"));
    std::filesystem::remove_all(savePath);
}

TEST_CASE("Flash cartridge command sequence programs readable persistent data")
{
    ArmRomBuilder writeBuilder;
    writeBuilder.LoadLiteral(0U, 0x0E005555U);
    writeBuilder.LoadLiteral(1U, 0xAAU);
    writeBuilder.Emit(ArmRomBuilder::StrByte(1U, 0U));
    writeBuilder.LoadLiteral(0U, 0x0E002AAAU);
    writeBuilder.LoadLiteral(1U, 0x55U);
    writeBuilder.Emit(ArmRomBuilder::StrByte(1U, 0U));
    writeBuilder.LoadLiteral(0U, 0x0E005555U);
    writeBuilder.LoadLiteral(1U, 0xA0U);
    writeBuilder.Emit(ArmRomBuilder::StrByte(1U, 0U));
    writeBuilder.LoadLiteral(0U, 0x0E001234U);
    writeBuilder.LoadLiteral(1U, 0x42U);
    writeBuilder.Emit(ArmRomBuilder::StrByte(1U, 0U));
    writeBuilder.EmitSelfBranch();
    const TemporaryRom rom(writeBuilder, "gba-emulator-flash-persistence.gba");
    {
        gba::EmulatorCore emulator;
        REQUIRE(emulator.Load(rom.Path().string()));
        emulator.RunFrame();
    }

    ArmRomBuilder readBuilder;
    readBuilder.LoadLiteral(0U, 0x0E001234U);
    readBuilder.Emit(ArmRomBuilder::LdrByte(2U, 0U));
    readBuilder.EmitMode(3U);
    readBuilder.LoadLiteral(1U, videoRamAddress);
    readBuilder.Emit(ArmRomBuilder::Strh(2U, 1U));
    readBuilder.EmitSelfBranch();
    rom.Rewrite(readBuilder);

    gba::EmulatorCore emulator;
    REQUIRE(emulator.Load(rom.Path().string()));
    emulator.RunFrame();
    REQUIRE(emulator.Pixels().front() == ExpandedColor(0x42U));
}

TEST_CASE("EEPROM DMA writes and reads a serial save block")
{
    constexpr std::uint32_t dma3Source = 0x040000D4U;
    constexpr std::uint32_t eepromAddress = 0x0D000000U;
    constexpr std::size_t writeCommandOffset = 0x400U;
    constexpr std::size_t readCommandOffset = 0x600U;
    ArmRomBuilder builder;
    std::array<std::uint16_t, 73U> writeBits{};
    writeBits[0] = 1U; // The two-bit write request is binary 10.
    writeBits[1] = 0U;
    writeBits[2U + 6U + 1U] = 1U; // Store 0x40 as the first data byte, MSB first.
    for (std::size_t index = 0U; index < writeBits.size(); ++index)
    {
        builder.WriteHalfword(writeCommandOffset + index * 2U, writeBits[index]);
    }
    const std::array<std::uint16_t, 9U> readBits{1U, 1U, 0U, 0U, 0U, 0U, 0U, 0U, 0U};
    for (std::size_t index = 0U; index < readBits.size(); ++index)
    {
        builder.WriteHalfword(readCommandOffset + index * 2U, readBits[index]);
    }

    const auto emitDma3 =
        [&builder](std::uint32_t source, std::uint32_t destination, std::uint32_t count)
    {
        builder.LoadLiteral(0U, dma3Source);
        builder.LoadLiteral(1U, source);
        builder.Emit(ArmRomBuilder::StrWord(1U, 0U));
        builder.Emit(ArmRomBuilder::AddImmediate(0U, 0U, 4U));
        builder.LoadLiteral(1U, destination);
        builder.Emit(ArmRomBuilder::StrWord(1U, 0U));
        builder.Emit(ArmRomBuilder::AddImmediate(0U, 0U, 4U));
        builder.LoadLiteral(1U, 0x80000000U | count);
        builder.Emit(ArmRomBuilder::StrWord(1U, 0U));
    };
    emitDma3(0x08000000U + static_cast<std::uint32_t>(writeCommandOffset), eepromAddress, 73U);
    emitDma3(0x08000000U + static_cast<std::uint32_t>(readCommandOffset), eepromAddress, 9U);
    emitDma3(eepromAddress, workRamAddress, 68U);
    builder.LoadLiteral(0U, workRamAddress + 8U); // Skip the EEPROM's four dummy read bits.
    builder.Emit(ArmRomBuilder::Ldrh(2U, 0U));
    builder.EmitMode(3U);
    builder.LoadLiteral(1U, videoRamAddress);
    builder.Emit(ArmRomBuilder::Strh(2U, 1U));
    builder.LoadLiteral(0U, workRamAddress + 10U);
    builder.Emit(ArmRomBuilder::Ldrh(2U, 0U));
    builder.Emit(ArmRomBuilder::AddImmediate(1U, 1U, 2U));
    builder.Emit(ArmRomBuilder::Strh(2U, 1U));
    builder.EmitSelfBranch();

    const TemporaryRom rom(builder, "gba-emulator-eeprom-dma.gba");
    const auto saveDirectory =
        std::filesystem::temp_directory_path() / "gba-emulator-eeprom-save-directory";
    std::filesystem::remove_all(saveDirectory);
    {
        gba::EmulatorCore emulator;
        REQUIRE(emulator.Load(rom.Path().string(), saveDirectory.string()));
        emulator.RunFrame();
        emulator.RunFrame(); // The DMA transfers finish after line 0 is drawn.
        REQUIRE(emulator.Pixels()[0] == ExpandedColor(0U));
        REQUIRE(emulator.Pixels()[1] == ExpandedColor(1U));
        REQUIRE(emulator.Unload());
    }
    const auto savePath = saveDirectory / "gba-emulator-eeprom-dma.sav";
    REQUIRE(std::filesystem::exists(savePath));
    REQUIRE(FileSize(savePath) == std::streamoff{512});
    std::array<std::uint8_t, 512U> savedData{};
    std::ifstream saveFile(savePath, std::ios::binary);
    REQUIRE(saveFile.read(reinterpret_cast<char*>(savedData.data()),
                          static_cast<std::streamsize>(savedData.size())));
    saveFile.close();
    REQUIRE(savedData[0] == 0x40U);
    std::filesystem::remove_all(saveDirectory);
}

TEST_CASE("EEPROM requests with a set stop bit still write and read an 8 KiB save")
{
    // Nintendo's EEPROM library leaves the stop-bit halfword of its request buffer unset, so it
    // often sends a 1 there. The chip ignores it; rejecting those requests made games such as
    // The Minish Cap fail their write-verify step and mark save slots as corrupt.
    constexpr std::uint32_t dma3Source = 0x040000D4U;
    constexpr std::uint32_t eepromAddress = 0x0D000000U;
    constexpr std::size_t writeCommandOffset = 0x400U;
    constexpr std::size_t readCommandOffset = 0x600U;
    constexpr std::uint32_t block = 0x123U; // Beyond the 64 blocks of a 512-byte chip.
    ArmRomBuilder builder;
    builder.WriteText(0x700U, "EEPROM_V124");
    std::array<std::uint16_t, 81U> writeBits{};
    writeBits[0] = 1U; // The two-bit write request is binary 10.
    for (std::size_t bit = 0U; bit < 14U; ++bit)
    {
        writeBits[2U + bit] = static_cast<std::uint16_t>((block >> (13U - bit)) & 1U);
    }
    writeBits[16U + 1U] = 1U; // Store 0x40 as the first data byte, MSB first.
    writeBits[16U + 7U] = 1U; // ...plus 0x01, making it 0x41.
    writeBits[80U] = 0xABCDU; // An unset stop bit holding leftover stack data.
    for (std::size_t index = 0U; index < writeBits.size(); ++index)
    {
        builder.WriteHalfword(writeCommandOffset + index * 2U, writeBits[index]);
    }
    std::array<std::uint16_t, 17U> readBits{};
    readBits[0] = 1U; // The two-bit read request is binary 11.
    readBits[1] = 1U;
    for (std::size_t bit = 0U; bit < 14U; ++bit)
    {
        readBits[2U + bit] = static_cast<std::uint16_t>((block >> (13U - bit)) & 1U);
    }
    readBits[16U] = 0xFFFFU;
    for (std::size_t index = 0U; index < readBits.size(); ++index)
    {
        builder.WriteHalfword(readCommandOffset + index * 2U, readBits[index]);
    }

    const auto emitDma3 =
        [&builder](std::uint32_t source, std::uint32_t destination, std::uint32_t count)
    {
        builder.LoadLiteral(0U, dma3Source);
        builder.LoadLiteral(1U, source);
        builder.Emit(ArmRomBuilder::StrWord(1U, 0U));
        builder.Emit(ArmRomBuilder::AddImmediate(0U, 0U, 4U));
        builder.LoadLiteral(1U, destination);
        builder.Emit(ArmRomBuilder::StrWord(1U, 0U));
        builder.Emit(ArmRomBuilder::AddImmediate(0U, 0U, 4U));
        builder.LoadLiteral(1U, 0x80000000U | count);
        builder.Emit(ArmRomBuilder::StrWord(1U, 0U));
    };
    const auto romAddress = [](std::size_t offset)
    { return 0x08000000U + static_cast<std::uint32_t>(offset); };
    emitDma3(romAddress(writeCommandOffset), eepromAddress, 81U);
    // A transfer of another length must not change the detected 14-bit address width.
    emitDma3(romAddress(readCommandOffset), eepromAddress, 3U);
    emitDma3(romAddress(readCommandOffset), eepromAddress, 17U);
    emitDma3(eepromAddress, workRamAddress, 68U);
    builder.EmitMode(3U);
    builder.LoadLiteral(0U, workRamAddress + 8U); // Skip the EEPROM's four dummy read bits.
    builder.LoadLiteral(1U, videoRamAddress);
    for (std::uint32_t bit = 0U; bit < 8U; ++bit)
    {
        builder.Emit(ArmRomBuilder::Ldrh(2U, 0U));
        builder.Emit(ArmRomBuilder::Strh(2U, 1U));
        builder.Emit(ArmRomBuilder::AddImmediate(0U, 0U, 2U));
        builder.Emit(ArmRomBuilder::AddImmediate(1U, 1U, 2U));
    }
    builder.EmitSelfBranch();

    const TemporaryRom rom(builder, "gba-emulator-eeprom-stop-bit.gba");
    const auto saveDirectory =
        std::filesystem::temp_directory_path() / "gba-emulator-eeprom-stop-bit-saves";
    std::filesystem::remove_all(saveDirectory);
    {
        gba::EmulatorCore emulator;
        REQUIRE(emulator.Load(rom.Path().string(), saveDirectory.string()));
        emulator.RunFrame();
        emulator.RunFrame(); // The DMA transfers finish after line 0 is drawn.
        constexpr std::array<std::uint16_t, 8U> expectedBits{0U, 1U, 0U, 0U, 0U, 0U, 0U, 1U};
        for (std::size_t bit = 0U; bit < expectedBits.size(); ++bit)
        {
            CHECK(emulator.Pixels()[bit] == ExpandedColor(expectedBits[bit]));
        }
        REQUIRE(emulator.Unload());
    }
    const auto savePath = saveDirectory / "gba-emulator-eeprom-stop-bit.sav";
    REQUIRE(std::filesystem::exists(savePath));
    REQUIRE(FileSize(savePath) == std::streamoff{8 * 1024});
    std::array<std::uint8_t, 8U * 1024U> savedData{};
    std::ifstream saveFile(savePath, std::ios::binary);
    REQUIRE(saveFile.read(reinterpret_cast<char*>(savedData.data()),
                          static_cast<std::streamsize>(savedData.size())));
    saveFile.close();
    CHECK(savedData[block * 8U] == 0x41U);
    CHECK(savedData[block * 8U + 1U] == 0x00U);
    std::filesystem::remove_all(saveDirectory);
}

namespace
{
// A game that never stops changing: it counts in r2, draws the count to the first pixel, and
// writes its low byte to SRAM, so any state that is not restored exactly shows up.
[[nodiscard]] ArmRomBuilder CountingSaveRom()
{
    ArmRomBuilder builder;
    builder.WriteText(0x700U, "SRAM_V113");
    builder.EmitMode(3U);
    builder.LoadLiteral(1U, videoRamAddress);
    builder.LoadLiteral(3U, 0x0E000000U);
    builder.Emit(ArmRomBuilder::MovImmediate(2U, 0U));
    const auto loopAddress = builder.NextInstructionAddress();
    builder.Emit(ArmRomBuilder::AddImmediate(2U, 2U, 1U));
    builder.Emit(ArmRomBuilder::Strh(2U, 1U));
    builder.Emit(ArmRomBuilder::StrByte(2U, 3U));
    const auto branchAddress = builder.NextInstructionAddress();
    builder.Emit(0xEA000000U | (((loopAddress - (branchAddress + 8U)) >> 2U) & 0x00FFFFFFU));
    return builder;
}

// The FNV-1a hash the core stores at the end of a state, to build edited states that still
// pass the checksum.
void ResealState(gba::memory::Vector<std::uint8_t>& state)
{
    std::uint64_t hash = 0xCBF29CE484222325ULL;
    const auto bodySize = state.size() - 8U;
    for (std::size_t index = 0U; index < bodySize; ++index)
    {
        hash = (hash ^ state[index]) * 0x100000001B3ULL;
    }
    for (std::size_t byte = 0U; byte < 8U; ++byte)
    {
        state[bodySize + byte] = static_cast<std::uint8_t>(hash >> (byte * 8U));
    }
}
} // namespace

TEST_CASE("Loading a save state returns the whole machine to the checkpoint")
{
    const TemporaryRom rom(CountingSaveRom(), "gba-emulator-save-state.gba");
    gba::EmulatorCore emulator;
    REQUIRE(emulator.SaveState().empty());
    REQUIRE(emulator.Load(rom.Path().string(), {}, gba::SaveMode::Discard));
    for (int frame = 0; frame < 3; ++frame)
    {
        emulator.RunFrame();
    }
    const auto checkpoint = emulator.SaveState();
    REQUIRE(!checkpoint.empty());
    emulator.RunFrame();
    emulator.RunFrame();
    const auto later = emulator.SaveState();
    const auto laterPixels = emulator.Pixels();
    REQUIRE(later != checkpoint);

    REQUIRE(emulator.LoadState(checkpoint));
    CHECK(emulator.SaveState() == checkpoint);
    // Emulation is deterministic, so replaying from the checkpoint reaches the same machine.
    emulator.RunFrame();
    emulator.RunFrame();
    CHECK(emulator.SaveState() == later);
    CHECK(emulator.Pixels() == laterPixels);
}

TEST_CASE("Damaged or foreign save states leave the machine unchanged")
{
    const TemporaryRom rom(CountingSaveRom(), "gba-emulator-save-state-reject.gba");
    gba::EmulatorCore emulator;
    REQUIRE(emulator.Load(rom.Path().string(), {}, gba::SaveMode::Discard));
    emulator.RunFrame();
    const auto checkpoint = emulator.SaveState();
    emulator.RunFrame();
    const auto current = emulator.SaveState();

    SECTION("a flipped byte fails the checksum")
    {
        auto damaged = checkpoint;
        damaged[damaged.size() / 2U] ^= 0x01U;
        CHECK(!emulator.LoadState(damaged));
    }
    SECTION("a truncated state is refused")
    {
        CHECK(!emulator.LoadState(std::span(checkpoint).first(checkpoint.size() / 2U)));
        CHECK(!emulator.LoadState({}));
    }
    SECTION("a state from a newer format version is refused")
    {
        auto otherVersion = checkpoint;
        otherVersion[8U] = 0xFFU; // The version follows the eight-byte magic text.
        ResealState(otherVersion);
        CHECK(!emulator.LoadState(otherVersion));
    }
    SECTION("a state whose contents do not fit the machine is rolled back")
    {
        // Shrink the screen buffer's length (after magic, version, ROM size, and ROM hash), so
        // every later field is read from the wrong place.
        auto misread = checkpoint;
        misread[24U] = 0x10U;
        misread[25U] = 0x00U;
        misread[26U] = 0x00U;
        misread[27U] = 0x00U;
        ResealState(misread);
        CHECK(!emulator.LoadState(misread));
    }
    SECTION("a state from another ROM is refused")
    {
        auto otherBuilder = CountingSaveRom();
        otherBuilder.WriteText(0x7F0U, "OTHER GAME");
        const TemporaryRom otherRom(otherBuilder, "gba-emulator-save-state-other.gba");
        gba::EmulatorCore other;
        REQUIRE(other.Load(otherRom.Path().string(), {}, gba::SaveMode::Discard));
        other.RunFrame();
        CHECK(!emulator.LoadState(other.SaveState()));
    }
    CHECK(emulator.SaveState() == current);
}

TEST_CASE("Version 1 save states still load")
{
    const TemporaryRom rom(CountingSaveRom(), "gba-emulator-save-state-version-1.gba");
    gba::EmulatorCore emulator;
    REQUIRE(emulator.Load(rom.Path().string(), {}, gba::SaveMode::Discard));
    emulator.RunFrame();
    const auto checkpoint = emulator.SaveState();
    // Version 2 appended the BIOS busy wait (three words) before the checksum; a version 1
    // state ends without them.
    constexpr std::size_t checksumSize = 8U;
    constexpr std::size_t versionTwoFieldsSize = 12U;
    auto versionOne = checkpoint;
    versionOne.erase(versionOne.end() -
                         static_cast<std::ptrdiff_t>(checksumSize + versionTwoFieldsSize),
                     versionOne.end() - static_cast<std::ptrdiff_t>(checksumSize));
    versionOne[8U] = 1U;
    ResealState(versionOne);
    emulator.RunFrame();
    REQUIRE(emulator.LoadState(versionOne));
    CHECK(emulator.SaveState() == checkpoint);
}

TEST_CASE("Save state files round-trip and restore cartridge save memory")
{
    const TemporaryRom rom(CountingSaveRom(), "gba-emulator-save-state-file.gba");
    const auto directory = std::filesystem::temp_directory_path() / "gba-emulator-save-state-files";
    std::filesystem::remove_all(directory);
    const auto statePath = directory / "states" / "game.state";
    gba::EmulatorCore emulator;
    REQUIRE(emulator.Load(rom.Path().string(), directory.string()));
    CHECK(!emulator.LoadStateFile(statePath.string()));
    emulator.RunFrame();
    REQUIRE(emulator.SaveStateFile(statePath.string()));
    REQUIRE(std::filesystem::exists(statePath));
    CHECK(!std::filesystem::exists(statePath.string() + ".tmp"));
    const auto checkpoint = emulator.SaveState();
    emulator.RunFrame();
    emulator.RunFrame();

    REQUIRE(emulator.LoadStateFile(statePath.string()));
    CHECK(emulator.SaveState() == checkpoint);
    // The checkpoint's SRAM replaces the cartridge save on disk too. SRAM follows the header
    // and the screen, work RAM, VRAM, palette, OAM, and I/O buffers, each after a 4-byte length.
    constexpr std::size_t stateHeaderSize = 24U;
    constexpr std::size_t sramOffset = stateHeaderSize + 4U + 240U * 160U * 4U + 4U + 256U * 1024U +
                                       4U + 32U * 1024U + 4U + 96U * 1024U + 4U + 1024U + 4U +
                                       1024U + 4U + 1024U + 4U;
    REQUIRE(checkpoint.size() > sramOffset);
    REQUIRE(emulator.Unload());
    std::ifstream saveFile(directory / "gba-emulator-save-state-file.sav", std::ios::binary);
    REQUIRE(saveFile);
    char savedByte = 0;
    REQUIRE(saveFile.read(&savedByte, 1));
    saveFile.close();
    CHECK(static_cast<std::uint8_t>(savedByte) == checkpoint[sramOffset]);
    std::filesystem::remove_all(directory);
}

TEST_CASE("Square wave channel produces routed stereo audio samples")
{
    constexpr std::uint32_t soundControl = 0x04000080U;
    constexpr std::uint32_t soundMaster = 0x04000084U;
    constexpr std::uint32_t squareControl = 0x04000062U;
    constexpr std::uint32_t squareFrequency = 0x04000064U;
    ArmRomBuilder builder;
    builder.LoadLiteral(0U, soundMaster);
    builder.LoadLiteral(1U, 0x0080U);
    builder.Emit(ArmRomBuilder::Strh(1U, 0U));
    builder.LoadLiteral(0U, soundControl);
    builder.LoadLiteral(1U, 0x1177U); // Full volume and route channel 1 to both speakers.
    builder.Emit(ArmRomBuilder::Strh(1U, 0U));
    builder.LoadLiteral(0U, squareControl);
    builder.LoadLiteral(1U, 0xF080U); // 50% duty, maximum initial envelope volume.
    builder.Emit(ArmRomBuilder::Strh(1U, 0U));
    builder.LoadLiteral(0U, squareFrequency);
    builder.LoadLiteral(1U, 0x8700U); // Trigger channel 1 at 512 Hz.
    builder.Emit(ArmRomBuilder::Strh(1U, 0U));
    builder.EmitSelfBranch();

    const TemporaryRom rom(builder, "gba-emulator-square-audio.gba");
    gba::EmulatorCore emulator;
    REQUIRE(emulator.Load(rom.Path().string()));
    emulator.RunFrame();
    emulator.RunFrame();
    // A full 280896-cycle frame produces about 738.3 stereo samples at 44.1 kHz.
    const auto& samples = emulator.AudioSamples();
    REQUIRE(samples.size() >= 1476U);
    REQUIRE(samples.size() <= 1478U);
    REQUIRE(std::any_of(samples.begin(), samples.end(),
                        [](std::int16_t sample) { return sample > 0; }));
    REQUIRE(std::any_of(samples.begin(), samples.end(),
                        [](std::int16_t sample) { return sample < 0; }));
}

TEST_CASE("Direct Sound FIFO bytes are mixed into the stereo output")
{
    constexpr std::uint32_t soundMaster = 0x04000084U;
    constexpr std::uint32_t directSoundControl = 0x04000082U;
    constexpr std::uint32_t soundFifoA = 0x040000A0U;
    ArmRomBuilder builder;
    builder.LoadLiteral(0U, soundMaster);
    builder.LoadLiteral(1U, 0x0080U);
    builder.Emit(ArmRomBuilder::Strh(1U, 0U));
    builder.LoadLiteral(0U, directSoundControl);
    builder.LoadLiteral(1U, 0x0300U); // Route FIFO A to both speakers, clocked by timer 0.
    builder.Emit(ArmRomBuilder::Strh(1U, 0U));
    builder.LoadLiteral(0U, soundFifoA);
    builder.LoadLiteral(1U, 0x007F80FFU);
    builder.Emit(ArmRomBuilder::StrWord(1U, 0U));
    EmitStore32(builder, timer0Address, 0x0080F800U); // Timer 0 overflows at 8192 Hz.
    builder.EmitSelfBranch();

    const TemporaryRom rom(builder, "gba-emulator-direct-sound-audio.gba");
    gba::EmulatorCore emulator;
    REQUIRE(emulator.Load(rom.Path().string()));
    emulator.RunFrame();
    const auto& samples = emulator.AudioSamples();
    REQUIRE(std::any_of(samples.begin(), samples.end(),
                        [](std::int16_t sample) { return sample < 0; }));
    REQUIRE(std::any_of(samples.begin(), samples.end(),
                        [](std::int16_t sample) { return sample > 0; }));
}

TEST_CASE("Direct Sound holds each FIFO sample between timer overflows")
{
    constexpr std::uint32_t soundMaster = 0x04000084U;
    constexpr std::uint32_t directSoundControl = 0x04000082U;
    constexpr std::uint32_t timer0Reload = 0x04000100U;
    constexpr std::uint32_t soundFifoA = 0x040000A0U;
    ArmRomBuilder builder;
    builder.LoadLiteral(0U, soundMaster);
    builder.LoadLiteral(1U, 0x0080U);
    builder.Emit(ArmRomBuilder::Strh(1U, 0U));
    builder.LoadLiteral(0U, directSoundControl);
    builder.LoadLiteral(1U, 0x0300U); // Route FIFO A at 50% volume and select timer 0.
    builder.Emit(ArmRomBuilder::Strh(1U, 0U));
    builder.LoadLiteral(0U, timer0Reload);
    builder.LoadLiteral(1U, 0x0080F800U); // Timer 0 at 8192 Hz.
    builder.Emit(ArmRomBuilder::StrWord(1U, 0U));
    builder.LoadLiteral(0U, soundFifoA);
    builder.LoadLiteral(1U, 0x7F7F7F7FU);
    builder.Emit(ArmRomBuilder::StrWord(1U, 0U));
    builder.Emit(ArmRomBuilder::StrWord(1U, 0U));
    builder.EmitSelfBranch();

    const TemporaryRom rom(builder, "gba-emulator-direct-sound-timer.gba");
    gba::EmulatorCore emulator;
    REQUIRE(emulator.Load(rom.Path().string()));
    emulator.RunFrame();
    const auto& samples = emulator.AudioSamples();
    const auto firstPositive =
        std::find(samples.begin(), samples.end(), static_cast<std::int16_t>(16256));
    // 127 at 50% volume is 254 output steps; each step is 64 in 16-bit PCM.
    REQUIRE(firstPositive != samples.end());
    REQUIRE(std::distance(firstPositive, samples.end()) > 2);
    REQUIRE(*(firstPositive + 2) == 16256);
}

TEST_CASE("Repeating timed DMA feeds Direct Sound FIFO output")
{
    constexpr std::uint32_t soundMaster = 0x04000084U;
    constexpr std::uint32_t directSoundControl = 0x04000082U;
    constexpr std::uint32_t dma1Source = 0x040000BCU;
    constexpr std::uint32_t dma1CountControl = 0x040000C4U;
    constexpr std::uint32_t soundFifoA = 0x040000A0U;
    constexpr std::uint32_t dmaControl = 0xB640U;
    constexpr std::size_t sampleDataOffset = 0x200U;
    ArmRomBuilder builder;
    builder.WriteWord(sampleDataOffset, 0x807F80FFU);
    builder.WriteWord(sampleDataOffset + 4U, 0x7F00807FU);
    builder.WriteWord(sampleDataOffset + 8U, 0x807F80FFU);
    builder.WriteWord(sampleDataOffset + 12U, 0x7F00807FU);
    builder.LoadLiteral(0U, soundMaster);
    builder.LoadLiteral(1U, 0x0080U);
    builder.Emit(ArmRomBuilder::Strh(1U, 0U));
    builder.LoadLiteral(0U, directSoundControl);
    builder.LoadLiteral(1U, 0x0300U);
    builder.Emit(ArmRomBuilder::Strh(1U, 0U));
    builder.LoadLiteral(0U, dma1Source);
    builder.LoadLiteral(1U, 0x08000000U + static_cast<std::uint32_t>(sampleDataOffset));
    builder.Emit(ArmRomBuilder::StrWord(1U, 0U));
    builder.Emit(ArmRomBuilder::AddImmediate(0U, 0U, 4U));
    builder.LoadLiteral(1U, soundFifoA);
    builder.Emit(ArmRomBuilder::StrWord(1U, 0U));
    builder.LoadLiteral(0U, dma1CountControl);
    builder.LoadLiteral(1U, (static_cast<std::uint32_t>(dmaControl) << 16U) | 4U);
    builder.Emit(ArmRomBuilder::StrWord(1U, 0U));
    EmitStore32(builder, timer0Address, 0x0080F800U);
    builder.EmitSelfBranch();

    const TemporaryRom rom(builder, "gba-emulator-direct-sound-dma.gba");
    gba::EmulatorCore emulator;
    REQUIRE(emulator.Load(rom.Path().string()));
    emulator.RunFrame();
    const auto& samples = emulator.AudioSamples();
    REQUIRE(std::any_of(samples.begin(), samples.end(),
                        [](std::int16_t sample) { return sample < 0; }));
    REQUIRE(std::any_of(samples.begin(), samples.end(),
                        [](std::int16_t sample) { return sample > 0; }));
}

TEST_CASE("Unloading a cartridge releases its memory and stops execution")
{
    ArmRomBuilder builder;
    EmitMode3AndVRAM(builder);
    builder.LoadLiteral(1U, 0x7FFFU);
    builder.Emit(ArmRomBuilder::Strh(1U, 0U));
    builder.EmitSelfBranch();
    const TemporaryRom rom(builder, "gba-emulator-unload.gba");
    gba::EmulatorCore emulator;
    REQUIRE(emulator.Load(rom.Path().string()));
    emulator.RunFrame();
    REQUIRE_FALSE(emulator.Pixels().empty());

    REQUIRE(emulator.Unload());
    REQUIRE(emulator.Pixels().empty());
    REQUIRE(emulator.AudioSamples().empty());
    emulator.RunInstructions(1U);
    REQUIRE(emulator.Diagnostics().instructionsExecuted == 0U);
}

TEST_CASE("IRQ exceptions run the handler in IRQ mode and resume the interrupted code")
{
    ArmRomBuilder builder;
    EmitMode3AndVRAM(builder);
    builder.LoadLiteral(0U, 0x04000200U); // Enable the VBlank interrupt in IE.
    builder.Emit(ArmRomBuilder::MovImmediate(1U, 1U));
    builder.Emit(ArmRomBuilder::Strh(1U, 0U));
    builder.LoadLiteral(0U, 0x04000208U); // IME.
    builder.Emit(ArmRomBuilder::Strh(1U, 0U));
    builder.LoadLiteral(0U, 0x04000004U); // Enable the VBlank interrupt in DISPSTAT.
    builder.Emit(ArmRomBuilder::MovImmediate(1U, 8U));
    builder.Emit(ArmRomBuilder::Strh(1U, 0U));
    builder.LoadLiteral(0U, 0x03007FFCU);
    builder.LoadLiteral(1U, 0x08000180U);
    builder.Emit(ArmRomBuilder::StrWord(1U, 0U));
    builder.Emit(ArmRomBuilder::MovImmediate(0U, 0x55U)); // Values the handler must not disturb.
    builder.Emit(ArmRomBuilder::MovImmediate(4U, 0U));
    builder.Emit(ArmRomBuilder::AddImmediate(4U, 4U, 1U));  // Busy loop: r4 counts iterations.
    builder.Emit(0xEAFFFFFDU);                              // B back to the ADD.
    builder.WriteWord(0x180U, 0xE10F0000U);                 // MRS r0, CPSR
    builder.WriteWord(0x184U, 0xE200001FU);                 // AND r0, r0, #0x1F
    builder.WriteWord(0x188U, 0xE59F1010U);                 // LDR r1, [pc, #16] -> VRAM.
    builder.WriteWord(0x18CU, ArmRomBuilder::Strh(0U, 1U)); // Draw the handler's mode.
    builder.WriteWord(0x190U, 0xE59F100CU);                 // LDR r1, [pc, #12] -> IF.
    builder.WriteWord(0x194U, 0xE3A02001U);                 // MOV r2, #1
    builder.WriteWord(0x198U, ArmRomBuilder::Strh(2U, 1U)); // Acknowledge VBlank.
    builder.WriteWord(0x19CU, 0xE12FFF1EU);                 // BX lr
    builder.WriteWord(0x1A0U, videoRamAddress);
    builder.WriteWord(0x1A4U, 0x04000202U);

    const TemporaryRom rom(builder, "gba-emulator-irq-exception.gba");
    gba::EmulatorCore emulator;
    REQUIRE(emulator.Load(rom.Path().string()));
    emulator.RunFrame();
    emulator.RunFrame();
    const auto firstCount = emulator.Diagnostics().generalRegisters[4];
    emulator.RunFrame();

    const auto diagnostics = emulator.Diagnostics();
    REQUIRE(emulator.Pixels().front() == ExpandedColor(0x12U)); // The handler ran in IRQ mode.
    REQUIRE((diagnostics.cpsr & 0xFFU) == 0x1FU);               // Back in System mode, IRQs on.
    REQUIRE(diagnostics.generalRegisters[0] == 0x55U);
    REQUIRE(diagnostics.generalRegisters[4] > firstCount); // The interrupted loop kept running.
}

TEST_CASE("Processor modes bank their stack pointers and FIQ high registers")
{
    ArmRomBuilder builder;
    builder.Emit(0xE321F0D3U); // MSR CPSR_c, #0xD3 enters Supervisor mode.
    builder.Emit(0xE1A0000DU); // MOV r0, sp
    builder.Emit(0xE321F0D1U); // MSR CPSR_c, #0xD1 enters FIQ mode.
    builder.Emit(0xE3A08007U); // MOV r8, #7 writes the FIQ bank.
    builder.Emit(0xE321F0DFU); // MSR CPSR_c, #0xDF returns to System mode.
    builder.Emit(0xE1A0100DU); // MOV r1, sp
    builder.Emit(0xE1A02008U); // MOV r2, r8 reads the unchanged System bank.
    builder.Emit(0xE321F0D1U); // MSR CPSR_c, #0xD1
    builder.Emit(0xE1A03008U); // MOV r3, r8 reads the FIQ bank again.
    builder.Emit(0xE321F0DFU); // MSR CPSR_c, #0xDF
    builder.EmitSelfBranch();

    const TemporaryRom rom(builder, "gba-emulator-register-banks.gba");
    gba::EmulatorCore emulator;
    REQUIRE(emulator.Load(rom.Path().string()));
    emulator.RunFrame();

    const auto registers = emulator.Diagnostics().generalRegisters;
    REQUIRE(registers[0] == 0x03007FE0U); // BIOS-initialized Supervisor stack.
    REQUIRE(registers[1] == 0x03007F00U); // BIOS-initialized System stack.
    REQUIRE(registers[2] == 0U);
    REQUIRE(registers[3] == 7U);
}

TEST_CASE("HBlank DMA changes take effect on the following scanline")
{
    constexpr std::uint32_t dma3Source = 0x040000D4U;
    constexpr std::size_t colorTableOffset = 0x200U;
    ArmRomBuilder builder;
    builder.EmitMode(0U); // No backgrounds, so each line shows the backdrop color.
    builder.WriteHalfword(colorTableOffset, 0x001FU);
    builder.WriteHalfword(colorTableOffset + 2U, 0x7C00U);
    builder.WriteHalfword(colorTableOffset + 4U, 0x03E0U);
    builder.LoadLiteral(0U, dma3Source);
    builder.LoadLiteral(1U, 0x08000000U + static_cast<std::uint32_t>(colorTableOffset));
    builder.Emit(ArmRomBuilder::StrWord(1U, 0U));
    builder.Emit(ArmRomBuilder::AddImmediate(0U, 0U, 4U));
    builder.LoadLiteral(1U, paletteAddress);
    builder.Emit(ArmRomBuilder::StrWord(1U, 0U));
    builder.Emit(ArmRomBuilder::AddImmediate(0U, 0U, 4U));
    // Repeating 16-bit HBlank DMA into the fixed backdrop entry, one color per line.
    builder.LoadLiteral(1U, 0xA2400001U);
    builder.Emit(ArmRomBuilder::StrWord(1U, 0U));
    builder.EmitSelfBranch();

    const TemporaryRom rom(builder, "gba-emulator-hblank-raster.gba");
    gba::EmulatorCore emulator;
    REQUIRE(emulator.Load(rom.Path().string()));
    emulator.RunFrame();

    const auto& pixels = emulator.Pixels();
    constexpr auto width = gba::EmulatorCore::screenWidth;
    REQUIRE(pixels[0] == ExpandedColor(0U));
    REQUIRE(pixels[width] == ExpandedColor(0x001FU));
    REQUIRE(pixels[width * 2U] == ExpandedColor(0x7C00U));
    REQUIRE(pixels[width * 3U] == ExpandedColor(0x03E0U));
}

TEST_CASE("Cartridge wait states set how many ROM instructions fit in a frame")
{
    const auto instructionsPerFrame = [](const ArmRomBuilder& builder, std::string_view name)
    {
        const TemporaryRom rom(builder, name);
        gba::EmulatorCore emulator;
        if (!emulator.Load(rom.Path().string()))
        {
            throw std::runtime_error("The emulator rejected a synthetic GBA ROM");
        }
        emulator.RunFrame();
        emulator.RunFrame();
        const auto start = emulator.Diagnostics().instructionsExecuted;
        emulator.RunFrame();
        return emulator.Diagnostics().instructionsExecuted - start;
    };

    ArmRomBuilder defaultWaits;
    defaultWaits.EmitSelfBranch();
    ArmRomBuilder fastWaits;
    fastWaits.LoadLiteral(0U, 0x04000204U);
    fastWaits.LoadLiteral(1U, 0x4317U); // WS0 3/1 waits with the prefetch buffer enabled.
    fastWaits.Emit(ArmRomBuilder::Strh(1U, 0U));
    fastWaits.EmitSelfBranch();

    constexpr std::uint64_t cyclesPerFrame = 280896U;
    const auto slow = instructionsPerFrame(defaultWaits, "gba-emulator-default-waits.gba");
    const auto fast = instructionsPerFrame(fastWaits, "gba-emulator-fast-waits.gba");
    // A ROM branch refills the pipeline from slow cartridge memory, far above one cycle.
    REQUIRE(slow > 0U);
    REQUIRE(slow < cyclesPerFrame / 8U);
    REQUIRE(fast > slow);
}

TEST_CASE("Thumb ROR rotates by the register amount and sets carry from bit 31")
{
    ArmRomBuilder builder;
    builder.LoadLiteral(7U, 0x08000201U);
    builder.Emit(0xE12FFF17U);           // BX r7 enters Thumb code at 0x200.
    builder.WriteThumb(0x200U, 0x2081U); // MOV r0, #0x81
    builder.WriteThumb(0x202U, 0x2101U); // MOV r1, #1
    builder.WriteThumb(0x204U, 0x41C8U); // ROR r0, r1
    builder.WriteThumb(0x206U, 0xE7FEU); // B .

    const TemporaryRom rom(builder, "gba-emulator-thumb-ror.gba");
    gba::EmulatorCore emulator;
    REQUIRE(emulator.Load(rom.Path().string()));
    emulator.RunFrame();

    const auto diagnostics = emulator.Diagnostics();
    REQUIRE(diagnostics.generalRegisters[0] == 0x80000040U);
    REQUIRE((diagnostics.cpsr & (1U << 29U)) != 0U);
}

TEST_CASE("Sound registers expose only their readable bits and SOUNDBIAS starts at 0x200")
{
    ArmRomBuilder builder;
    EmitLoad16(builder, 1U, soundBiasAddress);
    EmitSoundOn(builder);
    EmitStore16(builder, 0x04000060U, 0xFFFFU);
    EmitLoad16(builder, 2U, 0x04000060U);
    EmitStore16(builder, 0x04000064U, 0x47FFU); // Frequency and length flag, without restart.
    EmitLoad16(builder, 3U, 0x04000064U);
    EmitLoad16(builder, 4U, soundControlMasterAddress);
    builder.EmitSelfBranch();

    const TemporaryRom rom(builder, "gba-emulator-sound-read-masks.gba");
    gba::EmulatorCore emulator;
    REQUIRE(emulator.Load(rom.Path().string()));
    emulator.RunFrame();
    const auto registers = emulator.Diagnostics().generalRegisters;
    REQUIRE(registers[1] == 0x0200U);
    REQUIRE(registers[2] == 0x007FU);
    REQUIRE(registers[3] == 0x4000U);
    REQUIRE(registers[4] == 0x0080U);
}

TEST_CASE("Turning the sound circuit off clears PSG registers and ignores their writes")
{
    ArmRomBuilder builder;
    EmitSoundOn(builder);
    EmitStore16(builder, 0x04000062U, 0xF080U);
    EmitLoad16(builder, 1U, 0x04000062U);
    EmitStore16(builder, soundControlMasterAddress, 0x0000U);
    EmitLoad16(builder, 2U, 0x04000062U);
    EmitStore16(builder, 0x04000062U, 0xF080U);
    EmitLoad16(builder, 3U, 0x04000062U);
    EmitLoad16(builder, 4U, soundControlMasterAddress);
    builder.EmitSelfBranch();

    const TemporaryRom rom(builder, "gba-emulator-sound-master-off.gba");
    gba::EmulatorCore emulator;
    REQUIRE(emulator.Load(rom.Path().string()));
    emulator.RunFrame();
    const auto registers = emulator.Diagnostics().generalRegisters;
    REQUIRE(registers[1] == 0xF080U);
    REQUIRE(registers[2] == 0U);
    REQUIRE(registers[3] == 0U);
    REQUIRE(registers[4] == 0U);
    REQUIRE(std::all_of(emulator.AudioSamples().begin(), emulator.AudioSamples().end(),
                        [](std::int16_t sample) { return sample == 0; }));
}

TEST_CASE("Square channel envelope fades the channel to silence")
{
    ArmRomBuilder builder;
    EmitSoundOn(builder);
    EmitStore16(builder, soundControlLowAddress, 0x1177U);
    EmitStore16(builder, 0x04000062U, 0xF180U); // Volume 15, decrease one step every 1/64 s.
    EmitStore16(builder, 0x04000064U, 0x8700U);
    builder.EmitSelfBranch();

    const TemporaryRom rom(builder, "gba-emulator-square-envelope.gba");
    gba::EmulatorCore emulator;
    REQUIRE(emulator.Load(rom.Path().string()));
    emulator.RunFrame();
    REQUIRE(HasPositiveAndNegativeSamples(emulator.AudioSamples()));
    // Fifteen envelope steps take about 0.23 seconds, or 14 frames.
    for (int frame = 0; frame < 20; ++frame)
    {
        emulator.RunFrame();
    }
    const auto& samples = emulator.AudioSamples();
    REQUIRE_FALSE(samples.empty());
    REQUIRE(std::all_of(samples.begin(), samples.end(),
                        [](std::int16_t sample) { return sample == 0; }));
}

TEST_CASE("Sound length counter stops a channel and clears its SOUNDCNT_X status bit")
{
    ArmRomBuilder builder;
    EmitSoundOn(builder);
    EmitStore16(builder, 0x04000068U, 0xF0BFU); // Length 63 plays for 1/256 second.
    EmitStore16(builder, 0x0400006CU, 0xC700U); // Restart with the length flag set.
    EmitLoad16(builder, 1U, soundControlMasterAddress);
    EmitPollLoad16(builder, 2U, soundControlMasterAddress);

    const TemporaryRom rom(builder, "gba-emulator-sound-length.gba");
    gba::EmulatorCore emulator;
    REQUIRE(emulator.Load(rom.Path().string()));
    emulator.RunFrame();
    const auto registers = emulator.Diagnostics().generalRegisters;
    REQUIRE(registers[1] == 0x0082U);
    REQUIRE(registers[2] == 0x0080U);
}

TEST_CASE("Channel 1 sweep disables the channel when the frequency overflows")
{
    const auto runSweep = [](std::uint32_t sweep, std::uint32_t frequency, std::string_view name)
    {
        ArmRomBuilder builder;
        EmitSoundOn(builder);
        EmitStore16(builder, 0x04000060U, sweep);
        EmitStore16(builder, 0x04000062U, 0xF080U);
        EmitStore16(builder, 0x04000064U, 0x8000U | frequency);
        EmitLoad16(builder, 1U, soundControlMasterAddress);
        EmitPollLoad16(builder, 2U, soundControlMasterAddress);
        const TemporaryRom rom(builder, name);
        gba::EmulatorCore emulator;
        REQUIRE(emulator.Load(rom.Path().string()));
        emulator.RunFrame();
        emulator.RunFrame();
        const auto registers = emulator.Diagnostics().generalRegisters;
        return std::array<std::uint32_t, 2U>{registers[1], registers[2]};
    };

    // Increasing by half each 7.8 ms: 1024 becomes 1536, whose next step overflows 2047.
    const auto increasing = runSweep(0x0011U, 0x400U, "gba-emulator-sweep-increase.gba");
    REQUIRE(increasing[0] == 0x0081U);
    REQUIRE(increasing[1] == 0x0080U);
    // Decreasing sweeps never overflow, so the channel keeps playing.
    const auto decreasing = runSweep(0x0019U, 0x400U, "gba-emulator-sweep-decrease.gba");
    REQUIRE(decreasing[1] == 0x0081U);
    // The overflow check also runs when the channel is restarted.
    const auto immediate = runSweep(0x0011U, 0x7FFU, "gba-emulator-sweep-restart.gba");
    REQUIRE(immediate[0] == 0x0080U);
}

TEST_CASE("Wave RAM CPU access uses the bank that is not playing")
{
    ArmRomBuilder builder;
    EmitSoundOn(builder);
    // With bank 0 selected for playback, the CPU writes bank 1.
    EmitStore32(builder, 0x04000090U, 0x12345678U);
    EmitStore16(builder, 0x04000070U, 0x0040U);
    EmitLoad32(builder, 1U, 0x04000090U);
    EmitStore16(builder, 0x04000070U, 0x0000U);
    EmitLoad32(builder, 2U, 0x04000090U);
    builder.EmitSelfBranch();

    const TemporaryRom rom(builder, "gba-emulator-wave-ram-banks.gba");
    gba::EmulatorCore emulator;
    REQUIRE(emulator.Load(rom.Path().string()));
    emulator.RunFrame();
    const auto registers = emulator.Diagnostics().generalRegisters;
    REQUIRE(registers[1] == 0U);
    REQUIRE(registers[2] == 0x12345678U);
}

TEST_CASE("Wave channel plays the selected wave RAM bank")
{
    ArmRomBuilder builder;
    EmitSoundOn(builder);
    EmitStore16(builder, soundControlLowAddress, 0x4477U);
    for (std::uint32_t offset = 0U; offset < 16U; offset += 4U)
    {
        EmitStore32(builder, 0x04000090U + offset, 0x00FF00FFU);
    }
    EmitStore16(builder, 0x04000070U, 0x00C0U); // Enable the DAC and play bank 1.
    EmitStore16(builder, 0x04000072U, 0x2000U); // 100% volume.
    EmitStore16(builder, 0x04000074U, 0x8400U);
    builder.EmitSelfBranch();

    const TemporaryRom rom(builder, "gba-emulator-wave-channel.gba");
    gba::EmulatorCore emulator;
    REQUIRE(emulator.Load(rom.Path().string()));
    emulator.RunFrame();
    emulator.RunFrame();
    REQUIRE(HasPositiveAndNegativeSamples(emulator.AudioSamples()));
}

TEST_CASE("Noise channel LFSR produces both output levels")
{
    ArmRomBuilder builder;
    EmitSoundOn(builder);
    EmitStore16(builder, soundControlLowAddress, 0x8877U);
    EmitStore16(builder, 0x04000078U, 0xF000U);
    EmitStore16(builder, 0x0400007CU, 0x8000U);
    builder.EmitSelfBranch();

    const TemporaryRom rom(builder, "gba-emulator-noise-channel.gba");
    gba::EmulatorCore emulator;
    REQUIRE(emulator.Load(rom.Path().string()));
    emulator.RunFrame();
    emulator.RunFrame();
    REQUIRE(HasPositiveAndNegativeSamples(emulator.AudioSamples()));
}

TEST_CASE("Direct Sound FIFO reset discards queued samples")
{
    ArmRomBuilder builder;
    EmitSoundOn(builder);
    EmitStore32(builder, 0x040000A0U, 0x7F7F7F7FU);
    EmitStore16(builder, soundControlHighAddress, 0x0B00U); // Route FIFO A and reset it.
    EmitLoad16(builder, 1U, soundControlHighAddress);
    EmitStore32(builder, timer0Address, 0x0080F800U);
    builder.EmitSelfBranch();

    const TemporaryRom rom(builder, "gba-emulator-fifo-reset.gba");
    gba::EmulatorCore emulator;
    REQUIRE(emulator.Load(rom.Path().string()));
    emulator.RunFrame();
    REQUIRE(emulator.Diagnostics().generalRegisters[1] == 0x0300U);
    const auto& samples = emulator.AudioSamples();
    REQUIRE_FALSE(samples.empty());
    REQUIRE(std::all_of(samples.begin(), samples.end(),
                        [](std::int16_t sample) { return sample == 0; }));
}

TEST_CASE("Audio output keeps an exact 44.1 kHz sample rate across frames")
{
    ArmRomBuilder builder;
    builder.EmitSelfBranch();
    const TemporaryRom rom(builder, "gba-emulator-audio-rate.gba");
    gba::EmulatorCore emulator;
    REQUIRE(emulator.Load(rom.Path().string()));
    emulator.RunFrame();
    std::size_t stereoSamples = 0U;
    for (int frame = 0; frame < 60; ++frame)
    {
        emulator.RunFrame();
        stereoSamples += emulator.AudioSamples().size() / 2U;
    }
    // 60 frames of 280896 cycles at 16.78 MHz produce 44301.6 samples at 44.1 kHz.
    REQUIRE(stereoSamples >= 44301U);
    REQUIRE(stereoSamples <= 44302U);
}

TEST_CASE("DMA address registers are write-only and re-enabling reloads them")
{
    constexpr std::uint32_t dma3Source = 0x040000D4U;
    constexpr std::size_t sourceOffset = 0x600U;
    ArmRomBuilder builder;
    builder.WriteWord(sourceOffset, 0xCAFEF00DU);
    builder.WriteWord(sourceOffset + 4U, 0x12345678U);
    EmitStore32(builder, dma3Source, 0x08000000U + static_cast<std::uint32_t>(sourceOffset));
    EmitStore32(builder, dma3Source + 4U, workRamAddress);
    EmitStore32(builder, dma3Source + 8U, 0x84000001U);
    EmitLoad32(builder, 1U, dma3Source);
    EmitLoad32(builder, 2U, dma3Source + 4U);
    EmitStore32(builder, workRamAddress, 0U);
    // The enable bit cleared itself, so this write starts a new transfer from SAD/DAD.
    EmitStore32(builder, dma3Source + 8U, 0x84000001U);
    EmitLoad32(builder, 3U, workRamAddress);
    EmitLoad32(builder, 4U, workRamAddress + 4U);
    builder.EmitSelfBranch();

    const TemporaryRom rom(builder, "gba-emulator-dma-reload.gba");
    gba::EmulatorCore emulator;
    REQUIRE(emulator.Load(rom.Path().string()));
    emulator.RunFrame();
    const auto registers = emulator.Diagnostics().generalRegisters;
    REQUIRE(registers[1] == 0U);
    REQUIRE(registers[2] == 0U);
    REQUIRE(registers[3] == 0xCAFEF00DU);
    REQUIRE(registers[4] == 0U);
}

TEST_CASE("SRAM wide reads repeat the byte and wide writes store one byte lane")
{
    ArmRomBuilder builder;
    builder.WriteText(0x700U, "SRAM_V113");
    EmitStore8(builder, 0x0E000000U, 0xA5U);
    EmitStore8(builder, 0x0E000001U, 0x5AU);
    EmitLoad16(builder, 1U, 0x0E000000U);
    EmitLoad32(builder, 2U, 0x0E000001U);
    EmitStore32(builder, 0x0E000004U, 0x11223344U);
    EmitLoad8(builder, 3U, 0x0E000004U);
    EmitLoad8(builder, 4U, 0x0E000005U);
    builder.EmitSelfBranch();

    const TemporaryRom rom(builder, "gba-emulator-sram-bus-width.gba");
    gba::EmulatorCore emulator;
    REQUIRE(emulator.Load(rom.Path().string()));
    emulator.RunFrame();
    const auto registers = emulator.Diagnostics().generalRegisters;
    REQUIRE(registers[1] == 0xA5A5U);
    REQUIRE(registers[2] == 0x5A5A5A5AU);
    REQUIRE(registers[3] == 0x44U);
    REQUIRE(registers[4] == 0xFFU); // The neighbouring byte keeps its erased value.
}

TEST_CASE("128 KiB Flash reports its ID, switches banks, and erases sectors")
{
    constexpr std::uint32_t flashCommandAddress = 0x0E005555U;
    constexpr std::uint32_t flashUnlockAddress = 0x0E002AAAU;
    constexpr std::uint32_t flashBase = 0x0E000000U;
    constexpr std::uint32_t flashTarget = 0x0E000010U;
    ArmRomBuilder builder;
    builder.WriteText(0x700U, "FLASH1M_V103");
    builder.LoadLiteral(5U, flashCommandAddress);
    builder.LoadLiteral(6U, flashUnlockAddress);
    builder.Emit(ArmRomBuilder::MovImmediate(7U, 0xAAU));
    builder.Emit(ArmRomBuilder::MovImmediate(8U, 0x55U));
    builder.LoadLiteral(9U, flashBase);
    builder.LoadLiteral(10U, flashTarget);
    const auto command = [&builder](std::uint32_t value)
    {
        builder.Emit(ArmRomBuilder::StrByte(7U, 5U));
        builder.Emit(ArmRomBuilder::StrByte(8U, 6U));
        builder.Emit(ArmRomBuilder::MovImmediate(12U, value));
        builder.Emit(ArmRomBuilder::StrByte(12U, 5U));
    };
    const auto selectBank = [&builder, &command](std::uint32_t bank)
    {
        command(0xB0U);
        builder.Emit(ArmRomBuilder::MovImmediate(12U, bank));
        builder.Emit(ArmRomBuilder::StrByte(12U, 9U));
    };
    command(0x90U);
    builder.Emit(ArmRomBuilder::LdrByte(1U, 9U));
    builder.Emit(ArmRomBuilder::AddImmediate(11U, 9U, 1U));
    builder.Emit(ArmRomBuilder::LdrByte(2U, 11U));
    command(0xF0U);
    selectBank(1U);
    command(0xA0U);
    builder.Emit(ArmRomBuilder::MovImmediate(12U, 0x33U));
    builder.Emit(ArmRomBuilder::StrByte(12U, 10U));
    selectBank(0U);
    builder.Emit(ArmRomBuilder::LdrByte(3U, 10U));
    selectBank(1U);
    builder.Emit(ArmRomBuilder::LdrByte(4U, 10U));
    // Erase sector 0 of bank 1: AA, 55, 80, AA, 55, then 30 at the sector address.
    command(0x80U);
    builder.Emit(ArmRomBuilder::StrByte(7U, 5U));
    builder.Emit(ArmRomBuilder::StrByte(8U, 6U));
    builder.Emit(ArmRomBuilder::MovImmediate(12U, 0x30U));
    builder.Emit(ArmRomBuilder::StrByte(12U, 9U));
    builder.Emit(ArmRomBuilder::LdrByte(0U, 10U));
    builder.EmitSelfBranch();

    const TemporaryRom rom(builder, "gba-emulator-flash-128k.gba");
    gba::EmulatorCore emulator;
    REQUIRE(emulator.Load(rom.Path().string()));
    emulator.RunFrame();
    const auto registers = emulator.Diagnostics().generalRegisters;
    REQUIRE(registers[1] == 0xC2U); // Macronix manufacturer ID.
    REQUIRE(registers[2] == 0x09U); // 128 KiB device ID.
    REQUIRE(registers[3] == 0xFFU);
    REQUIRE(registers[4] == 0x33U);
    REQUIRE(registers[0] == 0xFFU);
    REQUIRE(emulator.Unload());
    auto savePath = rom.Path();
    savePath.replace_extension(".sav");
    REQUIRE(FileSize(savePath) == std::streamoff{128 * 1024});
}

TEST_CASE("EEPROM on a 32 MiB cartridge leaves ROM readable below 0x0DFFFF00")
{
    ArmRomBuilder builder;
    builder.WriteText(0x700U, "EEPROM_V124");
    EmitLoad16(builder, 1U, 0x0D000000U);
    builder.EmitSelfBranch();
    const TemporaryRom rom(builder, "gba-emulator-large-eeprom.gba");
    std::filesystem::resize_file(rom.Path(), 32U * 1024U * 1024U);
    {
        std::fstream romFile(rom.Path(), std::ios::binary | std::ios::in | std::ios::out);
        REQUIRE(romFile.good());
        romFile.seekp(0x01000000);
        const std::array<char, 2U> marker{static_cast<char>(0xEF), static_cast<char>(0xBE)};
        romFile.write(marker.data(), static_cast<std::streamsize>(marker.size()));
        REQUIRE(romFile.good());
    }

    gba::EmulatorCore emulator;
    REQUIRE(emulator.Load(rom.Path().string()));
    emulator.RunFrame();
    REQUIRE(emulator.Diagnostics().generalRegisters[1] == 0xBEEFU);
}

TEST_CASE("Changed saves are written after the game stops writing, without a temporary file")
{
    ArmRomBuilder builder;
    builder.WriteText(0x700U, "SRAM_V113");
    EmitStore8(builder, 0x0E000000U, 0x5AU);
    builder.EmitSelfBranch();
    const TemporaryRom rom(builder, "gba-emulator-sram-debounce.gba");
    const auto saveDirectory =
        std::filesystem::temp_directory_path() / "gba-emulator-debounced-save-directory";
    std::filesystem::remove_all(saveDirectory);
    const auto savePath = saveDirectory / "gba-emulator-sram-debounce.sav";
    auto temporaryPath = savePath;
    temporaryPath += ".tmp";

    gba::EmulatorCore emulator;
    REQUIRE(emulator.Load(rom.Path().string(), saveDirectory.string()));
    emulator.RunFrame();
    // A single frame after the write is too soon: the game may still be updating its save.
    REQUIRE_FALSE(std::filesystem::exists(savePath));
    for (int frame = 0; frame < 30; ++frame)
    {
        emulator.RunFrame();
    }
    REQUIRE(std::filesystem::exists(savePath));
    REQUIRE(FileSize(savePath) == std::streamoff{32 * 1024});
    REQUIRE_FALSE(std::filesystem::exists(temporaryPath));
    std::array<char, 1U> firstByte{};
    {
        std::ifstream saveFile(savePath, std::ios::binary);
        REQUIRE(saveFile.read(firstByte.data(), 1));
    }
    REQUIRE(static_cast<std::uint8_t>(firstByte[0]) == 0x5AU);
    REQUIRE(emulator.Unload());
    REQUIRE_FALSE(std::filesystem::exists(temporaryPath));
    std::filesystem::remove_all(saveDirectory);
}
