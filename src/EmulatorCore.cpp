#include "EmulatorCore.hpp"

#include "Logger.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <numbers>
#include <span>
#include <string>
#include <type_traits>

namespace gba
{
namespace
{
constexpr std::uint32_t cyclesPerScanline = 1232U;
constexpr std::uint32_t scanlinesPerFrame = 228U;
constexpr std::uint32_t visibleScanlines = 160U;
constexpr std::uint32_t hblankStartCycle = 1006U;
constexpr std::uint32_t flagNegative = 1U << 31U;
constexpr std::uint32_t flagZero = 1U << 30U;
constexpr std::uint32_t flagCarry = 1U << 29U;
constexpr std::uint32_t flagOverflow = 1U << 28U;
constexpr std::uint32_t thumbStateBit = 1U << 5U;
constexpr std::uint32_t processorModeMask = 0x1FU;
constexpr std::uint32_t processorModeUser = 0x10U;
constexpr std::uint32_t processorModeFiq = 0x11U;
constexpr std::uint32_t processorModeIrq = 0x12U;
constexpr std::uint32_t processorModeSupervisor = 0x13U;
constexpr std::uint32_t processorModeAbort = 0x17U;
constexpr std::uint32_t processorModeUndefined = 0x1BU;
constexpr std::uint32_t processorModeSystem = 0x1FU;
constexpr std::uint32_t interruptDisableBit = 1U << 7U;
constexpr std::uint32_t biosSize = 16U * 1024U;
constexpr std::uint32_t irqVectorAddress = 0x18U;
// The value a real BIOS leaves on its open bus after the boot sequence hands off to the cartridge.
constexpr std::uint32_t biosStartupLatch = 0xE129F000U;
constexpr std::uint32_t haltControlOffset = 0x301U;
constexpr std::uint32_t waitControlOffset = 0x204U;
constexpr std::uint16_t prefetchEnableBit = 1U << 14U;
constexpr std::uint16_t interruptRequestMask = 0x3FFFU;

// GBA memory map regions and backing-store sizes.
constexpr std::uint32_t externalWorkRamBase = 0x02000000U;
constexpr std::uint32_t internalWorkRamBase = 0x03000000U;
constexpr std::uint32_t ioBase = 0x04000000U;
constexpr std::uint32_t displayControlAddress = ioBase;
constexpr std::uint32_t displayStatusAddress = ioBase + 0x04U;
constexpr std::uint32_t verticalCountAddress = ioBase + 0x06U;
constexpr std::uint32_t interruptEnableAddress = ioBase + 0x200U;
constexpr std::uint32_t interruptFlagAddress = ioBase + 0x202U;
constexpr std::uint32_t interruptMasterEnableAddress = ioBase + 0x208U;
constexpr std::uint32_t biosInterruptCheckFlagAddress = 0x03007FF8U;
constexpr std::uint32_t blendControlAddress = ioBase + 0x50U;
constexpr std::uint32_t blendAlphaAddress = ioBase + 0x52U;
constexpr std::uint32_t keypadAddress = 0x04000130U;
constexpr std::uint16_t vblankInterruptBit = 1U;
constexpr std::uint16_t hblankInterruptBit = 1U << 1U;
constexpr std::uint16_t vcountInterruptBit = 1U << 2U;
constexpr std::uint16_t keypadInterruptBit = 1U << 12U;
constexpr std::uint16_t vblankIrqEnableBit = 1U << 3U;
constexpr std::uint16_t keypadIrqEnableBit = 1U << 14U;
constexpr std::uint16_t keypadIrqConditionBit = 1U << 15U;
constexpr std::uint32_t dmaRegisterBase = ioBase + 0xB0U;
constexpr std::uint32_t dmaChannelStride = 12U;
constexpr std::uint32_t dmaControlOffset = 10U;
constexpr std::uint32_t timerRegisterBase = ioBase + 0x100U;
constexpr std::uint32_t timerRegisterStride = 4U;
constexpr std::uint16_t timerCascadeBit = 1U << 2U;
constexpr std::uint16_t timerIrqEnableBit = 1U << 6U;
constexpr std::uint16_t timerEnableBit = 1U << 7U;
constexpr std::uint32_t paletteRamBase = 0x05000000U;
constexpr std::uint32_t videoRamBase = 0x06000000U;
constexpr std::uint32_t objectRamBase = 0x07000000U;
constexpr std::uint32_t cartridgeBase = 0x08000000U;
constexpr std::uint32_t externalWorkRamSize = 256U * 1024U;
constexpr std::uint32_t internalWorkRamSize = 32U * 1024U;
constexpr std::uint32_t videoRamSize = 96U * 1024U;
constexpr std::uint32_t ioSize = 1024U;
constexpr std::uint32_t soundControlLowOffset = 0x080U;
constexpr std::uint32_t soundControlHighOffset = 0x082U;
constexpr std::uint32_t soundControlMasterOffset = 0x084U;
constexpr std::uint32_t soundFifoAOffset = 0x0A0U;
constexpr std::uint32_t soundFifoBOffset = 0x0A4U;
constexpr std::uint32_t soundBiasOffset = 0x088U;
constexpr std::uint32_t soundRegistersStart = 0x060U;
constexpr std::uint32_t soundRegistersEnd = 0x0B0U;
constexpr std::uint32_t waveRamOffset = 0x090U;
// The 512 Hz frame sequencer clocks length, sweep, and envelope units.
constexpr std::uint32_t frameSequencerPeriod = 16777216U / 512U;
constexpr std::uint32_t largeCartridgeSize = 16U * 1024U * 1024U;
constexpr std::uint32_t largeCartridgeEepromBase = 0x0DFFFF00U;
// Frames a changed save must stay unchanged before it is written, and the longest a save may
// stay dirty while the game keeps writing to it.
constexpr std::uint32_t saveIdleFlushFrames = 30U;
constexpr std::uint32_t saveMaximumDirtyFrames = 300U;
constexpr std::uint32_t soundSampleClock = 16777216U;
constexpr std::uint32_t paletteRamSize = 1024U;
constexpr std::uint32_t objectRamSize = 1024U;
constexpr std::uint32_t cartridgeMaxSize = 32U * 1024U * 1024U;
constexpr std::uint8_t saveTypeNone = 0U;
constexpr std::uint8_t saveTypeSram = 1U;
constexpr std::uint8_t saveTypeFlash64 = 2U;
constexpr std::uint8_t saveTypeFlash128 = 3U;
constexpr std::uint8_t saveTypeEeprom = 4U;

// Instruction field masks: these identify opcode families before their fields are decoded.
constexpr std::uint32_t armConditionShift = 28U;
constexpr std::uint32_t armBranchMask = 0x0E000000U;
constexpr std::uint32_t armBranchPattern = 0x0A000000U;
constexpr std::uint32_t armMultiplyMask = 0x0FC000F0U;
constexpr std::uint32_t armMultiplyPattern = 0x00000090U;
constexpr std::uint32_t armLongMultiplyMask = 0x0F8000F0U;
constexpr std::uint32_t armLongMultiplyPattern = 0x00800090U;
constexpr std::uint32_t armMrsMask = 0x0FBF0FFFU;
constexpr std::uint32_t armMrsPattern = 0x010F0000U;
constexpr std::uint32_t armMsrRegisterMask = 0x0FB0FFF0U;
constexpr std::uint32_t armMsrRegisterPattern = 0x0120F000U;
constexpr std::uint32_t armMsrImmediateMask = 0x0FB0F000U;
constexpr std::uint32_t armMsrImmediatePattern = 0x0320F000U;
constexpr std::uint32_t armSwapMask = 0x0FB00FF0U;
constexpr std::uint32_t armSwapPattern = 0x01000090U;
constexpr std::uint32_t armHalfwordMask = 0x0E000090U;
constexpr std::uint32_t armHalfwordPattern = 0x00000090U;
constexpr std::uint32_t armSingleTransferMask = 0x0C000000U;
constexpr std::uint32_t armSingleTransferPattern = 0x04000000U;
constexpr std::uint32_t armBlockTransferMask = 0x0E000000U;
constexpr std::uint32_t armBlockTransferPattern = 0x08000000U;
constexpr std::uint32_t thumbSoftwareInterruptMask = 0xFF00U;
constexpr std::uint32_t thumbSoftwareInterruptPattern = 0xDF00U;
constexpr std::uint32_t thumbHighRegisterMask = 0xFC00U;
constexpr std::uint32_t thumbHighRegisterPattern = 0x4400U;
constexpr std::uint32_t thumbRegisterTransferMask = 0xF000U;
constexpr std::uint32_t thumbRegisterTransferPattern = 0x5000U;
constexpr std::uint32_t thumbConditionalBranchMask = 0xF000U;
constexpr std::uint32_t thumbConditionalBranchPattern = 0xD000U;
constexpr std::uint32_t thumbAluMask = 0xFC00U;
constexpr std::uint32_t thumbAluPattern = 0x4000U;
constexpr std::uint32_t thumbImmediateMask = 0xE000U;
constexpr std::uint32_t thumbImmediatePattern = 0x2000U;
constexpr std::uint32_t thumbLoadStoreMask = 0xE000U;
constexpr std::uint32_t thumbLoadStorePattern = 0x6000U;
constexpr std::uint32_t thumbMultipleTransferMask = 0xF000U;
constexpr std::uint32_t thumbMultipleTransferPattern = 0xC000U;

// BIOS calls supported by this core (GBA BIOS SWI numbers).
// RCNT, the serial port mode register, relative to the I/O base.
constexpr std::uint32_t serialModeControlOffset = 0x134U;

constexpr std::uint32_t softwareInterruptRegisterRamReset = 0x01U;
constexpr std::uint32_t softwareInterruptHalt = 0x02U;
constexpr std::uint32_t softwareInterruptDiv = 0x06U;
constexpr std::uint32_t softwareInterruptDivArm = 0x07U;
constexpr std::uint32_t softwareInterruptSqrt = 0x08U;
constexpr std::uint32_t softwareInterruptLz77Wram = 0x11U;
constexpr std::uint32_t softwareInterruptHuffman = 0x13U;
constexpr std::uint32_t softwareInterruptLz77Vram = 0x12U;
constexpr std::uint32_t softwareInterruptBitUnpack = 0x10U;
constexpr std::uint32_t softwareInterruptRunLengthWram = 0x14U;
constexpr std::uint32_t softwareInterruptRunLengthVram = 0x15U;
constexpr std::uint32_t softwareInterruptIntrWait = 0x04U;
constexpr std::uint32_t softwareInterruptVBlankIntrWait = 0x05U;
constexpr std::uint32_t softwareInterruptCpuSet = 0x0BU;
constexpr std::uint32_t softwareInterruptCpuFastSet = 0x0CU;
constexpr std::uint32_t softwareInterruptBgAffineSet = 0x0EU;
constexpr std::uint32_t softwareInterruptObjAffineSet = 0x0FU;
// Affine-set calls are bounded so a corrupt count cannot stall the emulator.
constexpr std::uint32_t maximumAffineSetEntries = 0x10000U;

// ARM data-processing opcode numbers from the ARM instruction encoding.
enum ArmDataOpcode : std::uint32_t
{
    armAnd = 0,
    armExclusiveOr = 1,
    armSubtract = 2,
    armReverseSubtract = 3,
    armAdd = 4,
    armAddCarry = 5,
    armSubtractCarry = 6,
    armReverseSubtractCarry = 7,
    armTest = 8,
    armTestExclusiveOr = 9,
    armCompare = 10,
    armCompareNegative = 11,
    armOr = 12,
    armMove = 13,
    armBitClear = 14,
    armMoveNot = 15
};

// Thumb ALU operation numbers from the 16-bit register-operation format.
enum ThumbAluOpcode : std::uint32_t
{
    thumbAnd = 0,
    thumbExclusiveOr = 1,
    thumbShiftLeft = 2,
    thumbShiftRight = 3,
    thumbArithmeticShiftRight = 4,
    thumbAddCarry = 5,
    thumbSubtractCarry = 6,
    thumbRotateRight = 7,
    thumbTest = 8,
    thumbNegate = 9,
    thumbCompare = 10,
    thumbAdd = 11,
    thumbOr = 12,
    thumbMultiply = 13,
    thumbBitClear = 14,
    thumbMoveNot = 15
};

struct ShiftedOperand
{
    std::uint32_t value;
    bool carry;
};

[[nodiscard]] std::uint32_t SetNzFlags(std::uint32_t cpsr, std::uint32_t result)
{
    return (cpsr & ~(flagNegative | flagZero)) | (result & flagNegative) |
           (result == 0U ? flagZero : 0U);
}

[[nodiscard]] std::uint32_t SetAddFlags(std::uint32_t cpsr, std::uint32_t left, std::uint32_t right,
                                        bool carryIn, std::uint32_t result)
{
    const auto wideResult = static_cast<std::uint64_t>(left) + right + (carryIn ? 1U : 0U);
    const auto signedResult = static_cast<std::int64_t>(static_cast<std::int32_t>(left)) +
                              static_cast<std::int32_t>(right) + (carryIn ? 1 : 0);
    cpsr = SetNzFlags(cpsr, result);
    cpsr = (cpsr & ~(flagCarry | flagOverflow)) | (wideResult > 0xFFFFFFFFULL ? flagCarry : 0U) |
           (signedResult > INT32_MAX || signedResult < INT32_MIN ? flagOverflow : 0U);
    return cpsr;
}

[[nodiscard]] std::uint32_t SetSubFlags(std::uint32_t cpsr, std::uint32_t left, std::uint32_t right,
                                        bool borrowIn, std::uint32_t result)
{
    const auto subtrahend = static_cast<std::uint64_t>(right) + (borrowIn ? 1U : 0U);
    const auto signedResult = static_cast<std::int64_t>(static_cast<std::int32_t>(left)) -
                              static_cast<std::int32_t>(right) - (borrowIn ? 1 : 0);
    cpsr = SetNzFlags(cpsr, result);
    cpsr = (cpsr & ~(flagCarry | flagOverflow)) | (left >= subtrahend ? flagCarry : 0U) |
           (signedResult > INT32_MAX || signedResult < INT32_MIN ? flagOverflow : 0U);
    return cpsr;
}

[[nodiscard]] ShiftedOperand ShiftOperand(std::uint32_t value, std::uint32_t type,
                                          std::uint32_t amount, bool byRegister, bool oldCarry)
{
    if (byRegister && amount == 0U)
    {
        return {value, oldCarry};
    }
    if (!byRegister && amount == 0U)
    {
        if (type == 0U)
        {
            return {value, oldCarry};
        }
        if (type == 1U || type == 2U)
        {
            amount = 32U;
        }
        else
        {
            return {static_cast<std::uint32_t>((oldCarry ? 0x80000000U : 0U) | (value >> 1U)),
                    (value & 1U) != 0U};
        }
    }
    if (type == 0U)
    {
        if (amount < 32U)
        {
            return {value << amount, ((value >> (32U - amount)) & 1U) != 0U};
        }
        return {0U, amount == 32U && (value & 1U) != 0U};
    }
    if (type == 1U)
    {
        if (amount < 32U)
        {
            return {value >> amount, ((value >> (amount - 1U)) & 1U) != 0U};
        }
        return {0U, amount == 32U && (value & 0x80000000U) != 0U};
    }
    if (type == 2U)
    {
        const auto signedValue = static_cast<std::int32_t>(value);
        if (amount < 32U)
        {
            return {static_cast<std::uint32_t>(signedValue >> amount),
                    ((value >> (amount - 1U)) & 1U) != 0U};
        }
        return {signedValue < 0 ? 0xFFFFFFFFU : 0U, signedValue < 0};
    }
    const auto rotate = amount & 31U;
    if (rotate == 0U)
    {
        return {value, (value & 0x80000000U) != 0U};
    }
    const auto shifted = std::rotr(value, static_cast<int>(rotate));
    return {shifted, (shifted & 0x80000000U) != 0U};
}

[[nodiscard]] bool IsThumb(std::uint32_t cpsr)
{
    return (cpsr & thumbStateBit) != 0U;
}

// ARM7TDMI multiplies stop early once the remaining multiplier bits are all zero (or, for signed
// forms, all one), taking one to four internal cycles.
[[nodiscard]] std::uint32_t MultiplyCycles(std::uint32_t multiplier, bool signedOperand)
{
    std::uint32_t cycles = 1U;
    for (std::uint32_t shift = 8U; shift < 32U; shift += 8U)
    {
        const auto upper = multiplier >> shift;
        const auto ones = 0xFFFFFFFFU >> shift;
        if (upper == 0U || (signedOperand && upper == ones))
        {
            break;
        }
        ++cycles;
    }
    return cycles;
}

// Maps a CPSR mode to its register bank: user/system share bank zero, and only banks one to
// five have a saved program status register.
[[nodiscard]] std::size_t BankIndex(std::uint32_t mode)
{
    switch (mode & processorModeMask)
    {
    case processorModeFiq:
        return 1U;
    case processorModeIrq:
        return 2U;
    case processorModeSupervisor:
        return 3U;
    case processorModeAbort:
        return 4U;
    case processorModeUndefined:
        return 5U;
    default:
        return 0U;
    }
}

void WriteBiosWord(memory::Vector<std::uint8_t>& bios, std::size_t offset, std::uint32_t value)
{
    bios[offset] = static_cast<std::uint8_t>(value);
    bios[offset + 1U] = static_cast<std::uint8_t>(value >> 8U);
    bios[offset + 2U] = static_cast<std::uint8_t>(value >> 16U);
    bios[offset + 3U] = static_cast<std::uint8_t>(value >> 24U);
}

// Builds the replacement BIOS. Software interrupts are serviced in C++, but hardware interrupts
// run this ARM code exactly as the real BIOS IRQ handler at 0x128 does: save the scratch
// registers, call the handler stored at 0x03007FFC, restore, and return with SUBS PC, LR, #4.
[[nodiscard]] memory::Vector<std::uint8_t> BuildBios()
{
    memory::Vector<std::uint8_t> bios(biosSize, 0U);
    WriteBiosWord(bios, 0x000U, 0xE59FF1F8U); // Reset: LDR PC, [PC, #0x1F8] -> cartridge entry.
    WriteBiosWord(bios, 0x008U,
                  0xE1B0F00EU); // SWI vector: MOVS PC, LR (calls are serviced in C++).
    WriteBiosWord(bios, irqVectorAddress, 0xEA000042U); // IRQ vector: B 0x128.
    WriteBiosWord(bios, 0x128U, 0xE92D500FU);           // STMFD SP!, {R0-R3, R12, LR}
    WriteBiosWord(bios, 0x12CU, 0xE3A00301U);           // MOV R0, #0x04000000
    WriteBiosWord(bios, 0x130U, 0xE5101004U); // LDR R1, [R0, #-4] reads 0x03007FFC's mirror.
    WriteBiosWord(bios, 0x134U, 0xE3510000U); // CMP R1, #0 skips an unset handler.
    WriteBiosWord(bios, 0x138U, 0xE28FE000U); // ADD LR, PC, #0 returns to 0x140.
    WriteBiosWord(bios, 0x13CU, 0x112FFF11U); // BXNE R1
    WriteBiosWord(bios, 0x140U, 0xE8BD500FU); // LDMFD SP!, {R0-R3, R12, LR}
    WriteBiosWord(bios, 0x144U, 0xE25EF004U); // SUBS PC, LR, #4 restores the interrupted CPSR.
    WriteBiosWord(bios, 0x200U, cartridgeBase);
    return bios;
}

// The BIOS affine services rotate by the angle's upper eight bits (256 steps per turn) and look
// the sine up in a table of signed 1.14 fixed-point values, as described in GBATEK.
[[nodiscard]] std::int32_t BiosSine(std::uint32_t angle)
{
    static const auto table = []
    {
        std::array<std::int16_t, 256U> values{};
        for (std::size_t index = 0U; index < values.size(); ++index)
        {
            const auto radians = static_cast<double>(index) * 2.0 * std::numbers::pi /
                                 static_cast<double>(values.size());
            values[index] = static_cast<std::int16_t>(std::lround(std::sin(radians) * 16384.0));
        }
        return values;
    }();
    return table[(angle >> 8U) & 0xFFU];
}

[[nodiscard]] std::int32_t BiosCosine(std::uint32_t angle)
{
    return BiosSine(angle + 0x4000U);
}

struct AffineParameters
{
    std::int32_t pa = 0;
    std::int32_t pb = 0;
    std::int32_t pc = 0;
    std::int32_t pd = 0;
};

// Builds the 8.8 fixed-point rotation/scaling matrix shared by BgAffineSet and ObjAffineSet:
// PA = Sx*cos, PB = -Sx*sin, PC = Sy*sin, PD = Sy*cos.
[[nodiscard]] AffineParameters BiosAffineMatrix(std::int32_t scaleX, std::int32_t scaleY,
                                                std::uint32_t angle)
{
    const auto sine = BiosSine(angle);
    const auto cosine = BiosCosine(angle);
    return AffineParameters{.pa = (scaleX * cosine) >> 14,
                            .pb = (-scaleX * sine) >> 14,
                            .pc = (scaleY * sine) >> 14,
                            .pd = (scaleY * cosine) >> 14};
}

[[nodiscard]] std::uint32_t ExpandColor(std::uint16_t color)
{
    const auto red = static_cast<std::uint32_t>(color & 31U);
    const auto green = static_cast<std::uint32_t>((color >> 5U) & 31U);
    const auto blue = static_cast<std::uint32_t>((color >> 10U) & 31U);
    return ((red << 3U | red >> 2U) << 16U) | ((green << 3U | green >> 2U) << 8U) |
           (blue << 3U | blue >> 2U) | 0xFF000000U;
}
} // namespace

namespace
{
// A checkpoint is the magic text, format version, ROM size and hash, every field VisitState
// lists, and a hash of all of that. Bump the version whenever VisitState changes.
constexpr std::array<char, 8U> stateMagic{'G', 'B', 'A', 'S', 'T', 'A', 'T', 'E'};
// Version 2 adds the BIOS busy wait. Version 1 checkpoints still load, with no wait pending.
constexpr std::uint32_t stateVersion = 2U;
constexpr std::uint32_t oldestStateVersion = 1U;
constexpr std::size_t stateChecksumSize = sizeof(std::uint64_t);
constexpr std::size_t stateHeaderSize =
    stateMagic.size() + sizeof(std::uint32_t) * 2U + sizeof(std::uint64_t);
// Generous: a state holds about 0.6 MiB of memory and screen plus at most 128 KiB of save data.
constexpr std::uintmax_t maximumStateFileSize = 4U * 1024U * 1024U;
constexpr std::size_t maximumSaveDataSize = 128U * 1024U;
constexpr std::size_t maximumEepromCommandBits = 82U;
constexpr std::size_t eepromReadResponseBits = 68U;

// FNV-1a: quick, and plenty to tell ROMs apart and catch damaged files.
[[nodiscard]] std::uint64_t HashBytes(std::span<const std::uint8_t> bytes)
{
    std::uint64_t hash = 0xCBF29CE484222325ULL;
    for (const auto byte : bytes)
    {
        hash = (hash ^ byte) * 0x100000001B3ULL;
    }
    return hash;
}

// Integers are stored little-endian at their in-memory width; bools take one byte.
template <typename T>
using StoredInteger = std::conditional_t<
    std::is_same_v<T, bool>, std::uint8_t,
    std::make_unsigned_t<std::conditional_t<std::is_same_v<T, bool>, std::uint8_t, T>>>;

class StateWriter
{
  public:
    explicit StateWriter(memory::Vector<std::uint8_t>& output) : output_(output) {}

    template <typename T>
        requires std::is_integral_v<T>
    void Field(const T& value)
    {
        const auto stored = static_cast<StoredInteger<T>>(value);
        for (std::size_t byte = 0U; byte < sizeof(stored); ++byte)
        {
            output_.push_back(static_cast<std::uint8_t>(stored >> (byte * 8U)));
        }
    }

    template <typename T, std::size_t Count> void Field(const std::array<T, Count>& values)
    {
        for (const auto& value : values)
        {
            Field(value);
        }
    }

    template <typename T, std::size_t Count> void Field(const T (&values)[Count])
    {
        for (const auto& value : values)
        {
            Field(value);
        }
    }

    template <typename T>
    void Buffer(const memory::Vector<T>& values, [[maybe_unused]] std::size_t maximumCount)
    {
        Field(static_cast<std::uint32_t>(values.size()));
        if constexpr (sizeof(T) == 1U)
        {
            const auto* bytes = reinterpret_cast<const std::uint8_t*>(values.data());
            output_.insert(output_.end(), bytes, bytes + values.size());
        }
        else
        {
            for (const auto& value : values)
            {
                Field(value);
            }
        }
    }

  private:
    memory::Vector<std::uint8_t>& output_;
};

class StateReader
{
  public:
    explicit StateReader(std::span<const std::uint8_t> input) : input_(input) {}

    template <typename T>
        requires std::is_integral_v<T>
    void Field(T& value)
    {
        using Stored = StoredInteger<T>;
        if (!Available(sizeof(Stored)))
        {
            return;
        }
        Stored stored = 0U;
        for (std::size_t byte = 0U; byte < sizeof(Stored); ++byte)
        {
            stored = static_cast<Stored>(
                stored | (static_cast<Stored>(input_[position_ + byte]) << (byte * 8U)));
        }
        position_ += sizeof(Stored);
        if constexpr (std::is_same_v<T, bool>)
        {
            ok_ = ok_ && stored <= 1U;
            value = stored != 0U;
        }
        else
        {
            value = static_cast<T>(stored);
        }
    }

    template <typename T, std::size_t Count> void Field(std::array<T, Count>& values)
    {
        for (auto& value : values)
        {
            Field(value);
        }
    }

    template <typename T, std::size_t Count> void Field(T (&values)[Count])
    {
        for (auto& value : values)
        {
            Field(value);
        }
    }

    template <typename T> void Buffer(memory::Vector<T>& values, std::size_t maximumCount)
    {
        std::uint32_t count = 0U;
        Field(count);
        if (!ok_ || count > maximumCount || !Available(static_cast<std::size_t>(count) * sizeof(T)))
        {
            ok_ = false;
            return;
        }
        values.resize(count);
        if constexpr (sizeof(T) == 1U)
        {
            std::copy_n(input_.begin() + static_cast<std::ptrdiff_t>(position_), count,
                        reinterpret_cast<std::uint8_t*>(values.data()));
            position_ += count;
        }
        else
        {
            for (auto& value : values)
            {
                Field(value);
            }
        }
    }

    // True when every field was read and nothing is left over.
    [[nodiscard]] bool Finished() const
    {
        return ok_ && position_ == input_.size();
    }

  private:
    [[nodiscard]] bool Available(std::size_t size)
    {
        ok_ = ok_ && input_.size() - position_ >= size;
        return ok_;
    }

    std::span<const std::uint8_t> input_;
    std::size_t position_{0U};
    bool ok_{true};
};

// Writes a complete temporary file and then replaces the target with it, so an interrupted write
// never leaves a truncated or half-updated file behind.
[[nodiscard]] bool WriteFileReplacing(const std::filesystem::path& path,
                                      std::span<const std::uint8_t> bytes)
{
    std::error_code directoryError;
    if (path.has_parent_path())
    {
        std::filesystem::create_directories(path.parent_path(), directoryError);
    }
    if (directoryError)
    {
        return false;
    }
    auto temporaryPath = path;
    temporaryPath += ".tmp";
    bool written = false;
    {
        std::ofstream file(temporaryPath, std::ios::binary | std::ios::trunc);
        if (file)
        {
            file.write(reinterpret_cast<const char*>(bytes.data()),
                       static_cast<std::streamsize>(bytes.size()));
            file.flush();
            written = file.good();
        }
    }
    std::error_code renameError;
    if (written)
    {
        std::filesystem::rename(temporaryPath, path, renameError);
    }
    if (written && !renameError)
    {
        return true;
    }
    std::error_code removeError;
    std::filesystem::remove(temporaryPath, removeError);
    return false;
}
} // namespace

EmulatorCore::~EmulatorCore()
{
    [[maybe_unused]] const bool unloaded = Unload();
}

bool EmulatorCore::Load(std::string_view path, std::string_view saveDirectory, SaveMode saveMode)
{
    if (!Unload())
    {
        return false;
    }
    persistSave_ = saveMode == SaveMode::Persist;
    const std::string nativePath(path);
    std::ifstream file(nativePath, std::ios::binary | std::ios::ate);
    if (!file)
    {
#if defined(GBA_EMULATOR_DEVELOPMENT) && !defined(NDEBUG)
        GBA_LOG_DEBUG("ROM load failed: could not open '%s'", nativePath.c_str());
#endif
        return false;
    }
    const auto length = file.tellg();
    if (length < 0 || length > static_cast<std::streamoff>(cartridgeMaxSize))
    {
#if defined(GBA_EMULATOR_DEVELOPMENT) && !defined(NDEBUG)
        GBA_LOG_DEBUG("ROM load failed: '%s' has an unsupported size", nativePath.c_str());
#endif
        return false;
    }
    rom_.resize(static_cast<std::size_t>(length));
    file.seekg(0);
    if (!file.read(reinterpret_cast<char*>(rom_.data()), length) || rom_.size() < 4U)
    {
#if defined(GBA_EMULATOR_DEVELOPMENT) && !defined(NDEBUG)
        GBA_LOG_DEBUG("ROM load failed: '%s' is empty or could not be read", nativePath.c_str());
#endif
        [[maybe_unused]] const bool unloaded = Unload();
        return false;
    }
    const std::string_view romText(reinterpret_cast<const char*>(rom_.data()), rom_.size());
    saveType_ = romText.find("FLASH1M_V") != std::string_view::npos    ? saveTypeFlash128
                : romText.find("FLASH512_V") != std::string_view::npos ? saveTypeFlash64
                : romText.find("FLASH_V") != std::string_view::npos    ? saveTypeFlash64
                : (romText.find("SRAM_V") != std::string_view::npos ||
                   romText.find("SRAM_F_V") != std::string_view::npos)
                    ? saveTypeSram
                : (romText.find("EEPROM_V") != std::string_view::npos ||
                   romText.find("EEPROM_F_V") != std::string_view::npos)
                    ? saveTypeEeprom
                    : saveTypeNone;
    saveTypeInferred_ = saveType_ == saveTypeNone;
    if (saveTypeInferred_)
    {
        saveType_ = saveTypeSram;
    }
    auto romFilePath = std::filesystem::path(nativePath);
    auto saveFileName = romFilePath.filename();
    saveFileName.replace_extension(".sav");
    auto saveFilePath = saveDirectory.empty() ? romFilePath.parent_path() / saveFileName
                                              : std::filesystem::path(saveDirectory) / saveFileName;
    savePath_ = saveFilePath.string();
    eepromAddressBits_ = 6U;
    // The existing save's size identifies the chip when the ROM has no save marker. Open it once
    // and read the size from the stream, then reuse the stream to load the data.
    std::ifstream saveFile(saveFilePath, std::ios::binary | std::ios::ate);
    const auto saveLength = saveFile ? static_cast<std::streamoff>(saveFile.tellg()) : -1;
    if (saveLength >= 0)
    {
        const auto existingSaveSize = static_cast<std::uintmax_t>(saveLength);
        if (saveTypeInferred_)
        {
            if (existingSaveSize == 512U || existingSaveSize == 8U * 1024U)
            {
                saveType_ = saveTypeEeprom;
                saveTypeInferred_ = false;
                eepromAddressBits_ = existingSaveSize == 512U ? 6U : 14U;
            }
            else if (existingSaveSize == 64U * 1024U)
            {
                saveType_ = saveTypeFlash64;
                saveTypeInferred_ = false;
            }
            else if (existingSaveSize == 128U * 1024U)
            {
                saveType_ = saveTypeFlash128;
                saveTypeInferred_ = false;
            }
        }
        else if (saveType_ == saveTypeEeprom && existingSaveSize == 8U * 1024U)
        {
            eepromAddressBits_ = 14U;
        }
        else if (saveType_ == saveTypeFlash64 && existingSaveSize == 128U * 1024U)
        {
            // A 128 KiB save from a 1 Mbit chip must not be truncated by a generic FLASH_V tag.
            saveType_ = saveTypeFlash128;
        }
    }
    const auto saveSize = saveType_ == saveTypeSram       ? 32U * 1024U
                          : saveType_ == saveTypeFlash64  ? 64U * 1024U
                          : saveType_ == saveTypeFlash128 ? 128U * 1024U
                          : saveType_ == saveTypeEeprom
                              ? eepromAddressBits_ == 6U ? 512U : 8U * 1024U
                              : 0U;
    saveData_.assign(saveSize, 0xFFU);
    if (saveSize != 0U && saveLength > 0)
    {
        const auto copyLength =
            std::min<std::size_t>(saveData_.size(), static_cast<std::size_t>(saveLength));
        saveFile.seekg(0);
        [[maybe_unused]] const bool saveRead = saveFile
                                                   .read(reinterpret_cast<char*>(saveData_.data()),
                                                         static_cast<std::streamsize>(copyLength))
                                                   .good();
    }
    eepromCommand_.clear();
    eepromReadBits_.clear();
    eepromReadPosition_ = 0U;
    soundFifoRead_.fill(0U);
    soundFifoWrite_.fill(0U);
    soundFifoCount_.fill(0U);
    directSoundSample_.fill(0);
    timerCounter_.fill(0U);
    timerPrescalerPhase_.fill(0U);
    soundChannelEnabled_.fill(false);
    soundLength_.fill(0U);
    soundVolume_.fill(0U);
    soundEnvelopeTimer_.fill(0U);
    soundTimer_.fill(0U);
    soundPosition_.fill(0U);
    waveRam_.fill(0U);
    sweepShadowFrequency_ = 0U;
    sweepTimer_ = 0U;
    frameSequencerCycles_ = 0U;
    frameSequencerStep_ = 0U;
    noiseOutputHigh_ = false;
    noiseLfsr_ = 0x4000U;
    audioSampleRemainder_ = 0U;
    dmaSource_.fill(0U);
    dmaDestination_.fill(0U);
    saveIdleFrames_ = 0U;
    saveDirtyFrames_ = 0U;
    audioSamples_.clear();
    flashCommandState_ = 0U;
    flashCommand_ = 0U;
    flashBank_ = 0U;
    saveProbeOffsets_.fill(0U);
    saveProbeValues_.fill(0U);
    saveDirty_ = false;
    ewram_.assign(externalWorkRamSize, 0);
    iwram_.assign(internalWorkRamSize, 0);
    vram_.assign(videoRamSize, 0);
    palette_.assign(paletteRamSize, 0);
    oam_.assign(objectRamSize, 0);
    io_.assign(ioSize, 0);
    // The BIOS leaves SOUNDBIAS at its 0x200 midpoint.
    io_[soundBiasOffset + 1U] = 0x02U;
    // The BIOS boot leaves RCNT at 0x8000 (serial port in general-purpose mode). Games read
    // this to tell a normal cartridge boot from a link-cable boot: Sonic Advance 2 checks
    // (RCNT & 0xC000) == 0x8000 and otherwise starts as a single-cartridge multiplayer guest.
    io_[serialModeControlOffset + 1U] = 0x80U;
    pixels_.assign(static_cast<std::size_t>(screenWidth) * screenHeight, 0xFF000000U);
    bios_ = BuildBios();
    biosLatch_ = biosStartupLatch;
    std::fill(std::begin(registers_), std::end(registers_), 0U);
    bankedStackPointer_.fill(0U);
    bankedLinkRegister_.fill(0U);
    savedStatus_.fill(0U);
    userHighRegisters_.fill(0U);
    fiqHighRegisters_.fill(0U);
    // The BIOS boot sequence leaves these stack pointers and starts the cartridge in System mode.
    registers_[13] = internalWorkRamBase + internalWorkRamSize - 0x100U;
    bankedStackPointer_[BankIndex(processorModeIrq)] =
        internalWorkRamBase + internalWorkRamSize - 0x60U;
    bankedStackPointer_[BankIndex(processorModeSupervisor)] =
        internalWorkRamBase + internalWorkRamSize - 0x20U;
    registers_[15] = cartridgeBase;
    cpsr_ = processorModeSystem;
    displayControl_ = 0;
    keyInput_ = 0x03FF;
    videoCycles_ = 0U;
    pendingCycles_ = 0U;
    dmaStallCycles_ = 0U;
    affineReference_ = {};
    intrWaitMask_ = 0U;
    intrWaitReturnAddress_ = 0U;
    intrWaitMode_ = 0U;
    biosBusyCycles_ = 0U;
    biosBusyReturnAddress_ = 0U;
    biosBusyMode_ = 0U;
    intrWaitActive_ = false;
    halted_ = false;
    frameComplete_ = false;
    loggedUnimplementedInstruction_ = false;
    instructionsExecuted_ = 0U;
    unimplementedInstructionAddress_ = 0U;
    unimplementedInstruction_ = 0U;
    unsupportedSoftwareInterruptAddress_ = 0U;
    unsupportedSoftwareInterruptNumber_ = 0U;
    loggedUnsupportedSoftwareInterrupt_ = false;
    romHashValid_ = false;
    loaded_ = true;
    return true;
}

bool EmulatorCore::Unload()
{
    FlushSave();
    if (saveDirty_)
    {
        return false;
    }
    memory::Vector<std::uint8_t>().swap(rom_);
    memory::Vector<std::uint32_t>().swap(pixels_);
    memory::Vector<std::int16_t>().swap(audioSamples_);
    memory::Vector<std::uint8_t>().swap(ewram_);
    memory::Vector<std::uint8_t>().swap(iwram_);
    memory::Vector<std::uint8_t>().swap(vram_);
    memory::Vector<std::uint8_t>().swap(palette_);
    memory::Vector<std::uint8_t>().swap(oam_);
    memory::Vector<std::uint8_t>().swap(io_);
    memory::Vector<std::uint8_t>().swap(saveData_);
    memory::Vector<std::uint8_t>().swap(eepromCommand_);
    memory::Vector<std::uint8_t>().swap(eepromReadBits_);
    savePath_.clear();
    saveType_ = saveTypeNone;
    flashCommandState_ = 0U;
    flashCommand_ = 0U;
    flashBank_ = 0U;
    saveProbeOffsets_.fill(0U);
    saveProbeValues_.fill(0U);
    eepromAddressBits_ = 6U;
    eepromReadPosition_ = 0U;
    saveDirty_ = false;
    saveTypeInferred_ = false;
    soundFifoRead_.fill(0U);
    soundFifoWrite_.fill(0U);
    soundFifoCount_.fill(0U);
    directSoundSample_.fill(0);
    timerCounter_.fill(0U);
    timerPrescalerPhase_.fill(0U);
    soundChannelEnabled_.fill(false);
    soundLength_.fill(0U);
    soundVolume_.fill(0U);
    soundEnvelopeTimer_.fill(0U);
    soundTimer_.fill(0U);
    soundPosition_.fill(0U);
    waveRam_.fill(0U);
    sweepShadowFrequency_ = 0U;
    sweepTimer_ = 0U;
    frameSequencerCycles_ = 0U;
    frameSequencerStep_ = 0U;
    noiseOutputHigh_ = false;
    noiseLfsr_ = 0x4000U;
    audioSampleRemainder_ = 0U;
    dmaSource_.fill(0U);
    dmaDestination_.fill(0U);
    saveIdleFrames_ = 0U;
    saveDirtyFrames_ = 0U;
    memory::Vector<std::uint8_t>().swap(bios_);
    biosLatch_ = 0U;
    std::fill(std::begin(registers_), std::end(registers_), 0U);
    bankedStackPointer_.fill(0U);
    bankedLinkRegister_.fill(0U);
    savedStatus_.fill(0U);
    userHighRegisters_.fill(0U);
    fiqHighRegisters_.fill(0U);
    displayControl_ = 0U;
    keyInput_ = 0x03FFU;
    videoCycles_ = 0U;
    cpsr_ = processorModeSystem;
    pendingCycles_ = 0U;
    dmaStallCycles_ = 0U;
    affineReference_ = {};
    intrWaitMask_ = 0U;
    intrWaitReturnAddress_ = 0U;
    intrWaitMode_ = 0U;
    biosBusyCycles_ = 0U;
    biosBusyReturnAddress_ = 0U;
    biosBusyMode_ = 0U;
    intrWaitActive_ = false;
    halted_ = false;
    frameComplete_ = false;
    loggedUnimplementedInstruction_ = false;
    instructionsExecuted_ = 0U;
    unimplementedInstructionAddress_ = 0U;
    unimplementedInstruction_ = 0U;
    unsupportedSoftwareInterruptAddress_ = 0U;
    unsupportedSoftwareInterruptNumber_ = 0U;
    loggedUnsupportedSoftwareInterrupt_ = false;
    romHashValid_ = false;
    loaded_ = false;
    return true;
}

void EmulatorCore::FlushSave()
{
    if (saveDirty_ && (!persistSave_ || savePath_.empty()))
    {
        // Nothing can be written, so drop the pending change instead of blocking Unload forever.
        saveDirty_ = false;
        saveIdleFrames_ = 0U;
        saveDirtyFrames_ = 0U;
        return;
    }
    if (!saveDirty_)
    {
        return;
    }
    if (WriteFileReplacing(std::filesystem::path(savePath_), saveData_))
    {
        saveDirty_ = false;
        saveIdleFrames_ = 0U;
        saveDirtyFrames_ = 0U;
        return;
    }
    // Retry after another idle period instead of on every frame.
    saveIdleFrames_ = 0U;
    saveDirtyFrames_ = 0U;
    GBA_LOG_WARNING("Could not persist cartridge save: %s", savePath_.c_str());
}

void EmulatorCore::MarkSaveDirty()
{
    saveDirty_ = true;
    saveIdleFrames_ = 0U;
}

template <typename Archive, typename Core>
void EmulatorCore::VisitState(Archive& archive, Core& core, std::uint32_t version)
{
    // The ROM, BIOS, and save path come from Load; audio samples and diagnostics are per frame.
    archive.Buffer(core.pixels_, static_cast<std::size_t>(screenWidth) * screenHeight);
    archive.Buffer(core.ewram_, externalWorkRamSize);
    archive.Buffer(core.iwram_, internalWorkRamSize);
    archive.Buffer(core.vram_, videoRamSize);
    archive.Buffer(core.palette_, paletteRamSize);
    archive.Buffer(core.oam_, objectRamSize);
    archive.Buffer(core.io_, ioSize);
    archive.Buffer(core.saveData_, maximumSaveDataSize);
    archive.Buffer(core.eepromCommand_, maximumEepromCommandBits);
    archive.Buffer(core.eepromReadBits_, eepromReadResponseBits);
    archive.Field(core.soundFifoRead_);
    archive.Field(core.soundFifoWrite_);
    archive.Field(core.soundFifoCount_);
    archive.Field(core.audioSampleRemainder_);
    archive.Field(core.videoCycles_);
    archive.Field(core.instructionsExecuted_);
    archive.Field(core.eepromReadPosition_);
    archive.Field(core.registers_);
    archive.Field(core.bankedStackPointer_);
    archive.Field(core.bankedLinkRegister_);
    archive.Field(core.savedStatus_);
    archive.Field(core.userHighRegisters_);
    archive.Field(core.fiqHighRegisters_);
    archive.Field(core.cpsr_);
    archive.Field(core.biosLatch_);
    archive.Field(core.pendingCycles_);
    archive.Field(core.dmaStallCycles_);
    archive.Field(core.intrWaitReturnAddress_);
    archive.Field(core.intrWaitMode_);
    archive.Field(core.affineReference_);
    archive.Field(core.dmaSource_);
    archive.Field(core.dmaDestination_);
    archive.Field(core.soundLength_);
    archive.Field(core.soundTimer_);
    archive.Field(core.soundPosition_);
    archive.Field(core.sweepShadowFrequency_);
    archive.Field(core.frameSequencerCycles_);
    archive.Field(core.timerCounter_);
    archive.Field(core.timerPrescalerPhase_);
    archive.Field(core.saveProbeOffsets_);
    archive.Field(core.noiseLfsr_);
    archive.Field(core.displayControl_);
    archive.Field(core.keyInput_);
    archive.Field(core.intrWaitMask_);
    archive.Field(core.soundVolume_);
    archive.Field(core.soundEnvelopeTimer_);
    archive.Field(core.waveRam_);
    archive.Field(core.soundFifo_);
    archive.Field(core.directSoundSample_);
    archive.Field(core.soundChannelEnabled_);
    archive.Field(core.saveProbeValues_);
    archive.Field(core.sweepTimer_);
    archive.Field(core.frameSequencerStep_);
    archive.Field(core.saveType_);
    archive.Field(core.flashCommandState_);
    archive.Field(core.flashCommand_);
    archive.Field(core.flashBank_);
    archive.Field(core.eepromAddressBits_);
    archive.Field(core.noiseOutputHigh_);
    archive.Field(core.saveTypeInferred_);
    archive.Field(core.intrWaitActive_);
    archive.Field(core.halted_);
    archive.Field(core.frameComplete_);
    if (version >= 2U)
    {
        archive.Field(core.biosBusyCycles_);
        archive.Field(core.biosBusyReturnAddress_);
        archive.Field(core.biosBusyMode_);
    }
}

bool EmulatorCore::StateIsConsistent() const
{
    const std::size_t expectedSaveSize = saveType_ == saveTypeSram       ? 32U * 1024U
                                         : saveType_ == saveTypeFlash64  ? 64U * 1024U
                                         : saveType_ == saveTypeFlash128 ? 128U * 1024U
                                         : saveType_ == saveTypeEeprom
                                             ? eepromAddressBits_ == 6U ? 512U : 8U * 1024U
                                             : 0U;
    const auto fifoIndexValid = [this](std::size_t fifo)
    {
        const auto size = soundFifo_[fifo].size();
        return soundFifoRead_[fifo] < size && soundFifoWrite_[fifo] < size &&
               soundFifoCount_[fifo] <= size;
    };
    return pixels_.size() == static_cast<std::size_t>(screenWidth) * screenHeight &&
           ewram_.size() == externalWorkRamSize && iwram_.size() == internalWorkRamSize &&
           vram_.size() == videoRamSize && palette_.size() == paletteRamSize &&
           oam_.size() == objectRamSize && io_.size() == ioSize && saveType_ <= saveTypeEeprom &&
           (eepromAddressBits_ == 6U || eepromAddressBits_ == 14U) &&
           saveData_.size() == expectedSaveSize && flashBank_ <= 1U &&
           eepromReadPosition_ <= eepromReadBits_.size() && fifoIndexValid(0U) &&
           fifoIndexValid(1U);
}

std::uint64_t EmulatorCore::RomHash() const
{
    if (!romHashValid_)
    {
        romHash_ = HashBytes(rom_);
        romHashValid_ = true;
    }
    return romHash_;
}

memory::Vector<std::uint8_t> EmulatorCore::SaveState() const
{
    memory::Vector<std::uint8_t> state;
    if (!loaded_)
    {
        return state;
    }
    state.reserve(1024U * 1024U);
    StateWriter writer(state);
    writer.Field(stateMagic);
    writer.Field(stateVersion);
    writer.Field(static_cast<std::uint32_t>(rom_.size()));
    writer.Field(RomHash());
    VisitState(writer, *this, stateVersion);
    const auto checksum = HashBytes(state);
    writer.Field(checksum);
    return state;
}

bool EmulatorCore::LoadState(std::span<const std::uint8_t> state)
{
    if (!loaded_ || state.size() < stateHeaderSize + stateChecksumSize)
    {
        return false;
    }
    const auto body = state.first(state.size() - stateChecksumSize);
    StateReader checksumReader(state.last(stateChecksumSize));
    std::uint64_t checksum = 0U;
    checksumReader.Field(checksum);
    if (checksum != HashBytes(body))
    {
        return false;
    }
    StateReader reader(body);
    std::array<char, stateMagic.size()> magic{};
    std::uint32_t version = 0U;
    std::uint32_t romSize = 0U;
    std::uint64_t romHash = 0U;
    reader.Field(magic);
    reader.Field(version);
    reader.Field(romSize);
    reader.Field(romHash);
    if (magic != stateMagic || version < oldestStateVersion || version > stateVersion ||
        romSize != rom_.size() || romHash != RomHash())
    {
        return false;
    }

    // Keep the current machine so a state that does not fit can be undone.
    const auto previousState = SaveState();
    const auto previousSaveData = saveData_;
    // Fields an older checkpoint does not hold take their reset values.
    biosBusyCycles_ = 0U;
    biosBusyReturnAddress_ = 0U;
    biosBusyMode_ = 0U;
    VisitState(reader, *this, version);
    if (!reader.Finished() || !StateIsConsistent())
    {
        StateReader restore(std::span<const std::uint8_t>(previousState)
                                .subspan(stateHeaderSize, previousState.size() - stateHeaderSize -
                                                              stateChecksumSize));
        VisitState(restore, *this, stateVersion);
        return false;
    }
    audioSamples_.clear();
    // The checkpoint's save memory replaces the cartridge's, so write it out like a game save.
    if (saveData_ != previousSaveData)
    {
        MarkSaveDirty();
    }
    return true;
}

bool EmulatorCore::SaveStateFile(std::string_view path) const
{
    const auto state = SaveState();
    return !state.empty() && WriteFileReplacing(std::filesystem::path(std::string(path)), state);
}

bool EmulatorCore::LoadStateFile(std::string_view path)
{
    std::ifstream file(std::string(path), std::ios::binary | std::ios::ate);
    if (!file)
    {
        return false;
    }
    const auto length = static_cast<std::streamoff>(file.tellg());
    if (length <= 0 || static_cast<std::uintmax_t>(length) > maximumStateFileSize)
    {
        return false;
    }
    memory::Vector<std::uint8_t> state(static_cast<std::size_t>(length));
    file.seekg(0);
    if (!file.read(reinterpret_cast<char*>(state.data()), length))
    {
        return false;
    }
    return LoadState(state);
}

std::uint16_t EmulatorCore::RawIo16(std::uint32_t offset) const
{
    return static_cast<std::uint16_t>(io_[offset] |
                                      (static_cast<std::uint16_t>(io_[offset + 1U]) << 8U));
}

std::uint32_t EmulatorCore::RawIo32(std::uint32_t offset) const
{
    return static_cast<std::uint32_t>(RawIo16(offset)) |
           (static_cast<std::uint32_t>(RawIo16(offset + 2U)) << 16U);
}

bool EmulatorCore::IsEepromAddress(std::uint32_t address) const
{
    // Carts up to 16 MiB decode EEPROM across 0x0D000000-0x0DFFFFFF; larger carts keep that
    // ROM space and expose the chip only at 0x0DFFFF00 and above.
    return (address >> 24U) == 0x0DU &&
           (rom_.size() <= largeCartridgeSize || address >= largeCartridgeEepromBase);
}

std::uint8_t EmulatorCore::Read8(std::uint32_t address) const
{
    const auto region = address >> 24U;
    if ((region == 0x0EU || region == 0x0FU) &&
        (saveType_ == saveTypeSram || saveType_ == saveTypeFlash64 ||
         saveType_ == saveTypeFlash128))
    {
        return ReadCartridgeSave(address);
    }
    if (region == 0U && address < biosSize && !bios_.empty())
    {
        // The BIOS is readable only while executing inside it; other reads see the last opcode
        // the BIOS fetched.
        if (registers_[15] < biosSize)
        {
            return bios_[address];
        }
        return static_cast<std::uint8_t>(biosLatch_ >> ((address & 3U) * 8U));
    }
    if (region == (externalWorkRamBase >> 24U))
    {
        return ewram_[(address - externalWorkRamBase) & (externalWorkRamSize - 1U)];
    }
    if (region == (internalWorkRamBase >> 24U))
    {
        return iwram_[(address - internalWorkRamBase) & (internalWorkRamSize - 1U)];
    }
    if (region == (ioBase >> 24U))
    {
        // GBA I/O has no general 0x400-byte mirrors; unmapped reads are open bus here.
        if (address >= ioBase + ioSize)
        {
            return 0U;
        }
        if (address >= displayStatusAddress && address < displayStatusAddress + 2U)
        {
            const auto line =
                static_cast<std::uint32_t>((videoCycles_ / cyclesPerScanline) % scanlinesPerFrame);
            const auto cycleInLine = static_cast<std::uint32_t>(videoCycles_ % cyclesPerScanline);
            auto status = static_cast<std::uint16_t>(io_[displayStatusAddress - ioBase] & 0xF8U);
            // VBlank is asserted for lines 160-226 and clears on line 227.
            status |= line >= visibleScanlines && line < scanlinesPerFrame - 1U ? 1U : 0U;
            status |= cycleInLine >= hblankStartCycle ? 2U : 0U;
            status |= line == io_[displayStatusAddress + 1U - ioBase] ? 4U : 0U;
            return static_cast<std::uint8_t>(status >> ((address & 1U) * 8U));
        }
        if (address >= verticalCountAddress && address < verticalCountAddress + 2U)
        {
            const auto line =
                static_cast<std::uint16_t>((videoCycles_ / cyclesPerScanline) % scanlinesPerFrame);
            return static_cast<std::uint8_t>(line >> ((address & 1U) * 8U));
        }
        if (address >= keypadAddress && address <= keypadAddress + 1U)
        {
            return static_cast<std::uint8_t>(keyInput_ >> ((address & 1U) * 8U));
        }
        if (address >= timerRegisterBase && address < timerRegisterBase + 4U * timerRegisterStride)
        {
            const auto timerOffset = address - timerRegisterBase;
            const auto timer = timerOffset / timerRegisterStride;
            const auto registerOffset = timerOffset % timerRegisterStride;
            if (registerOffset < 2U)
            {
                return static_cast<std::uint8_t>(timerCounter_[timer] >> (registerOffset * 8U));
            }
        }
        const auto ioOffset = address - ioBase;
        if (ioOffset >= soundRegistersStart && ioOffset < soundRegistersEnd)
        {
            return ReadSoundRegister(ioOffset);
        }
        // DMA source, destination, and word-count registers are write-only.
        if (address >= dmaRegisterBase && address < dmaRegisterBase + 4U * dmaChannelStride &&
            (address - dmaRegisterBase) % dmaChannelStride < dmaControlOffset)
        {
            return 0U;
        }
        return io_[ioOffset];
    }
    if (region == (paletteRamBase >> 24U))
    {
        return palette_[(address - paletteRamBase) & (paletteRamSize - 1U)];
    }
    if (region == (videoRamBase >> 24U))
    {
        auto offset = (address - videoRamBase) & 0x1FFFFU;
        // The final 32 KiB of the 128 KiB VRAM window mirrors object VRAM.
        if (offset >= videoRamSize)
        {
            offset -= 0x8000U;
        }
        return vram_[offset];
    }
    if (region == (objectRamBase >> 24U))
    {
        return oam_[(address - objectRamBase) & (objectRamSize - 1U)];
    }
    if (region >= 8U && region <= 13U && !rom_.empty())
    {
        const auto offset = static_cast<std::size_t>(address & 0x01FFFFFFU) % rom_.size();
        return rom_[offset];
    }
    return 0;
}

std::uint16_t EmulatorCore::Read16(std::uint32_t address) const
{
    const auto region = address >> 24U;
    if ((region == 0x0EU || region == 0x0FU) &&
        (saveType_ == saveTypeSram || saveType_ == saveTypeFlash64 ||
         saveType_ == saveTypeFlash128))
    {
        // SRAM and Flash sit on an 8-bit bus: wider reads repeat the addressed byte.
        return static_cast<std::uint16_t>(Read8(address) * 0x0101U);
    }
    if (saveType_ == saveTypeEeprom && IsEepromAddress(address))
    {
        return ReadEepromBit();
    }
    const auto alignedAddress = address & ~1U;
    return static_cast<std::uint16_t>(
        Read8(alignedAddress) | (static_cast<std::uint16_t>(Read8(alignedAddress + 1U)) << 8U));
}

std::uint32_t EmulatorCore::Read32(std::uint32_t address) const
{
    const auto region = address >> 24U;
    if ((region == 0x0EU || region == 0x0FU) &&
        (saveType_ == saveTypeSram || saveType_ == saveTypeFlash64 ||
         saveType_ == saveTypeFlash128))
    {
        return static_cast<std::uint32_t>(Read8(address)) * 0x01010101U;
    }
    const auto alignedAddress = address & ~3U;
    return static_cast<std::uint32_t>(Read16(alignedAddress)) |
           (static_cast<std::uint32_t>(Read16(alignedAddress + 2U)) << 16U);
}

std::uint32_t EmulatorCore::ReadCpuWord(std::uint32_t address) const
{
    // ARM7TDMI aligns LDR/SWP reads, then rotates the word by the discarded address bits.
    return std::rotr(Read32(address), static_cast<int>((address & 3U) * 8U));
}

std::uint32_t EmulatorCore::ReadCpuHalfword(std::uint32_t address) const
{
    // ARM7TDMI LDRH discards address bit zero and rotates an odd read right by eight bits
    // across the whole 32-bit register, so the low byte lands in bits 24-31.
    const auto value = static_cast<std::uint32_t>(Read16(address & ~1U));
    return (address & 1U) == 0U ? value : std::rotr(value, 8);
}

std::int32_t EmulatorCore::ReadCpuSignedHalfword(std::uint32_t address) const
{
    // Odd LDRSH is defined as a signed byte read at the original address.
    if ((address & 1U) != 0U)
    {
        return static_cast<std::int8_t>(Read8(address));
    }
    return static_cast<std::int16_t>(Read16(address));
}

void EmulatorCore::Write8(std::uint32_t address, std::uint8_t value)
{
    const auto region = address >> 24U;
    if ((region == 0x0EU || region == 0x0FU) &&
        (saveType_ == saveTypeSram || saveType_ == saveTypeFlash64 ||
         saveType_ == saveTypeFlash128))
    {
        WriteCartridgeSave(address, value);
        return;
    }
    if (region == (externalWorkRamBase >> 24U))
    {
        ewram_[(address - externalWorkRamBase) & (externalWorkRamSize - 1U)] = value;
    }
    else if (region == (internalWorkRamBase >> 24U))
    {
        iwram_[(address - internalWorkRamBase) & (internalWorkRamSize - 1U)] = value;
    }
    else if (region == (ioBase >> 24U) && address < ioBase + ioSize)
    {
        const auto ioOffset = (address - ioBase) & (ioSize - 1U);
        const bool dmaControlHigh =
            address >= dmaRegisterBase && address < dmaRegisterBase + 4U * dmaChannelStride &&
            (address - dmaRegisterBase) % dmaChannelStride == dmaControlOffset + 1U;
        const bool dmaWasEnabled = dmaControlHigh && (io_[ioOffset] & 0x80U) != 0U;
        if (ioOffset >= soundRegistersStart && ioOffset < soundRegistersEnd)
        {
            WriteSoundRegister(ioOffset, value);
        }
        else if (ioOffset == interruptFlagAddress - ioBase ||
                 ioOffset == interruptFlagAddress + 1U - ioBase)
        {
            // IF is a write-one-to-clear register on GBA hardware.
            io_[ioOffset] &= static_cast<std::uint8_t>(~value);
        }
        else if (ioOffset >= timerRegisterBase - ioBase &&
                 ioOffset < timerRegisterBase - ioBase + 4U * timerRegisterStride)
        {
            const auto timerOffset = ioOffset - (timerRegisterBase - ioBase);
            const auto timer = timerOffset / timerRegisterStride;
            const auto registerOffset = timerOffset % timerRegisterStride;
            const auto timerRegisterOffset =
                timerRegisterBase - ioBase + timer * timerRegisterStride;
            const auto controlOffset = timerRegisterOffset + 2U;
            const bool wasEnabled = (io_[controlOffset + 1U] & timerEnableBit) != 0U;
            io_[ioOffset] = value;
            const auto reload = static_cast<std::uint16_t>(
                io_[timerRegisterOffset] |
                (static_cast<std::uint16_t>(io_[timerRegisterOffset + 1U]) << 8U));
            if (registerOffset < 2U)
            {
                if (!wasEnabled)
                {
                    timerCounter_[timer] = reload;
                }
            }
            else if (registerOffset == 3U)
            {
                const bool isEnabled = (io_[controlOffset + 1U] & timerEnableBit) != 0U;
                if (!wasEnabled && isEnabled)
                {
                    timerCounter_[timer] = reload;
                    timerPrescalerPhase_[timer] = 0U;
                }
                else if (!isEnabled)
                {
                    timerPrescalerPhase_[timer] = 0U;
                }
            }
        }
        else if (ioOffset == haltControlOffset)
        {
            // HALTCNT bit 7 selects Stop mode; this core treats Stop like Halt.
            halted_ = true;
        }
        else
        {
            io_[ioOffset] = value;
            // Writing a BG2/BG3 reference point reloads that coordinate's internal counter.
            if (ioOffset >= 0x028U && ioOffset < 0x030U)
            {
                ReloadAffineReference(0U, (ioOffset - 0x028U) / 4U);
            }
            else if (ioOffset >= 0x038U && ioOffset < 0x040U)
            {
                ReloadAffineReference(1U, (ioOffset - 0x038U) / 4U);
            }
        }
        if ((address & ~1U) == displayControlAddress)
        {
            auto current = displayControl_;
            const auto shift = static_cast<unsigned>((address & 1U) * 8U);
            current = static_cast<std::uint16_t>((current & ~(0xFFU << shift)) |
                                                 (static_cast<std::uint32_t>(value) << shift));
            displayControl_ = current;
        }
        if (dmaControlHigh && !dmaWasEnabled && (value & 0x80U) != 0U)
        {
            // Enabling a channel copies SAD and DAD into its internal counters, then starts an
            // immediate transfer if that is the selected timing.
            const auto channel = (address - dmaRegisterBase) / dmaChannelStride;
            const auto registerOffset = dmaRegisterBase - ioBase + channel * dmaChannelStride;
            dmaSource_[channel] =
                RawIo32(registerOffset) & (channel == 0U ? 0x07FFFFFFU : 0x0FFFFFFFU);
            dmaDestination_[channel] =
                RawIo32(registerOffset + 4U) & (channel == 3U ? 0x0FFFFFFFU : 0x07FFFFFFU);
            TriggerDma(channel);
        }
    }
    else if (region == (paletteRamBase >> 24U))
    {
        const auto offset = (address - paletteRamBase) & (paletteRamSize - 2U);
        // Palette memory is halfword-only; byte stores drive both byte lanes.
        palette_[offset] = value;
        palette_[offset + 1U] = value;
    }
    else if (region == (videoRamBase >> 24U))
    {
        auto offset = (address - videoRamBase) & 0x1FFFFU;
        // The final 32 KiB of the 128 KiB VRAM window mirrors object VRAM.
        if (offset >= videoRamSize)
        {
            offset -= 0x8000U;
        }
        const auto mode = displayControl_ & 7U;
        const auto backgroundVramSize = mode <= 2U ? 0x10000U : mode <= 5U ? 0x14000U : 0U;
        if (offset < backgroundVramSize)
        {
            // Background VRAM byte stores duplicate the byte across its halfword.
            const auto halfwordOffset = offset & ~std::size_t{1U};
            vram_[halfwordOffset] = value;
            vram_[halfwordOffset + 1U] = value;
        }
        // OBJ VRAM is halfword-only, so byte stores there have no effect.
    }
    else if (region == (objectRamBase >> 24U))
    {
        // OAM is halfword-only; byte stores are ignored by the GBA.
    }
}

void EmulatorCore::Write16(std::uint32_t address, std::uint16_t value)
{
    if (saveType_ == saveTypeEeprom && IsEepromAddress(address))
    {
        WriteEepromBit(value);
        return;
    }
    if (((address >> 24U) == 0x0EU || (address >> 24U) == 0x0FU) &&
        (saveType_ == saveTypeSram || saveType_ == saveTypeFlash64 ||
         saveType_ == saveTypeFlash128))
    {
        // The 8-bit save bus stores only the byte lane selected by the address.
        Write8(address, static_cast<std::uint8_t>(value >> ((address & 1U) * 8U)));
        return;
    }
    // Halfword bus accesses ignore address bit zero on the GBA.
    address &= ~1U;
    const auto region = address >> 24U;
    if (region == (paletteRamBase >> 24U))
    {
        const auto offset = (address - paletteRamBase) & (paletteRamSize - 2U);
        palette_[offset] = static_cast<std::uint8_t>(value);
        palette_[offset + 1U] = static_cast<std::uint8_t>(value >> 8U);
        return;
    }
    if (region == (videoRamBase >> 24U))
    {
        auto offset = (address - videoRamBase) & 0x1FFFFU;
        // Keep the 96 KiB physical VRAM mirror consistent for halfword writes.
        if (offset >= videoRamSize)
        {
            offset -= 0x8000U;
        }
        vram_[offset] = static_cast<std::uint8_t>(value);
        vram_[offset + 1U] = static_cast<std::uint8_t>(value >> 8U);
        return;
    }
    if (region == (objectRamBase >> 24U))
    {
        const auto offset = (address - objectRamBase) & (objectRamSize - 2U);
        oam_[offset] = static_cast<std::uint8_t>(value);
        oam_[offset + 1U] = static_cast<std::uint8_t>(value >> 8U);
        return;
    }
    Write8(address, static_cast<std::uint8_t>(value));
    Write8(address + 1U, static_cast<std::uint8_t>(value >> 8U));
}

void EmulatorCore::Write32(std::uint32_t address, std::uint32_t value)
{
    if (((address >> 24U) == 0x0EU || (address >> 24U) == 0x0FU) &&
        (saveType_ == saveTypeSram || saveType_ == saveTypeFlash64 ||
         saveType_ == saveTypeFlash128))
    {
        Write8(address, static_cast<std::uint8_t>(value >> ((address & 3U) * 8U)));
        return;
    }
    // Word bus accesses ignore address bits 0-1; without this a store to base + 3 would split
    // into halfwords at base + 2 and base + 4 and overwrite part of the following word.
    address &= ~3U;
    Write16(address, static_cast<std::uint16_t>(value));
    Write16(address + 2U, static_cast<std::uint16_t>(value >> 16U));
}

std::uint8_t EmulatorCore::ReadCartridgeSave(std::uint32_t address) const
{
    const auto offset = static_cast<std::size_t>(address & 0xFFFFU);
    if (saveType_ == saveTypeSram)
    {
        return saveData_[offset & (saveData_.size() - 1U)];
    }
    if (flashCommand_ == 0x90U)
    {
        if (offset == 0U)
        {
            return 0xC2U;
        }
        if (offset == 1U)
        {
            return saveType_ == saveTypeFlash128 ? 0x09U : 0x1CU;
        }
    }
    if (flashCommand_ == 0xB0U && offset == 0U)
    {
        return flashBank_;
    }
    const auto bankOffset =
        saveType_ == saveTypeFlash128 ? static_cast<std::size_t>(flashBank_) * 0x10000U : 0U;
    return saveData_[(bankOffset + offset) % saveData_.size()];
}

void EmulatorCore::WriteCartridgeSave(std::uint32_t address, std::uint8_t value)
{
    const auto offset = static_cast<std::size_t>(address & 0xFFFFU);
    if (saveType_ == saveTypeSram && saveTypeInferred_)
    {
        const auto replaySaveProbe = [this](std::size_t count)
        {
            for (std::size_t index = 0U; index < count; ++index)
            {
                const auto saveOffset =
                    static_cast<std::size_t>(saveProbeOffsets_[index]) & (saveData_.size() - 1U);
                if (saveData_[saveOffset] != saveProbeValues_[index])
                {
                    saveData_[saveOffset] = saveProbeValues_[index];
                    MarkSaveDirty();
                }
            }
            flashCommandState_ = 0U;
        };
        if (flashCommandState_ == 0U && offset == 0x5555U && value == 0xAAU)
        {
            saveProbeOffsets_[0] = static_cast<std::uint16_t>(offset);
            saveProbeValues_[0] = value;
            flashCommandState_ = 1U;
            return;
        }
        if (flashCommandState_ == 1U)
        {
            if (offset == 0x2AAAU && value == 0x55U)
            {
                saveProbeOffsets_[1] = static_cast<std::uint16_t>(offset);
                saveProbeValues_[1] = value;
                flashCommandState_ = 2U;
                return;
            }
            replaySaveProbe(1U);
        }
        else if (flashCommandState_ == 2U)
        {
            if (offset == 0x5555U && (value == 0x90U || value == 0xF0U || value == 0xA0U ||
                                      value == 0x80U || value == 0xB0U))
            {
                saveType_ = saveTypeFlash64;
                saveTypeInferred_ = false;
                saveData_.assign(64U * 1024U, 0xFFU);
                MarkSaveDirty();
            }
            else
            {
                replaySaveProbe(2U);
            }
        }
    }
    if (saveType_ == saveTypeSram)
    {
        const auto saveOffset = offset & (saveData_.size() - 1U);
        if (saveData_[saveOffset] != value)
        {
            saveData_[saveOffset] = value;
            MarkSaveDirty();
        }
        return;
    }

    switch (flashCommandState_)
    {
    case 0U:
        if (offset == 0x5555U && value == 0xAAU)
        {
            flashCommandState_ = 1U;
        }
        else if (value == 0xF0U)
        {
            flashCommand_ = 0U;
        }
        break;
    case 1U:
        flashCommandState_ = offset == 0x2AAAU && value == 0x55U ? 2U : 0U;
        break;
    case 2U:
        flashCommandState_ = 0U;
        if (offset == 0x5555U)
        {
            flashCommand_ = value;
            if (value == 0xA0U)
            {
                flashCommandState_ = 3U;
            }
            else if (value == 0x80U)
            {
                flashCommandState_ = 4U;
            }
            else if (value == 0xB0U)
            {
                flashCommandState_ = 7U;
            }
        }
        break;
    case 3U:
    {
        const auto bankOffset =
            saveType_ == saveTypeFlash128 ? static_cast<std::size_t>(flashBank_) * 0x10000U : 0U;
        const auto saveOffset = (bankOffset + offset) % saveData_.size();
        saveData_[saveOffset] &= value;
        MarkSaveDirty();
        flashCommandState_ = 0U;
        flashCommand_ = 0U;
        break;
    }
    case 4U:
        flashCommandState_ = offset == 0x5555U && value == 0xAAU ? 5U : 0U;
        break;
    case 5U:
        flashCommandState_ = offset == 0x2AAAU && value == 0x55U ? 6U : 0U;
        break;
    case 6U:
        if (value == 0x10U && offset == 0x5555U)
        {
            std::fill(saveData_.begin(), saveData_.end(), 0xFFU);
            MarkSaveDirty();
        }
        else if (value == 0x30U)
        {
            const auto sectorBase =
                (static_cast<std::size_t>(flashBank_) * 0x10000U + offset) & ~std::size_t{0x0FFFU};
            const auto sectorEnd = std::min(sectorBase + 0x1000U, saveData_.size());
            std::fill(saveData_.begin() + static_cast<std::ptrdiff_t>(sectorBase),
                      saveData_.begin() + static_cast<std::ptrdiff_t>(sectorEnd), 0xFFU);
            MarkSaveDirty();
        }
        flashCommandState_ = 0U;
        flashCommand_ = 0U;
        break;
    case 7U:
        if (offset == 0U && saveType_ == saveTypeFlash128)
        {
            flashBank_ = value & 1U;
        }
        flashCommandState_ = 0U;
        flashCommand_ = 0U;
        break;
    default:
        flashCommandState_ = 0U;
        break;
    }
}

std::uint16_t EmulatorCore::ReadEepromBit() const
{
    if (eepromReadPosition_ < eepromReadBits_.size())
    {
        return eepromReadBits_[eepromReadPosition_++];
    }
    return 1U;
}

void EmulatorCore::WriteEepromBit(std::uint16_t value)
{
    if (eepromCommand_.empty() && (value & 1U) == 0U)
    {
        return;
    }
    eepromCommand_.push_back(static_cast<std::uint8_t>(value & 1U));
    if (eepromCommand_.size() > 82U)
    {
        eepromCommand_.clear();
        return;
    }
    if (eepromCommand_.size() < 2U)
    {
        return;
    }
    // The EEPROM request is two command bits, then address bits, data (for writes), and a stop bit.
    // The chip ignores the stop bit's value: Nintendo's EEPROM library leaves the last halfword of
    // its request buffer unset, so it holds whatever was on the stack and is often 1.
    const auto addressLength = 2U + eepromAddressBits_;
    const bool writeCommand = eepromCommand_[1] == 0U;
    const auto expectedLength = addressLength + (writeCommand ? 64U : 0U) + 1U;
    if (eepromCommand_.size() < expectedLength)
    {
        return;
    }

    std::size_t block = 0U;
    for (std::size_t bit = 0U; bit < eepromAddressBits_; ++bit)
    {
        block = (block << 1U) | eepromCommand_[2U + bit];
    }
    const auto offset = (block * 8U) % saveData_.size();
    if (writeCommand)
    {
        for (std::size_t byte = 0U; byte < 8U; ++byte)
        {
            std::uint8_t data = 0U;
            for (std::size_t bit = 0U; bit < 8U; ++bit)
            {
                data = static_cast<std::uint8_t>((data << 1U) |
                                                 eepromCommand_[addressLength + byte * 8U + bit]);
            }
            saveData_[offset + byte] = data;
        }
        MarkSaveDirty();
    }
    else
    {
        eepromReadBits_.clear();
        eepromReadBits_.insert(eepromReadBits_.end(), 4U, 0U);
        for (std::size_t byte = 0U; byte < 8U; ++byte)
        {
            for (int bit = 7; bit >= 0; --bit)
            {
                eepromReadBits_.push_back(
                    static_cast<std::uint8_t>((saveData_[offset + byte] >> bit) & 1U));
            }
        }
        eepromReadPosition_ = 0U;
    }
    eepromCommand_.clear();
}

void EmulatorCore::StepArm()
{
    ++instructionsExecuted_;
    const auto address = registers_[15];
    const auto instruction = Read32(address);
    registers_[15] += 4U;
    const auto condition = instruction >> armConditionShift;
    const bool n = (cpsr_ & flagNegative) != 0U;
    const bool z = (cpsr_ & flagZero) != 0U;
    const bool c = (cpsr_ & flagCarry) != 0U;
    const bool v = (cpsr_ & flagOverflow) != 0U;
    // ARM condition fields are ordered EQ, NE, CS, CC, MI, PL, VS, VC, HI, LS,
    // GE, LT, GT, LE, AL, and the reserved NV condition.
    const std::array<bool, 16> conditions{
        z,       !z,     c,      !c,           n,           !n,   v,    !v, c && !z,
        !c || z, n == v, n != v, !z && n == v, z || n != v, true, false};
    if (!conditions[condition])
    {
        return;
    }
    // SWI delegates BIOS services such as CpuSet to the software-interrupt handler.
    if ((instruction & 0x0F000000U) == 0x0F000000U)
    {
        // The BIOS reads an ARM SWI's function number from comment bits 16-23.
        HandleSoftwareInterrupt((instruction >> 16U) & 0xFFU);
        return;
    }
    // BX uses bit zero of its target to switch between ARM and Thumb state.
    if ((instruction & 0x0FFFFFF0U) == 0x012FFF10U)
    {
        const auto target = registers_[instruction & 15U];
        cpsr_ = (cpsr_ & ~(1U << 5U)) | ((target & 1U) << 5U);
        registers_[15] = target & (IsThumb(cpsr_) ? ~1U : ~3U);
        return;
    }
    // MRS/MSR read or update CPSR fields used by startup and exception setup code.
    if ((instruction & armMrsMask) == armMrsPattern)
    {
        const auto destination = (instruction >> 12U) & 15U;
        const bool savedStatus = (instruction & (1U << 22U)) != 0U;
        registers_[destination] = savedStatus ? SavedStatus() : cpsr_;
        return;
    }
    if ((instruction & armMsrRegisterMask) == armMsrRegisterPattern ||
        (instruction & armMsrImmediateMask) == armMsrImmediatePattern)
    {
        const bool immediate = (instruction & (1U << 25U)) != 0U;
        const auto source =
            immediate
                ? std::rotr(instruction & 0xFFU, static_cast<int>(((instruction >> 8U) & 15U) * 2U))
                : registers_[instruction & 15U];
        const auto fields = (instruction >> 16U) & 15U;
        std::uint32_t writeMask = 0U;
        for (std::uint32_t field = 0; field < 4U; ++field)
        {
            if ((fields & (1U << field)) != 0U)
            {
                writeMask |= 0xFFU << (field * 8U);
            }
        }
        if ((instruction & (1U << 22U)) != 0U)
        {
            SetSavedStatus((SavedStatus() & ~writeMask) | (source & writeMask));
        }
        else
        {
            // User mode may change only the condition flags, and MSR never changes the T bit.
            if ((cpsr_ & processorModeMask) == processorModeUser)
            {
                writeMask &= 0xFF000000U;
            }
            writeMask &= ~thumbStateBit;
            SwitchProcessorMode((cpsr_ & ~writeMask) | (source & writeMask));
        }
        return;
    }
    // SWP/SWPB perform an indivisible memory exchange in hardware.
    if ((instruction & armSwapMask) == armSwapPattern)
    {
        const auto base = registers_[(instruction >> 16U) & 15U];
        const auto destination = (instruction >> 12U) & 15U;
        const auto source = registers_[instruction & 15U];
        const auto swapWidth = (instruction & (1U << 22U)) != 0U ? 8U : 32U;
        AddDataCycles(base, swapWidth);
        AddDataCycles(base, swapWidth);
        pendingCycles_ += 1U;
        if ((instruction & (1U << 22U)) != 0U)
        {
            const auto previous = Read8(base);
            Write8(base, static_cast<std::uint8_t>(source));
            registers_[destination] = previous;
        }
        else
        {
            const auto previous = ReadCpuWord(base);
            Write32(base, source);
            registers_[destination] = previous;
        }
        return;
    }
    // B/BL add a signed PC-relative displacement; BL also saves the return address in LR.
    if ((instruction & armBranchMask) == armBranchPattern)
    {
        const auto displacement = static_cast<std::int32_t>(instruction << 8U) >> 6U;
        if ((instruction & (1U << 24U)) != 0U)
        {
            registers_[14] = registers_[15];
        }
        registers_[15] = static_cast<std::uint32_t>(static_cast<std::int32_t>(registers_[15] + 4U) +
                                                    displacement);
        return;
    }
    // MUL/MLA multiply two registers, optionally adding a third register to the product.
    if ((instruction & armLongMultiplyMask) == armLongMultiplyPattern)
    {
        const auto left = registers_[instruction & 15U];
        const auto right = registers_[(instruction >> 8U) & 15U];
        const bool signedMultiply = (instruction & (1U << 22U)) != 0U;
        const bool accumulate = (instruction & (1U << 21U)) != 0U;
        const auto lowRegister = (instruction >> 12U) & 15U;
        const auto highRegister = (instruction >> 16U) & 15U;
        pendingCycles_ += MultiplyCycles(right, signedMultiply) + (accumulate ? 2U : 1U);
        std::uint64_t result =
            signedMultiply ? static_cast<std::uint64_t>(
                                 static_cast<std::int64_t>(static_cast<std::int32_t>(left)) *
                                 static_cast<std::int32_t>(right))
                           : static_cast<std::uint64_t>(left) * right;
        if (accumulate)
        {
            result += (static_cast<std::uint64_t>(registers_[highRegister]) << 32U) |
                      registers_[lowRegister];
        }
        registers_[lowRegister] = static_cast<std::uint32_t>(result);
        registers_[highRegister] = static_cast<std::uint32_t>(result >> 32U);
        if ((instruction & (1U << 20U)) != 0U)
        {
            cpsr_ = (cpsr_ & ~(flagNegative | flagZero)) |
                    (registers_[highRegister] & flagNegative) | (result == 0U ? flagZero : 0U);
        }
        return;
    }
    if ((instruction & armMultiplyMask) == armMultiplyPattern)
    {
        const auto destination = (instruction >> 16U) & 15U;
        const auto accumulator = (instruction >> 12U) & 15U;
        const auto left = registers_[(instruction >> 8U) & 15U];
        const auto right = registers_[instruction & 15U];
        auto result = left * right;
        pendingCycles_ += MultiplyCycles(left, true);
        if ((instruction & (1U << 21U)) != 0U)
        {
            result += registers_[accumulator];
            pendingCycles_ += 1U;
        }
        registers_[destination] = result;
        if ((instruction & (1U << 20U)) != 0U)
        {
            cpsr_ = SetNzFlags(cpsr_, result);
        }
        return;
    }
    // Halfword transfers include unsigned halfword and signed byte/halfword loads.
    if ((instruction & armHalfwordMask) == armHalfwordPattern)
    {
        const auto baseRegister = (instruction >> 16U) & 15U;
        const auto destination = (instruction >> 12U) & 15U;
        const auto type = (instruction >> 5U) & 3U;
        const bool load = (instruction & (1U << 20U)) != 0U;
        const bool immediateOffset = (instruction & (1U << 22U)) != 0U;
        const auto offset = immediateOffset ? (((instruction >> 4U) & 0xF0U) | (instruction & 15U))
                                            : registers_[instruction & 15U];
        const auto base = registers_[baseRegister] + (baseRegister == 15U ? 4U : 0U);
        const auto adjusted = (instruction & (1U << 23U)) != 0U ? base + offset : base - offset;
        const auto transferAddress = (instruction & (1U << 24U)) != 0U ? adjusted : base;
        AddDataCycles(transferAddress, type == 2U ? 8U : 16U);
        if (load)
        {
            pendingCycles_ += 1U;
            if (type == 1U)
            {
                registers_[destination] = ReadCpuHalfword(transferAddress);
            }
            else if (type == 2U)
            {
                registers_[destination] = static_cast<std::uint32_t>(
                    static_cast<std::int32_t>(static_cast<std::int8_t>(Read8(transferAddress))));
            }
            else if (type == 3U)
            {
                registers_[destination] =
                    static_cast<std::uint32_t>(ReadCpuSignedHalfword(transferAddress));
            }
        }
        else if (type == 1U)
        {
            Write16(transferAddress, static_cast<std::uint16_t>(registers_[destination]));
        }
        // As with LDR, a loaded value wins over write-back to the same register.
        if (((instruction & (1U << 21U)) != 0U || (instruction & (1U << 24U)) == 0U) &&
            !(load && baseRegister == destination))
        {
            registers_[baseRegister] = adjusted;
        }
        return;
    }
    // Single transfers move a byte or word through a base register with an optional offset.
    if ((instruction & armSingleTransferMask) == armSingleTransferPattern)
    {
        const auto rn = (instruction >> 16U) & 15U;
        const auto rd = (instruction >> 12U) & 15U;
        const bool registerOffset = (instruction & (1U << 25U)) != 0U;
        auto offset = instruction & 0xFFFU;
        if (registerOffset)
        {
            const auto sourceRegister = instruction & 15U;
            const auto sourceValue = registers_[sourceRegister] + (sourceRegister == 15U ? 4U : 0U);
            offset = ShiftOperand(sourceValue, (instruction >> 5U) & 3U, (instruction >> 7U) & 31U,
                                  false, (cpsr_ & flagCarry) != 0U)
                         .value;
        }
        const auto base = registers_[rn] + (rn == 15U ? 4U : 0U);
        const bool up = (instruction & (1U << 23U)) != 0U;
        const auto adjusted = up ? base + offset : base - offset;
        const auto transferAddress = (instruction & (1U << 24U)) != 0U ? adjusted : base;
        const bool byte = (instruction & (1U << 22U)) != 0U;
        AddDataCycles(transferAddress, byte ? 8U : 32U);
        if ((instruction & (1U << 20U)) != 0U)
        {
            pendingCycles_ += 1U;
            registers_[rd] = byte ? Read8(transferAddress) : ReadCpuWord(transferAddress);
            if (rd == 15U)
            {
                registers_[15] &= ~3U;
            }
        }
        else if (byte)
        {
            const auto storedValue = registers_[rd] + (rd == 15U ? 8U : 0U);
            Write8(transferAddress, static_cast<std::uint8_t>(storedValue));
        }
        else
        {
            // ARM7 stores PC as instruction address + 12, one word ahead of its normal read value.
            Write32(transferAddress, registers_[rd] + (rd == 15U ? 8U : 0U));
        }
        // When a load's base register is also its destination, the loaded value wins over
        // the write-back.
        const bool load = (instruction & (1U << 20U)) != 0U;
        if (((instruction & (1U << 21U)) != 0U || (instruction & (1U << 24U)) == 0U) &&
            !(load && rn == rd))
        {
            registers_[rn] = adjusted;
        }
        return;
    }
    // Block transfers move a selected register list through consecutive memory addresses.
    if ((instruction & armBlockTransferMask) == armBlockTransferPattern)
    {
        const auto baseRegister = (instruction >> 16U) & 15U;
        // An empty register list transfers only R15 but moves the base by 0x40, as if all
        // sixteen registers were listed (ARMv4 behavior, GBATEK).
        const bool emptyList = (instruction & 0xFFFFU) == 0U;
        const auto registerList = emptyList ? (1U << 15U) : instruction & 0xFFFFU;
        const auto count =
            emptyList ? 16U : static_cast<std::uint32_t>(std::popcount(registerList));
        const bool preIndex = (instruction & (1U << 24U)) != 0U;
        const bool up = (instruction & (1U << 23U)) != 0U;
        const bool writeBack = (instruction & (1U << 21U)) != 0U;
        const bool load = (instruction & (1U << 20U)) != 0U;
        const bool statusTransfer = (instruction & (1U << 22U)) != 0U;
        const bool exceptionReturn = statusTransfer && load && (registerList & (1U << 15U)) != 0U;
        const bool userBankTransfer = statusTransfer && !exceptionReturn;
        const auto base = registers_[baseRegister];
        const auto start =
            up ? base + (preIndex ? 4U : 0U) : base - count * 4U + (preIndex ? 0U : 4U);
        auto transferAddress = start;
        std::uint32_t loadedProgramCounter = registers_[15];
        AddDataCycles(start, 32U, count);
        if (load)
        {
            pendingCycles_ += 1U;
        }
        for (std::uint32_t registerIndex = 0; registerIndex < 16U; ++registerIndex)
        {
            if ((registerList & (1U << registerIndex)) == 0U)
            {
                continue;
            }
            if (load)
            {
                const auto value = Read32(transferAddress);
                if (registerIndex == 15U)
                {
                    loadedProgramCounter = value;
                }
                // ^ without PC transfers the User-mode registers from a privileged mode.
                else if (userBankTransfer)
                {
                    SetUserRegister(registerIndex, value);
                }
                else
                {
                    registers_[registerIndex] = value;
                }
            }
            else
            {
                // With write-back, a base register that is not the lowest listed register is
                // stored after the base update has already happened (ARM7TDMI behavior).
                const bool storesUpdatedBase =
                    writeBack && registerIndex == baseRegister &&
                    static_cast<std::uint32_t>(std::countr_zero(registerList)) != baseRegister;
                const auto updatedBase = up ? base + count * 4U : base - count * 4U;
                const auto value = registerIndex == 15U ? registers_[15] + 8U
                                   : storesUpdatedBase  ? updatedBase
                                   : userBankTransfer   ? UserRegister(registerIndex)
                                                        : registers_[registerIndex];
                Write32(transferAddress, value);
            }
            transferAddress += 4U;
        }
        if (writeBack && !(load && (registerList & (1U << baseRegister)) != 0U))
        {
            registers_[baseRegister] = up ? base + count * 4U : base - count * 4U;
        }
        if (exceptionReturn && BankIndex(cpsr_) != 0U)
        {
            // LDM^ including PC restores the interrupted CPSR from the current mode's SPSR.
            SwitchProcessorMode(SavedStatus());
        }
        if (load && (registerList & (1U << 15U)) != 0U)
        {
            registers_[15] = loadedProgramCounter & (IsThumb(cpsr_) ? ~1U : ~3U);
        }
        return;
    }
    if ((instruction & 0x0C000000U) != 0U)
    {
        LogUnimplementedInstruction(address, instruction, false);
        return;
    }
    // Data processing covers arithmetic, bitwise operations, tests, and operand shifts.
    const auto opcode = (instruction >> 21U) & 15U;
    const auto rn = (instruction >> 16U) & 15U;
    const auto rd = (instruction >> 12U) & 15U;
    const bool oldCarry = (cpsr_ & flagCarry) != 0U;
    ShiftedOperand shiftedOperand{0U, oldCarry};
    // A register-specified shift takes an extra internal cycle, during which the pipeline
    // advances: PC then reads as the instruction address + 12 instead of + 8 (GBATEK).
    const bool shiftByRegister =
        (instruction & (1U << 25U)) == 0U && (instruction & (1U << 4U)) != 0U;
    const auto programCounterOffset = shiftByRegister ? 8U : 4U;
    if ((instruction & (1U << 25U)) != 0U)
    {
        const auto rotation = ((instruction >> 8U) & 15U) * 2U;
        shiftedOperand.value = std::rotr(instruction & 0xFFU, static_cast<int>(rotation));
        if (rotation != 0U)
        {
            shiftedOperand.carry = (shiftedOperand.value & 0x80000000U) != 0U;
        }
    }
    else
    {
        const auto rm = instruction & 15U;
        const auto registerValue = registers_[rm] + (rm == 15U ? programCounterOffset : 0U);
        const auto shiftAmount = shiftByRegister ? registers_[(instruction >> 8U) & 15U] & 0xFFU
                                                 : (instruction >> 7U) & 31U;
        if (shiftByRegister)
        {
            pendingCycles_ += 1U;
        }
        shiftedOperand = ShiftOperand(registerValue, (instruction >> 5U) & 3U, shiftAmount,
                                      shiftByRegister, oldCarry);
    }
    const auto operand = shiftedOperand.value;
    const auto left = registers_[rn] + (rn == 15U ? programCounterOffset : 0U);
    std::uint32_t result = 0;
    bool writeResult = true;
    bool setFlags = (instruction & (1U << 20U)) != 0U;
    switch (opcode)
    {
    case armAnd:
        result = left & operand;
        break;
    case armExclusiveOr:
        result = left ^ operand;
        break;
    case armSubtract:
        result = left - operand;
        break;
    case armReverseSubtract:
        result = operand - left;
        break;
    case armAdd:
        result = left + operand;
        break;
    case armAddCarry:
        result = left + operand + (oldCarry ? 1U : 0U);
        break;
    case armSubtractCarry:
        result = left - operand - (oldCarry ? 0U : 1U);
        break;
    case armReverseSubtractCarry:
        result = operand - left - (oldCarry ? 0U : 1U);
        break;
    case armTest:
        result = left & operand;
        writeResult = false;
        setFlags = true;
        break;
    case armTestExclusiveOr:
        result = left ^ operand;
        writeResult = false;
        setFlags = true;
        break;
    case armCompare:
        result = left - operand;
        writeResult = false;
        setFlags = true;
        break;
    case armCompareNegative:
        result = left + operand;
        writeResult = false;
        setFlags = true;
        break;
    case armOr:
        result = left | operand;
        break;
    case armMove:
        result = operand;
        break;
    case armBitClear:
        result = left & ~operand;
        break;
    case armMoveNot:
        result = ~operand;
        break;
    default:
        LogUnimplementedInstruction(address, instruction, false);
        return;
    }
    if (writeResult && rd == 15U && setFlags && BankIndex(cpsr_) != 0U)
    {
        // Exception returns such as SUBS PC, LR, #4 copy the mode's SPSR back to CPSR.
        SwitchProcessorMode(SavedStatus());
        registers_[15] = result & (IsThumb(cpsr_) ? ~1U : ~3U);
        return;
    }
    if (writeResult)
    {
        registers_[rd] = rd == 15U ? result & ~3U : result;
    }
    if (!writeResult && rd == 15U && BankIndex(cpsr_) != 0U)
    {
        // TST/TEQ/CMP/CMN with Rd = PC are the ARMv3 "P" forms: in a privileged mode they copy
        // SPSR to CPSR instead of setting flags from the result (GBATEK ARM opcodes).
        SwitchProcessorMode(SavedStatus());
        return;
    }
    if (setFlags)
    {
        if (opcode == armSubtract || opcode == armReverseSubtract || opcode == armCompare)
        {
            cpsr_ = opcode == armReverseSubtract ? SetSubFlags(cpsr_, operand, left, false, result)
                                                 : SetSubFlags(cpsr_, left, operand, false, result);
        }
        else if (opcode == armSubtractCarry || opcode == armReverseSubtractCarry)
        {
            const auto minuend = opcode == armReverseSubtractCarry ? operand : left;
            const auto subtrahend = opcode == armReverseSubtractCarry ? left : operand;
            cpsr_ = SetSubFlags(cpsr_, minuend, subtrahend, !oldCarry, result);
        }
        else if (opcode == armAdd || opcode == armAddCarry || opcode == armCompareNegative)
        {
            cpsr_ = SetAddFlags(cpsr_, left, operand, opcode == armAddCarry && oldCarry, result);
        }
        else
        {
            cpsr_ = SetNzFlags(cpsr_, result);
            cpsr_ = (cpsr_ & ~flagCarry) | (shiftedOperand.carry ? flagCarry : 0U);
        }
    }
}

void EmulatorCore::StepThumb()
{
    ++instructionsExecuted_;
    const auto instructionAddress = registers_[15];
    const auto instruction = Read16(instructionAddress);
    registers_[15] += 2U;
    // Thumb SWI uses the same BIOS service numbers as ARM SWI.
    if ((instruction & thumbSoftwareInterruptMask) == thumbSoftwareInterruptPattern)
    {
        HandleSoftwareInterrupt(instruction & 0xFFU);
        return;
    }
    // PC-relative LDR is commonly used to fetch constants from a nearby literal pool.
    if ((instruction & 0xF800U) == 0x4800U)
    {
        const auto destination = (instruction >> 8U) & 7U;
        const auto address =
            ((registers_[15] + 2U) & ~3U) + static_cast<std::uint32_t>(instruction & 0xFFU) * 4U;
        AddDataCycles(address, 32U);
        pendingCycles_ += 1U;
        registers_[destination] = Read32(address);
        return;
    }
    // High-register operations also provide BX for interworking between ARM and Thumb.
    if ((instruction & thumbHighRegisterMask) == thumbHighRegisterPattern)
    {
        const auto operation = (instruction >> 8U) & 3U;
        const auto destination = (instruction & 7U) | ((instruction >> 4U) & 8U);
        const auto source = (instruction >> 3U) & 15U;
        const auto sourceValue = source == 15U ? registers_[15] + 2U : registers_[source];
        const auto destinationValue =
            destination == 15U ? registers_[15] + 2U : registers_[destination];
        if (operation == 0U)
        {
            registers_[destination] = destinationValue + sourceValue;
        }
        else if (operation == 1U)
        {
            const auto result = destinationValue - sourceValue;
            cpsr_ = SetSubFlags(cpsr_, destinationValue, sourceValue, false, result);
        }
        else if (operation == 2U)
        {
            registers_[destination] = sourceValue;
        }
        else
        {
            const auto target = sourceValue;
            cpsr_ = (cpsr_ & ~(1U << 5U)) | ((target & 1U) << 5U);
            registers_[15] = target & (IsThumb(cpsr_) ? ~1U : ~3U);
        }
        // ADD/MOV into PC branch without leaving Thumb state.
        if (destination == 15U && operation != 1U && operation != 3U)
        {
            registers_[15] &= ~1U;
        }
        return;
    }
    // Register-offset transfers cover word, halfword, byte, and sign-extending loads.
    if ((instruction & thumbRegisterTransferMask) == thumbRegisterTransferPattern)
    {
        const auto operation = (instruction >> 9U) & 7U;
        const auto offset = registers_[(instruction >> 6U) & 7U];
        const auto base = registers_[(instruction >> 3U) & 7U];
        const auto destination = instruction & 7U;
        const auto address = base + offset;
        constexpr std::array<std::uint32_t, 8U> transferWidths{32U, 16U, 8U, 8U, 32U, 16U, 8U, 16U};
        AddDataCycles(address, transferWidths[operation]);
        if (operation >= 3U)
        {
            pendingCycles_ += 1U;
        }
        switch (operation)
        {
        case 0: // STR
            Write32(address, registers_[destination]);
            break;
        case 1: // STRH
            Write16(address, static_cast<std::uint16_t>(registers_[destination]));
            break;
        case 2: // STRB
            Write8(address, static_cast<std::uint8_t>(registers_[destination]));
            break;
        case 3: // LDSB
            registers_[destination] = static_cast<std::uint32_t>(
                static_cast<std::int32_t>(static_cast<std::int8_t>(Read8(address))));
            break;
        case 4: // LDR
            registers_[destination] = ReadCpuWord(address);
            break;
        case 5: // LDRH
            registers_[destination] = ReadCpuHalfword(address);
            break;
        case 6: // LDRB
            registers_[destination] = Read8(address);
            break;
        case 7: // LDSH
            registers_[destination] = static_cast<std::uint32_t>(ReadCpuSignedHalfword(address));
            break;
        default:
            break;
        }
        return;
    }
    // Unconditional branch uses a signed, halfword-scaled PC-relative offset.
    if ((instruction & 0xF800U) == 0xE000U)
    {
        const auto displacement = static_cast<std::int32_t>(instruction << 21U) >> 20U;
        registers_[15] = static_cast<std::uint32_t>(static_cast<std::int32_t>(registers_[15] + 2U) +
                                                    displacement);
        return;
    }
    // Conditional branch evaluates CPSR flags and skips the branch when its condition fails.
    if ((instruction & thumbConditionalBranchMask) == thumbConditionalBranchPattern &&
        (instruction & 0x0F00U) != 0x0F00U)
    {
        const auto condition = (instruction >> 8U) & 15U;
        const bool z = (cpsr_ & flagZero) != 0U;
        const bool c = (cpsr_ & flagCarry) != 0U;
        const bool n = (cpsr_ & flagNegative) != 0U;
        const bool v = (cpsr_ & flagOverflow) != 0U;
        // Thumb conditional branches use the same first fourteen ARM conditions.
        const std::array<bool, 14> conditions{
            z,  !z,      c,       !c,     n,      !n,           v,
            !v, c && !z, !c || z, n == v, n != v, !z && n == v, z || n != v};
        if (condition < conditions.size() && conditions[condition])
        {
            const auto displacement =
                static_cast<std::int32_t>(static_cast<std::int8_t>(instruction & 0xFFU)) * 2;
            registers_[15] = static_cast<std::uint32_t>(
                static_cast<std::int32_t>(registers_[15] + 2U) + displacement);
        }
        return;
    }
    // Add/subtract format supports register or small-immediate operands and updates N/Z.
    if ((instruction & 0xF800U) == 0x1800U)
    {
        const bool subtract = (instruction & (1U << 9U)) != 0U;
        const bool immediateOperand = (instruction & (1U << 10U)) != 0U;
        const auto destination = instruction & 7U;
        const auto leftRegister = (instruction >> 3U) & 7U;
        const auto rightOperand =
            immediateOperand ? (instruction >> 6U) & 7U : registers_[(instruction >> 6U) & 7U];
        const auto left = registers_[leftRegister];
        const auto result = subtract ? left - rightOperand : left + rightOperand;
        registers_[destination] = result;
        cpsr_ = subtract ? SetSubFlags(cpsr_, left, rightOperand, false, result)
                         : SetAddFlags(cpsr_, left, rightOperand, false, result);
        return;
    }
    // Immediate shifts: LSL, LSR, and ASR.
    if ((instruction & thumbImmediateMask) == 0x0000U)
    {
        const auto shiftType = (instruction >> 11U) & 3U;
        if (shiftType < 3U)
        {
            const auto amount = (instruction >> 6U) & 31U;
            const auto source = registers_[(instruction >> 3U) & 7U];
            const auto destination = instruction & 7U;
            const auto shifted =
                ShiftOperand(source, shiftType, amount, false, (cpsr_ & flagCarry) != 0U);
            registers_[destination] = shifted.value;
            cpsr_ = SetNzFlags(cpsr_, shifted.value);
            cpsr_ = (cpsr_ & ~flagCarry) | (shifted.carry ? flagCarry : 0U);
            return;
        }
    }
    // The ALU format implements Thumb's register-based arithmetic and bitwise operations.
    if ((instruction & thumbAluMask) == thumbAluPattern)
    {
        const auto operation = (instruction >> 6U) & 15U;
        const auto source = registers_[(instruction >> 3U) & 7U];
        const auto destinationIndex = instruction & 7U;
        const auto destination = registers_[destinationIndex];
        std::uint32_t result = destination;
        bool writeResult = true;
        switch (operation)
        {
        case thumbAnd:
            result = destination & source;
            break;
        case thumbExclusiveOr:
            result = destination ^ source;
            break;
        case thumbShiftLeft:
        {
            const auto amount = source & 0xFFU;
            result = amount == 0U ? destination : (amount < 32U ? destination << amount : 0U);
            break;
        }
        case thumbShiftRight:
        {
            const auto amount = source & 0xFFU;
            result = amount == 0U ? destination : (amount < 32U ? destination >> amount : 0U);
            break;
        }
        case thumbArithmeticShiftRight:
        {
            const auto amount = source & 0xFFU;
            const auto signedDestination = static_cast<std::int32_t>(destination);
            result = amount == 0U
                         ? destination
                         : (amount < 32U ? static_cast<std::uint32_t>(signedDestination >> amount)
                                         : (signedDestination < 0 ? 0xFFFFFFFFU : 0U));
            break;
        }
        case thumbAddCarry:
            result = destination + source + ((cpsr_ & flagCarry) != 0U ? 1U : 0U);
            break;
        case thumbSubtractCarry:
            result = destination - source - ((cpsr_ & flagCarry) == 0U ? 1U : 0U);
            break;
        case thumbRotateRight:
            result = std::rotr(destination, static_cast<int>(source & 31U));
            break;
        case thumbTest:
            result = destination & source;
            writeResult = false;
            break;
        case thumbNegate:
            result = 0U - source;
            break;
        case thumbCompare:
            result = destination - source;
            writeResult = false;
            break;
        case thumbAdd:
            result = destination + source;
            writeResult = false;
            break;
        case thumbOr:
            result = destination | source;
            break;
        case thumbMultiply:
            result = destination * source;
            pendingCycles_ += MultiplyCycles(destination, true);
            break;
        case thumbBitClear:
            result = destination & ~source;
            break;
        case thumbMoveNot:
            result = ~source;
            break;
        default:
            break;
        }
        if (writeResult)
        {
            registers_[destinationIndex] = result;
        }
        if (operation == thumbAddCarry || operation == thumbAdd)
        {
            cpsr_ = SetAddFlags(cpsr_, destination, source,
                                operation == thumbAddCarry && (cpsr_ & flagCarry) != 0U, result);
        }
        else if (operation == thumbSubtractCarry || operation == thumbNegate ||
                 operation == thumbCompare)
        {
            const auto left = operation == thumbNegate ? 0U : destination;
            const auto right = operation == thumbNegate ? source : source;
            const bool borrow = operation == thumbSubtractCarry && (cpsr_ & flagCarry) == 0U;
            cpsr_ = SetSubFlags(cpsr_, left, right, borrow, result);
        }
        else
        {
            cpsr_ = SetNzFlags(cpsr_, result);
            if (operation == thumbShiftLeft || operation == thumbShiftRight ||
                operation == thumbArithmeticShiftRight || operation == thumbRotateRight)
            {
                pendingCycles_ += 1U;
                // Register shifts use the source value's low byte as the shift amount.
                const auto amount = source & 0xFFU;
                bool carry = (cpsr_ & flagCarry) != 0U;
                if (amount != 0U)
                {
                    if (operation == thumbShiftLeft && amount <= 32U)
                    {
                        carry = ((destination >> (32U - amount)) & 1U) != 0U;
                    }
                    else if (operation == thumbShiftRight && amount <= 32U)
                    {
                        carry = ((destination >> (amount - 1U)) & 1U) != 0U;
                    }
                    else if (operation == thumbArithmeticShiftRight)
                    {
                        carry = amount < 32U ? ((destination >> (amount - 1U)) & 1U) != 0U
                                             : (destination & 0x80000000U) != 0U;
                    }
                    else if (operation == thumbRotateRight)
                    {
                        // ROR's carry is the last bit rotated out, now bit 31 of the result.
                        carry = (result & 0x80000000U) != 0U;
                    }
                    else
                    {
                        carry = false;
                    }
                }
                cpsr_ = (cpsr_ & ~flagCarry) | (carry ? flagCarry : 0U);
            }
        }
        return;
    }
    // Immediate MOV/CMP/ADD/SUB is a compact way to initialize and test low registers.
    if ((instruction & thumbImmediateMask) == thumbImmediatePattern)
    {
        const auto operation = (instruction >> 11U) & 3U;
        const auto rd = (instruction >> 8U) & 7U;
        const auto immediate = static_cast<std::uint32_t>(instruction & 0xFFU);
        const auto old = registers_[rd];
        std::uint32_t result = immediate;
        if (operation == 1U || operation == 3U)
        {
            result = old - immediate;
        }
        else if (operation == 2U)
        {
            result = old + immediate;
        }
        if (operation != 1U)
        {
            registers_[rd] = result;
        }
        if (operation == 1U || operation == 3U)
        {
            cpsr_ = SetSubFlags(cpsr_, old, immediate, false, result);
        }
        else if (operation == 2U)
        {
            cpsr_ = SetAddFlags(cpsr_, old, immediate, false, result);
        }
        else
        {
            cpsr_ = SetNzFlags(cpsr_, result);
        }
        return;
    }
    // Immediate halfword transfer scales its five-bit offset by two bytes.
    if ((instruction & thumbRegisterTransferMask) == 0x8000U)
    {
        const bool load = (instruction & 0x0800U) != 0U;
        const auto offset = static_cast<std::uint32_t>((instruction >> 6U) & 31U) * 2U;
        const auto base = registers_[(instruction >> 3U) & 7U];
        const auto destination = instruction & 7U;
        AddDataCycles(base + offset, 16U);
        if (load)
        {
            pendingCycles_ += 1U;
            registers_[destination] = ReadCpuHalfword(base + offset);
        }
        else
        {
            Write16(base + offset, static_cast<std::uint16_t>(registers_[destination]));
        }
        return;
    }
    // SP-relative transfers address stack locals with word-scaled offsets.
    if ((instruction & thumbRegisterTransferMask) == 0x9000U)
    {
        const bool load = (instruction & 0x0800U) != 0U;
        const auto address = registers_[13] + static_cast<std::uint32_t>(instruction & 0xFFU) * 4U;
        const auto destination = (instruction >> 8U) & 7U;
        AddDataCycles(address, 32U);
        if (load)
        {
            pendingCycles_ += 1U;
            registers_[destination] = ReadCpuWord(address);
        }
        else
        {
            Write32(address, registers_[destination]);
        }
        return;
    }
    // Address generation adds an aligned PC or SP base to a word-scaled offset.
    if ((instruction & thumbRegisterTransferMask) == 0xA000U)
    {
        const auto destination = (instruction >> 8U) & 7U;
        const auto base =
            (instruction & (1U << 11U)) != 0U ? registers_[13] : ((registers_[15] + 2U) & ~3U);
        registers_[destination] = base + static_cast<std::uint32_t>(instruction & 0xFFU) * 4U;
        return;
    }
    // Stack adjustment reserves or releases a small number of local-variable bytes.
    if ((instruction & 0xFF00U) == 0xB000U)
    {
        const auto adjustment = static_cast<std::uint32_t>(instruction & 0x7FU) * 4U;
        registers_[13] = (instruction & (1U << 7U)) != 0U ? registers_[13] - adjustment
                                                          : registers_[13] + adjustment;
        return;
    }
    // PUSH/POP save and restore selected low registers, optionally including LR or PC.
    if ((instruction & 0xF600U) == 0xB400U)
    {
        const bool pop = (instruction & (1U << 11U)) != 0U;
        const bool extraRegister = (instruction & (1U << 8U)) != 0U;
        auto stack = registers_[13];
        const auto transferCount = static_cast<std::uint32_t>(std::popcount(instruction & 0xFFU)) +
                                   (extraRegister ? 1U : 0U);
        AddDataCycles(pop ? stack : stack - transferCount * 4U, 32U, transferCount);
        pendingCycles_ += pop ? 1U : 0U;
        if (!pop)
        {
            const auto start =
                stack - (static_cast<std::uint32_t>(std::popcount(instruction & 0xFFU)) +
                         (extraRegister ? 1U : 0U)) *
                            4U;
            auto address = start;
            for (std::uint32_t index = 0; index < 8U; ++index)
            {
                if ((instruction & (1U << index)) != 0U)
                {
                    Write32(address, registers_[index]);
                    address += 4U;
                }
            }
            if (extraRegister)
            {
                Write32(address, registers_[14]);
            }
            registers_[13] = start;
        }
        else
        {
            for (std::uint32_t index = 0; index < 8U; ++index)
            {
                if ((instruction & (1U << index)) != 0U)
                {
                    registers_[index] = Read32(stack);
                    stack += 4U;
                }
            }
            if (extraRegister)
            {
                registers_[15] = Read32(stack) & ~1U;
                stack += 4U;
            }
            registers_[13] = stack;
        }
        return;
    }
    // The two-instruction Thumb BL sequence forms a signed long-range subroutine call.
    if ((instruction & 0xF800U) == 0xF000U)
    {
        auto highOffset = static_cast<std::int32_t>(instruction & 0x7FFU) * 4096;
        if ((instruction & 0x0400U) != 0U)
        {
            highOffset -= 0x00800000;
        }
        registers_[14] =
            static_cast<std::uint32_t>(static_cast<std::int32_t>(registers_[15] + 2U) + highOffset);
        return;
    }
    if ((instruction & 0xF800U) == 0xF800U)
    {
        const auto lowOffset = static_cast<std::uint32_t>(instruction & 0x7FFU) * 2U;
        const auto returnAddress = registers_[15];
        registers_[15] = registers_[14] + lowOffset;
        registers_[14] = returnAddress | 1U;
        return;
    }
    // Immediate word/byte transfers use scaled offsets; bytes are not word-scaled.
    if ((instruction & thumbLoadStoreMask) == thumbLoadStorePattern)
    {
        const bool byte = (instruction & 0x1000U) != 0U;
        const bool load = (instruction & 0x0800U) != 0U;
        const auto offset =
            static_cast<std::uint32_t>((instruction >> 6U) & 31U) * (byte ? 1U : 4U);
        const auto rb = (instruction >> 3U) & 7U;
        const auto rd = instruction & 7U;
        const auto address = registers_[rb] + offset;
        AddDataCycles(address, byte ? 8U : 32U);
        if (load)
        {
            pendingCycles_ += 1U;
            registers_[rd] = byte ? Read8(address) : ReadCpuWord(address);
        }
        else if (byte)
        {
            Write8(address, static_cast<std::uint8_t>(registers_[rd]));
        }
        else
        {
            Write32(address, registers_[rd]);
        }
        return;
    }
    // Multiple transfers load/store a low-register list and write back the updated base.
    if ((instruction & thumbMultipleTransferMask) == thumbMultipleTransferPattern)
    {
        const auto baseRegister = (instruction >> 8U) & 7U;
        const auto registerList = instruction & 0xFFU;
        auto address = registers_[baseRegister];
        const bool load = (instruction & (1U << 11U)) != 0U;
        AddDataCycles(address, 32U, static_cast<std::uint32_t>(std::popcount(registerList)));
        pendingCycles_ += load ? 1U : 0U;
        for (std::uint32_t index = 0; index < 8U; ++index)
        {
            if ((registerList & (1U << index)) != 0U)
            {
                if (load)
                {
                    registers_[index] = Read32(address);
                }
                else
                {
                    Write32(address, registers_[index]);
                }
                address += 4U;
            }
        }
        registers_[baseRegister] = address;
        return;
    }
    LogUnimplementedInstruction(instructionAddress, instruction, true);
}

void EmulatorCore::LogUnimplementedInstruction(std::uint32_t address, std::uint32_t instruction,
                                               bool thumb)
{
    if (loggedUnimplementedInstruction_)
    {
        return;
    }
    loggedUnimplementedInstruction_ = true;
    unimplementedInstructionAddress_ = address;
    unimplementedInstruction_ = instruction;
    GBA_LOG_WARNING("Unimplemented %s instruction 0x%08X at 0x%08X", thumb ? "Thumb" : "ARM",
                    static_cast<unsigned int>(instruction), static_cast<unsigned int>(address));
}

void EmulatorCore::DecompressHuffman(std::uint32_t source, std::uint32_t destination)
{
    // HuffUnComp, as described in GBATEK. The header holds the data unit width (bits 0-3, 4 or
    // 8), the compression type (bits 4-7, 2 for Huffman), and the output size (bits 8-31).
    // The tree table follows: its first byte is (table size / 2) - 1 and the root node comes
    // next. Each node's bits 0-5 give the offset to its pair of children at
    // (node address & ~1) + offset * 2 + 2 (child 0) and the byte after it (child 1); bit 7
    // marks child 0 as a data byte and bit 6 marks child 1. The bitstream starts after the
    // table and is read in 32-bit units, most significant bit first. Output is assembled from
    // the lowest bits up and written as 32-bit words, which keeps VRAM destinations intact.
    const auto header = Read32(source);
    const auto dataBits = header & 15U;
    const auto outputSize = (header >> 8U) & 0x00FFFFFFU;
    constexpr std::uint32_t huffmanType = 2U;
    constexpr std::uint32_t maximumDecompressedSize = 16U * 1024U * 1024U;
    if ((dataBits != 4U && dataBits != 8U) || ((header >> 4U) & 15U) != huffmanType ||
        outputSize > maximumDecompressedSize)
    {
        return;
    }

    const auto treeAddress = source + 4U;
    const auto rootAddress = treeAddress + 1U;
    auto streamAddress = treeAddress + (static_cast<std::uint32_t>(Read8(treeAddress)) + 1U) * 2U;
    const auto dataMask = (1U << dataBits) - 1U;
    // A malformed tree may never reach a data node; stop once no valid tree could need more
    // input (each data unit takes at most one bit per tree level, and the table has at most
    // 512 bytes, so a path is under 256 nodes deep).
    const auto maximumStreamWords =
        static_cast<std::uint64_t>(outputSize) * 8U / dataBits * 256U / 32U + 1U;
    // The BIOS walks the tree one bit at a time: roughly 24 cycles per output byte.
    pendingCycles_ += outputSize * 24U;

    auto nodeAddress = rootAddress;
    auto node = Read8(rootAddress);
    std::uint32_t outputWord = 0U;
    std::uint32_t outputShift = 0U;
    std::uint32_t written = 0U;
    for (std::uint64_t streamWord = 0U; written < outputSize && streamWord < maximumStreamWords;
         ++streamWord)
    {
        const auto bits = Read32(streamAddress);
        streamAddress += 4U;
        for (std::uint32_t bit = 0U; bit < 32U && written < outputSize; ++bit)
        {
            const bool takeChildOne = (bits & (0x80000000U >> bit)) != 0U;
            const auto childPair = (nodeAddress & ~1U) + (node & 0x3FU) * 2U + 2U;
            const auto childAddress = takeChildOne ? childPair + 1U : childPair;
            const bool childIsData = (node & (takeChildOne ? 0x40U : 0x80U)) != 0U;
            if (!childIsData)
            {
                nodeAddress = childAddress;
                node = Read8(childAddress);
                continue;
            }
            outputWord |= (Read8(childAddress) & dataMask) << outputShift;
            outputShift += dataBits;
            if (outputShift == 32U)
            {
                Write32(destination + written, outputWord);
                written += 4U;
                outputWord = 0U;
                outputShift = 0U;
            }
            nodeAddress = rootAddress;
            node = Read8(rootAddress);
        }
    }
}

void EmulatorCore::HandleSoftwareInterrupt(std::uint32_t number)
{
    const auto cyclesBefore = pendingCycles_;
    RunSoftwareInterrupt(number);
    // The BIOS runs its functions with the caller's IRQ-disable bit, so on hardware a game's
    // VBlank, timer, and sound interrupts still fire during a long copy or decompression. The work
    // here is done at once, but its time passes afterwards in small steps, with the CPU waiting at
    // the return address, so interrupts, timers, sound, and video keep running. Charging it as one
    // step held interrupts back for up to a frame, which made games' sound drivers stutter.
    constexpr std::uint32_t biosBusyThreshold = 512U;
    const auto cost = pendingCycles_ - cyclesBefore;
    if (cost > biosBusyThreshold && biosBusyCycles_ == 0U && !halted_ && !intrWaitActive_)
    {
        pendingCycles_ = cyclesBefore;
        biosBusyCycles_ = cost;
        biosBusyReturnAddress_ = registers_[15];
        biosBusyMode_ = cpsr_ & processorModeMask;
    }
}

void EmulatorCore::RunSoftwareInterrupt(std::uint32_t number)
{
    // BIOS calls are serviced in C++, so charge estimates of the real BIOS's entry, dispatch, and
    // return cost plus the per-unit work below. The costs are approximate, not cycle-exact.
    constexpr std::uint32_t softwareInterruptOverheadCycles = 40U;
    pendingCycles_ += softwareInterruptOverheadCycles;
    if (number == softwareInterruptBitUnpack)
    {
        // BitUnPack reads low-bit-first source units and writes packed 32-bit words.
        const auto source = registers_[0];
        auto destination = registers_[1];
        const auto info = registers_[2];
        const auto sourceLength = Read16(info);
        const auto sourceWidth = Read8(info + 2U);
        const auto destinationWidth = Read8(info + 3U);
        const auto offsetInfo = Read32(info + 4U);
        const bool offsetZero = (offsetInfo & 0x80000000U) != 0U;
        const auto dataOffset = offsetInfo & 0x7FFFFFFFU;
        const bool validSourceWidth =
            sourceWidth == 1U || sourceWidth == 2U || sourceWidth == 4U || sourceWidth == 8U;
        const bool validDestinationWidth = destinationWidth == 1U || destinationWidth == 2U ||
                                           destinationWidth == 4U || destinationWidth == 8U ||
                                           destinationWidth == 16U || destinationWidth == 32U;
        if (!validSourceWidth || !validDestinationWidth || sourceWidth > destinationWidth ||
            (destination & 3U) != 0U)
        {
            return;
        }

        const auto sourceMask = (1U << sourceWidth) - 1U;
        const auto destinationMask =
            destinationWidth == 32U ? 0xFFFFFFFFU : (1U << destinationWidth) - 1U;
        const auto unitCount = static_cast<std::uint32_t>(sourceLength) * 8U / sourceWidth;
        const auto unitsPerWord = 32U / destinationWidth;
        pendingCycles_ += unitCount * 10U;
        std::uint32_t packedWord = 0U;
        for (std::uint32_t unit = 0U; unit < unitCount; ++unit)
        {
            const auto sourceBit = unit * sourceWidth;
            const auto sourceByte = Read8(source + sourceBit / 8U);
            auto value = (sourceByte >> (sourceBit & 7U)) & sourceMask;
            if (value != 0U || offsetZero)
            {
                value = (value + dataOffset) & destinationMask;
            }
            const auto destinationShift = (unit % unitsPerWord) * destinationWidth;
            packedWord |= value << destinationShift;
            if (unit % unitsPerWord == unitsPerWord - 1U)
            {
                Write32(destination, packedWord);
                destination += 4U;
                packedWord = 0U;
            }
        }
        return;
    }
    if (number == softwareInterruptHuffman)
    {
        DecompressHuffman(registers_[0], registers_[1]);
        return;
    }
    if (number == softwareInterruptLz77Wram || number == softwareInterruptLz77Vram ||
        number == softwareInterruptRunLengthWram || number == softwareInterruptRunLengthVram)
    {
        const auto source = registers_[0];
        const auto destination = registers_[1];
        const auto header = Read32(source);
        const bool lz77 =
            number == softwareInterruptLz77Wram || number == softwareInterruptLz77Vram;
        const bool vramDestination =
            number == softwareInterruptLz77Vram || number == softwareInterruptRunLengthVram;
        const auto expectedType = lz77 ? 0x10U : 0x30U;
        const auto outputSize = (header >> 8U) & 0x00FFFFFFU;
        constexpr std::uint32_t maximumDecompressedSize = 16U * 1024U * 1024U;
        if ((header & 0xFFU) != expectedType || outputSize > maximumDecompressedSize)
        {
            return;
        }

        memory::Vector<std::uint8_t> output;
        output.resize(outputSize);
        pendingCycles_ += outputSize * 8U;
        auto input = source + 4U;
        std::size_t outputOffset = 0U;
        if (lz77)
        {
            while (outputOffset < output.size())
            {
                const auto flags = Read8(input++);
                for (unsigned bit = 0U; bit < 8U && outputOffset < output.size(); ++bit)
                {
                    if ((flags & (0x80U >> bit)) == 0U)
                    {
                        output[outputOffset++] = Read8(input++);
                        continue;
                    }

                    const auto first = Read8(input++);
                    const auto second = Read8(input++);
                    const auto copyLength = static_cast<std::size_t>((first >> 4U) + 3U);
                    const auto displacement =
                        static_cast<std::size_t>(((first & 15U) << 8U) | second) + 1U;
                    for (std::size_t copied = 0U;
                         copied < copyLength && outputOffset < output.size(); ++copied)
                    {
                        output[outputOffset] =
                            displacement <= outputOffset ? output[outputOffset - displacement] : 0U;
                        ++outputOffset;
                    }
                }
            }
        }
        else
        {
            while (outputOffset < output.size())
            {
                const auto control = Read8(input++);
                if ((control & 0x80U) != 0U)
                {
                    const auto repeatCount = static_cast<std::size_t>((control & 0x7FU) + 3U);
                    const auto value = Read8(input++);
                    for (std::size_t repeated = 0U;
                         repeated < repeatCount && outputOffset < output.size(); ++repeated)
                    {
                        output[outputOffset++] = value;
                    }
                }
                else
                {
                    const auto literalCount = static_cast<std::size_t>((control & 0x7FU) + 1U);
                    for (std::size_t literal = 0U;
                         literal < literalCount && outputOffset < output.size(); ++literal)
                    {
                        output[outputOffset++] = Read8(input++);
                    }
                }
            }
        }

        if (vramDestination)
        {
            for (std::size_t offset = 0U; offset < output.size(); offset += 2U)
            {
                const auto low = output[offset];
                const auto high = offset + 1U < output.size() ? output[offset + 1U] : 0U;
                Write16(destination + static_cast<std::uint32_t>(offset),
                        static_cast<std::uint16_t>(low | (static_cast<std::uint16_t>(high) << 8U)));
            }
        }
        else
        {
            for (std::size_t offset = 0U; offset < output.size(); ++offset)
            {
                Write8(destination + static_cast<std::uint32_t>(offset), output[offset]);
            }
        }
    }
    else if (number == softwareInterruptDiv || number == softwareInterruptDivArm)
    {
        // Div returns the signed quotient/remainder in r0/r1 and the absolute quotient in r3.
        if (number == softwareInterruptDivArm)
        {
            std::swap(registers_[0], registers_[1]);
        }
        const auto numerator = static_cast<std::int32_t>(registers_[0]);
        const auto denominator = static_cast<std::int32_t>(registers_[1]);
        pendingCycles_ += 60U;
        if (denominator == 0)
        {
            registers_[0] = numerator < 0 ? 1U : 0xFFFFFFFFU;
            registers_[1] = registers_[0];
            registers_[3] = numerator < 0 ? 1U : 0xFFFFFFFFU;
        }
        else
        {
            const auto quotient = static_cast<std::int64_t>(numerator) / denominator;
            const auto remainder = static_cast<std::int64_t>(numerator) % denominator;
            registers_[0] = static_cast<std::uint32_t>(quotient);
            registers_[1] = static_cast<std::uint32_t>(remainder);
            registers_[3] = static_cast<std::uint32_t>(quotient < 0 ? -quotient : quotient);
        }
    }
    else if (number == softwareInterruptSqrt)
    {
        registers_[0] = static_cast<std::uint32_t>(std::sqrt(static_cast<double>(registers_[0])));
        pendingCycles_ += 150U;
    }
    else if (number == softwareInterruptHalt)
    {
        // Halt stops the CPU until IE & IF is nonzero, whether or not IME allows the IRQ.
        halted_ = true;
    }
    else if (number == softwareInterruptIntrWait || number == softwareInterruptVBlankIntrWait)
    {
        // IntrWait enables IME, then repeatedly halts until an IRQ handler has set one of the
        // requested bits in the BIOS check flags at 0x03007FF8. StepCpu() performs that loop
        // whenever execution is back at the instruction after this SWI.
        const auto interruptMask = static_cast<std::uint16_t>(
            number == softwareInterruptVBlankIntrWait ? vblankInterruptBit : registers_[1]);
        io_[interruptMasterEnableAddress - ioBase] = 1U;
        io_[interruptMasterEnableAddress + 1U - ioBase] = 0U;
        if (number == softwareInterruptVBlankIntrWait || registers_[0] != 0U)
        {
            Write16(
                biosInterruptCheckFlagAddress,
                static_cast<std::uint16_t>(Read16(biosInterruptCheckFlagAddress) & ~interruptMask));
        }
        intrWaitMask_ = interruptMask;
        intrWaitReturnAddress_ = registers_[15];
        intrWaitMode_ = cpsr_ & processorModeMask;
        intrWaitActive_ = true;
    }
    else if (number == softwareInterruptCpuSet || number == softwareInterruptCpuFastSet)
    {
        // CpuSet copies halfwords or words; CpuFastSet copies aligned groups of eight words.
        const bool fastCopy = number == softwareInterruptCpuFastSet;
        const bool wordTransfer = fastCopy || (registers_[2] & (1U << 26U)) != 0U;
        const bool fixedSource = (registers_[2] & (1U << 24U)) != 0U;
        auto source = registers_[0];
        auto destination = registers_[1];
        auto count = registers_[2] & 0x001FFFFFU;
        if (fastCopy)
        {
            count = (count + 7U) & ~7U;
        }
        count = std::min(count, 0x00100000U);
        const auto unitWidth = wordTransfer ? 32U : 16U;
        pendingCycles_ += count * (AccessCycles(source, unitWidth, true) +
                                   AccessCycles(destination, unitWidth, true) + 1U);
        std::uint32_t fillValue = 0;
        if (fixedSource && count != 0U)
        {
            fillValue = wordTransfer ? Read32(source) : Read16(source);
        }
        for (std::uint32_t index = 0; index < count; ++index)
        {
            if (wordTransfer)
            {
                Write32(destination, fixedSource ? fillValue : Read32(source));
                destination += 4U;
                if (!fixedSource)
                {
                    source += 4U;
                }
            }
            else
            {
                Write16(destination,
                        static_cast<std::uint16_t>(fixedSource ? fillValue : Read16(source)));
                destination += 2U;
                if (!fixedSource)
                {
                    source += 2U;
                }
            }
        }
    }
    else if (number == softwareInterruptBgAffineSet)
    {
        // BgAffineSet reads 20-byte entries: 19.8 texture center X/Y (s32), screen center X/Y
        // (s16), 8.8 scale X/Y (s16), angle (u16), and padding. It writes 16-byte BG2/BG3
        // parameter blocks: PA, PB, PC, PD (s16) and the 19.8 reference point X/Y (s32).
        auto source = registers_[0];
        auto destination = registers_[1];
        const auto count = std::min(registers_[2], maximumAffineSetEntries);
        pendingCycles_ += count * 80U;
        for (std::uint32_t entry = 0U; entry < count; ++entry)
        {
            const auto textureX = static_cast<std::int32_t>(Read32(source));
            const auto textureY = static_cast<std::int32_t>(Read32(source + 4U));
            const auto screenX =
                static_cast<std::int32_t>(static_cast<std::int16_t>(Read16(source + 8U)));
            const auto screenY =
                static_cast<std::int32_t>(static_cast<std::int16_t>(Read16(source + 10U)));
            const auto scaleX =
                static_cast<std::int32_t>(static_cast<std::int16_t>(Read16(source + 12U)));
            const auto scaleY =
                static_cast<std::int32_t>(static_cast<std::int16_t>(Read16(source + 14U)));
            const auto matrix = BiosAffineMatrix(scaleX, scaleY, Read16(source + 16U));
            const auto referenceX = textureX - (matrix.pa * screenX + matrix.pb * screenY);
            const auto referenceY = textureY - (matrix.pc * screenX + matrix.pd * screenY);
            Write16(destination, static_cast<std::uint16_t>(matrix.pa));
            Write16(destination + 2U, static_cast<std::uint16_t>(matrix.pb));
            Write16(destination + 4U, static_cast<std::uint16_t>(matrix.pc));
            Write16(destination + 6U, static_cast<std::uint16_t>(matrix.pd));
            Write32(destination + 8U, static_cast<std::uint32_t>(referenceX));
            Write32(destination + 12U, static_cast<std::uint32_t>(referenceY));
            source += 20U;
            destination += 16U;
        }
    }
    else if (number == softwareInterruptObjAffineSet)
    {
        // ObjAffineSet reads 8-byte entries: 8.8 scale X/Y (s16), angle (u16), and padding. It
        // writes PA, PB, PC, and PD r3 bytes apart: 2 for a packed table, 8 for OAM.
        auto source = registers_[0];
        auto destination = registers_[1];
        const auto count = std::min(registers_[2], maximumAffineSetEntries);
        const auto stride = registers_[3];
        pendingCycles_ += count * 60U;
        for (std::uint32_t entry = 0U; entry < count; ++entry)
        {
            const auto scaleX =
                static_cast<std::int32_t>(static_cast<std::int16_t>(Read16(source)));
            const auto scaleY =
                static_cast<std::int32_t>(static_cast<std::int16_t>(Read16(source + 2U)));
            const auto matrix = BiosAffineMatrix(scaleX, scaleY, Read16(source + 4U));
            Write16(destination, static_cast<std::uint16_t>(matrix.pa));
            Write16(destination + stride, static_cast<std::uint16_t>(matrix.pb));
            Write16(destination + stride * 2U, static_cast<std::uint16_t>(matrix.pc));
            Write16(destination + stride * 3U, static_cast<std::uint16_t>(matrix.pd));
            source += 8U;
            destination += stride * 4U;
        }
    }
    else if (number == softwareInterruptRegisterRamReset)
    {
        const auto flags = registers_[0];
        // Clearing proceeds a word at a time; this charges roughly two cycles per word.
        pendingCycles_ += ((flags & 1U) != 0U ? externalWorkRamSize / 2U : 0U) +
                          ((flags & 2U) != 0U ? internalWorkRamSize / 2U : 0U) +
                          ((flags & 8U) != 0U ? videoRamSize / 2U : 0U);
        if ((flags & 1U) != 0U)
        {
            std::fill(ewram_.begin(), ewram_.end(), 0);
        }
        if ((flags & 2U) != 0U)
        {
            std::fill(iwram_.begin(), iwram_.begin() + 0x7E00, 0);
        }
        if ((flags & 4U) != 0U)
        {
            std::fill(palette_.begin(), palette_.end(), 0);
        }
        if ((flags & 8U) != 0U)
        {
            std::fill(vram_.begin(), vram_.end(), 0);
        }
        if ((flags & 16U) != 0U)
        {
            std::fill(oam_.begin(), oam_.end(), 0);
        }
        displayControl_ = 0x0080U;
        io_[0] = 0x80U;
        io_[1] = 0;
    }
    else if (!loggedUnsupportedSoftwareInterrupt_)
    {
        loggedUnsupportedSoftwareInterrupt_ = true;
        unsupportedSoftwareInterruptAddress_ = registers_[15] - (IsThumb(cpsr_) ? 2U : 4U);
        unsupportedSoftwareInterruptNumber_ = number;
        GBA_LOG_WARNING("Unimplemented BIOS SWI 0x%02X at 0x%08X",
                        static_cast<unsigned int>(number),
                        static_cast<unsigned int>(unsupportedSoftwareInterruptAddress_));
    }
}

void EmulatorCore::TriggerDma(std::uint32_t channel, DmaEvent event)
{
    // DMA registers are write-only, so work from the raw register bytes and the source and
    // destination counters latched when the channel was enabled.
    const auto registerOffset = dmaRegisterBase - ioBase + channel * dmaChannelStride;
    const auto control = RawIo16(registerOffset + dmaControlOffset);
    constexpr std::uint16_t enableBit = 1U << 15U;
    constexpr std::uint16_t transfer32Bit = 1U << 10U;
    constexpr std::uint16_t destinationControlMask = 3U << 5U;
    constexpr std::uint16_t sourceControlMask = 3U << 7U;
    constexpr std::uint16_t startTimingMask = 3U << 12U;
    constexpr std::uint16_t repeatBit = 1U << 9U;
    const auto destination = dmaDestination_[channel];
    const bool directSoundDestination =
        destination == ioBase + soundFifoAOffset || destination == ioBase + soundFifoBOffset;
    const auto timing = (control & startTimingMask) >> 12U;
    const auto expectedTiming = static_cast<std::uint16_t>(event == DmaEvent::VBlank      ? 1U
                                                           : event == DmaEvent::HBlank    ? 2U
                                                           : event == DmaEvent::SoundFifo ? 3U
                                                                                          : 0U);
    if ((control & enableBit) == 0U || timing != expectedTiming ||
        (event == DmaEvent::SoundFifo &&
         (!directSoundDestination || channel == 0U || channel > 2U || (control & repeatBit) == 0U)))
    {
        return;
    }

    auto source = dmaSource_[channel];
    auto transferDestination = destination;
    const auto countMask = channel == 3U ? 0xFFFFU : 0x3FFFU;
    auto count = static_cast<std::uint32_t>(RawIo16(registerOffset + 8U)) & countMask;
    if (count == 0U)
    {
        count = channel == 3U ? 0x10000U : 0x4000U;
    }
    const bool eepromDestination = IsEepromAddress(destination);
    const bool eepromSource = IsEepromAddress(source);
    const bool eepromWriteTransfer =
        eepromDestination && (saveType_ == saveTypeEeprom || saveTypeInferred_);
    const bool eepromReadTransfer = eepromSource && saveTypeInferred_ &&
                                    (count == 9U || count == 17U || count == 68U || count == 73U ||
                                     count == 81U || count == 82U);
    if (saveTypeInferred_ && (eepromWriteTransfer || eepromReadTransfer))
    {
        saveType_ = saveTypeEeprom;
        saveTypeInferred_ = false;
    }
    if (saveType_ == saveTypeEeprom && eepromDestination)
    {
        // Request lengths give the chip's address width. Keep the current width for any other
        // length, so an unusual transfer cannot shrink an 8 KiB save to 512 bytes.
        if (count == 17U || count == 18U || count == 81U || count == 82U)
        {
            eepromAddressBits_ = 14U;
        }
        else if (count == 9U || count == 10U || count == 73U || count == 74U)
        {
            eepromAddressBits_ = 6U;
        }
        eepromCommand_.clear();
    }
    if (saveType_ == saveTypeEeprom && (eepromDestination || eepromSource))
    {
        const auto eepromSize = eepromAddressBits_ == 6U ? 512U : 8U * 1024U;
        if (saveData_.size() != eepromSize)
        {
            saveData_.resize(eepromSize, 0xFFU);
        }
    }
    if (saveType_ == saveTypeEeprom && eepromSource)
    {
        eepromReadPosition_ = 0U;
    }
    // Sound FIFO DMA always transfers four words to a fixed FIFO address.
    const bool soundTransfer = event == DmaEvent::SoundFifo;
    const bool transfer32 = soundTransfer || (control & transfer32Bit) != 0U;
    const auto sourceControl = (control & sourceControlMask) >> 7U;
    const auto destinationControl = (control & destinationControlMask) >> 5U;
    if (sourceControl == 3U)
    {
        return;
    }
    if (soundTransfer)
    {
        count = 4U;
    }
    const auto transferSize = transfer32 ? 4U : 2U;
    const auto sourceStep = sourceControl == 0U   ? static_cast<std::int32_t>(transferSize)
                            : sourceControl == 1U ? -static_cast<std::int32_t>(transferSize)
                                                  : 0;
    const auto destinationStep = soundTransfer ? 0
                                 : destinationControl == 0U || destinationControl == 3U
                                     ? static_cast<std::int32_t>(transferSize)
                                 : destinationControl == 1U
                                     ? -static_cast<std::int32_t>(transferSize)
                                     : 0;
    // DMA halts the CPU: two internal cycles, then a nonsequential and count-1 sequential
    // read/write pairs.
    const auto unitWidth = transferSize * 8U;
    dmaStallCycles_ += 2U + AccessCycles(source, unitWidth, false) +
                       AccessCycles(transferDestination, unitWidth, false) +
                       (count - 1U) * (AccessCycles(source, unitWidth, true) +
                                       AccessCycles(transferDestination, unitWidth, true));
    for (std::uint32_t transfer = 0; transfer < count; ++transfer)
    {
        if (transfer32)
        {
            Write32(transferDestination, Read32(source));
        }
        else
        {
            Write16(transferDestination, Read16(source));
        }
        source = static_cast<std::uint32_t>(static_cast<std::int32_t>(source) + sourceStep);
        transferDestination = static_cast<std::uint32_t>(
            static_cast<std::int32_t>(transferDestination) + destinationStep);
    }

    if ((control & (1U << 14U)) != 0U)
    {
        // DMA requests occupy IF bits 8-11, so channels 1-3 must update its high byte too.
        const auto interruptFlags =
            static_cast<std::uint16_t>(Read16(interruptFlagAddress) | (1U << (8U + channel)));
        io_[interruptFlagAddress - ioBase] = static_cast<std::uint8_t>(interruptFlags);
        io_[interruptFlagAddress + 1U - ioBase] = static_cast<std::uint8_t>(interruptFlags >> 8U);
    }

    // The internal counters keep their progress; repeat with destination control 3 reloads the
    // destination from DAD.
    if (destinationControl == 3U && !soundTransfer)
    {
        transferDestination =
            RawIo32(registerOffset + 4U) & (channel == 3U ? 0x0FFFFFFFU : 0x07FFFFFFU);
    }
    dmaSource_[channel] = source;
    dmaDestination_[channel] = transferDestination;
    const bool repeatingTimedDma = (control & repeatBit) != 0U && timing != 0U;
    if (!repeatingTimedDma)
    {
        io_[registerOffset + dmaControlOffset + 1U] =
            static_cast<std::uint8_t>(io_[registerOffset + dmaControlOffset + 1U] & 0x7FU);
    }
}

void EmulatorCore::RunFrame()
{
    if (!loaded_)
    {
        return;
    }
    // AudioSamples() holds the samples produced by the most recent frame.
    audioSamples_.clear();
    // A frame ends when the display enters VBlank, after all 160 visible lines have been drawn.
    frameComplete_ = false;
    while (!frameComplete_)
    {
        AdvanceVideoCycles(StepCpu());
    }
    // Games often update a save in several steps, so write it once the save has been idle for a
    // while, or after a bounded time when the game keeps changing it.
    if (saveDirty_)
    {
        ++saveIdleFrames_;
        ++saveDirtyFrames_;
        if (saveIdleFrames_ >= saveIdleFlushFrames || saveDirtyFrames_ >= saveMaximumDirtyFrames)
        {
            FlushSave();
        }
    }
}

std::uint8_t EmulatorCore::ReadSoundRegister(std::uint32_t offset) const
{
    if (offset >= waveRamOffset && offset < soundFifoAOffset)
    {
        // The CPU sees the wave RAM bank that is not selected for playback.
        const auto bank = static_cast<std::uint32_t>(((io_[0x070U] >> 6U) & 1U) ^ 1U);
        return waveRam_[bank * 16U + (offset - waveRamOffset)];
    }
    if (offset >= soundFifoAOffset)
    {
        return 0U;
    }
    if (offset == soundControlMasterOffset)
    {
        // SOUNDCNT_X bits 0-3 report which PSG channels are still playing.
        auto status = static_cast<std::uint8_t>(io_[offset] & 0x80U);
        for (std::size_t channel = 0U; channel < soundChannelEnabled_.size(); ++channel)
        {
            if (soundChannelEnabled_[channel])
            {
                status = static_cast<std::uint8_t>(status | (1U << channel));
            }
        }
        return status;
    }
    // Readable bits of each sound register halfword from 0x60 to 0x8E; lengths, frequencies,
    // and restart bits are write-only.
    constexpr std::array<std::uint16_t, 24U> readMasks{
        0x007FU, 0xFFC0U, 0x4000U, 0x0000U, 0xFFC0U, 0x0000U, 0x4000U, 0x0000U,
        0x00E0U, 0xE000U, 0x4000U, 0x0000U, 0xFF00U, 0x0000U, 0x40FFU, 0x0000U,
        0xFF77U, 0x770FU, 0x0080U, 0x0000U, 0xC3FEU, 0x0000U, 0x0000U, 0x0000U};
    const auto mask = static_cast<std::uint8_t>(readMasks[(offset - soundRegistersStart) / 2U] >>
                                                ((offset & 1U) * 8U));
    return static_cast<std::uint8_t>(io_[offset] & mask);
}

void EmulatorCore::WriteSoundRegister(std::uint32_t offset, std::uint8_t value)
{
    if (offset >= soundFifoAOffset)
    {
        if (offset < soundFifoAOffset + 8U)
        {
            const auto fifo = static_cast<std::size_t>((offset - soundFifoAOffset) / 4U);
            if (soundFifoCount_[fifo] < soundFifo_[fifo].size())
            {
                soundFifo_[fifo][soundFifoWrite_[fifo]] = static_cast<std::int8_t>(value);
                soundFifoWrite_[fifo] = (soundFifoWrite_[fifo] + 1U) % soundFifo_[fifo].size();
                ++soundFifoCount_[fifo];
            }
        }
        return;
    }
    if (offset >= waveRamOffset)
    {
        const auto bank = static_cast<std::uint32_t>(((io_[0x070U] >> 6U) & 1U) ^ 1U);
        waveRam_[bank * 16U + (offset - waveRamOffset)] = value;
        return;
    }

    const bool masterEnabled = (io_[soundControlMasterOffset] & 0x80U) != 0U;
    if (offset == soundControlMasterOffset)
    {
        const bool enable = (value & 0x80U) != 0U;
        if (masterEnabled && !enable)
        {
            // Turning the sound circuit off resets the PSG registers 0x60-0x81 and silences
            // every channel.
            std::fill(io_.begin() + soundRegistersStart, io_.begin() + soundControlHighOffset,
                      std::uint8_t{0U});
            soundChannelEnabled_.fill(false);
            soundLength_.fill(0U);
            soundFifoRead_.fill(0U);
            soundFifoWrite_.fill(0U);
            soundFifoCount_.fill(0U);
            directSoundSample_.fill(0);
        }
        if (!masterEnabled && enable)
        {
            frameSequencerCycles_ = 0U;
            frameSequencerStep_ = 0U;
        }
        io_[offset] = static_cast<std::uint8_t>(value & 0x80U);
        return;
    }
    if (offset == soundControlMasterOffset + 1U)
    {
        return;
    }
    if (offset < soundControlHighOffset && !masterEnabled)
    {
        // PSG registers are read-only while the sound circuit is off.
        return;
    }

    io_[offset] = value;
    switch (offset)
    {
    case 0x062U:
        soundLength_[0] = 64U - (value & 0x3FU);
        break;
    case 0x068U:
        soundLength_[1] = 64U - (value & 0x3FU);
        break;
    case 0x072U:
        soundLength_[2] = 256U - value;
        break;
    case 0x078U:
        soundLength_[3] = 64U - (value & 0x3FU);
        break;
    case 0x063U:
    case 0x069U:
    case 0x079U:
    {
        // An envelope with initial volume 0 and decreasing direction turns the channel's DAC
        // off, which stops the channel immediately.
        const auto channel = offset == 0x063U ? 0U : offset == 0x069U ? 1U : 3U;
        if (!SoundChannelDacEnabled(channel))
        {
            soundChannelEnabled_[channel] = false;
        }
        break;
    }
    case 0x070U:
        if ((value & 0x80U) == 0U)
        {
            soundChannelEnabled_[2] = false;
        }
        break;
    case 0x065U:
    case 0x06DU:
    case 0x075U:
    case 0x07DU:
        if ((value & 0x80U) != 0U)
        {
            io_[offset] = static_cast<std::uint8_t>(value & 0x7FU);
            const auto channel = offset == 0x065U   ? 0U
                                 : offset == 0x06DU ? 1U
                                 : offset == 0x075U ? 2U
                                                    : 3U;
            TriggerSoundChannel(channel);
        }
        break;
    case soundControlHighOffset + 1U:
        // Bits 11 and 15 of SOUNDCNT_H reset FIFO A and B and always read as zero.
        for (std::size_t fifo = 0U; fifo < soundFifo_.size(); ++fifo)
        {
            if ((value & (fifo == 0U ? 0x08U : 0x80U)) != 0U)
            {
                soundFifoRead_[fifo] = 0U;
                soundFifoWrite_[fifo] = 0U;
                soundFifoCount_[fifo] = 0U;
            }
        }
        io_[offset] = static_cast<std::uint8_t>(value & 0x77U);
        break;
    default:
        break;
    }
}

bool EmulatorCore::SoundChannelDacEnabled(std::size_t channel) const
{
    switch (channel)
    {
    case 0U:
        return (io_[0x063U] & 0xF8U) != 0U;
    case 1U:
        return (io_[0x069U] & 0xF8U) != 0U;
    case 2U:
        return (io_[0x070U] & 0x80U) != 0U;
    default:
        return (io_[0x079U] & 0xF8U) != 0U;
    }
}

std::uint32_t EmulatorCore::SoundChannelPeriod(std::size_t channel) const
{
    // Cycles between waveform steps: square channels step eight times per period at
    // 131072/(2048-n) Hz, the wave channel plays digits at 2097152/(2048-n) Hz, and the noise
    // channel shifts at 524288/r/2^(s+1) Hz with r=0 counting as 0.5.
    const auto frequency = [this](std::uint32_t offset)
    {
        return static_cast<std::uint32_t>(io_[offset]) |
               (static_cast<std::uint32_t>(io_[offset + 1U] & 7U) << 8U);
    };
    switch (channel)
    {
    case 0U:
        return (2048U - frequency(0x064U)) * 16U;
    case 1U:
        return (2048U - frequency(0x06CU)) * 16U;
    case 2U:
        return (2048U - frequency(0x074U)) * 8U;
    default:
    {
        const auto ratio = static_cast<std::uint32_t>(io_[0x07CU] & 7U);
        const auto shift = static_cast<std::uint32_t>(io_[0x07CU] >> 4U);
        return (ratio == 0U ? 16U : 32U * ratio) << (shift + 1U);
    }
    }
}

std::int32_t EmulatorCore::SoundChannelLevel(std::size_t channel) const
{
    if (!soundChannelEnabled_[channel])
    {
        return 0;
    }
    const auto volume = static_cast<std::int32_t>(soundVolume_[channel]);
    if (channel < 2U)
    {
        // Duty cycles of 12.5%, 25%, 50%, and 75% are high for 1, 2, 4, or 6 of 8 steps.
        constexpr std::array<std::uint32_t, 4U> highSteps{1U, 2U, 4U, 6U};
        const auto duty = static_cast<std::size_t>(io_[channel == 0U ? 0x062U : 0x068U] >> 6U);
        return soundPosition_[channel] < highSteps[duty] ? volume : -volume;
    }
    if (channel == 2U)
    {
        const auto bank = static_cast<std::uint32_t>((io_[0x070U] >> 6U) & 1U);
        const auto position = soundPosition_[2];
        const auto waveByte = waveRam_[(bank * 16U + position / 2U) % waveRam_.size()];
        // The high nibble of each byte plays first.
        const auto digit =
            static_cast<std::int32_t>((position & 1U) == 0U ? waveByte >> 4U : waveByte & 0x0FU);
        const auto level = digit * 2 - 15;
        const auto volumeControl = io_[0x073U];
        if ((volumeControl & 0x80U) != 0U)
        {
            return level * 3 / 4;
        }
        switch ((volumeControl >> 5U) & 3U)
        {
        case 1U:
            return level;
        case 2U:
            return level / 2;
        case 3U:
            return level / 4;
        default:
            return 0;
        }
    }
    return noiseOutputHigh_ ? volume : -volume;
}

void EmulatorCore::TriggerSoundChannel(std::size_t channel)
{
    constexpr std::array<std::uint32_t, 4U> maximumLengths{64U, 64U, 256U, 64U};
    constexpr std::array<std::uint32_t, 4U> envelopeOffsets{0x063U, 0x069U, 0U, 0x079U};
    if (soundLength_[channel] == 0U)
    {
        soundLength_[channel] = maximumLengths[channel];
    }
    soundPosition_[channel] = 0U;
    soundTimer_[channel] = SoundChannelPeriod(channel);
    if (channel != 2U)
    {
        const auto envelope = io_[envelopeOffsets[channel]];
        soundVolume_[channel] = static_cast<std::uint8_t>(envelope >> 4U);
        soundEnvelopeTimer_[channel] = static_cast<std::uint8_t>(envelope & 7U);
    }
    if (channel == 3U)
    {
        noiseLfsr_ = (io_[0x07CU] & 0x08U) != 0U ? std::uint16_t{0x40U} : std::uint16_t{0x4000U};
        noiseOutputHigh_ = false;
    }
    soundChannelEnabled_[channel] = SoundChannelDacEnabled(channel);
    if (channel == 0U)
    {
        sweepShadowFrequency_ = static_cast<std::uint32_t>(io_[0x064U]) |
                                (static_cast<std::uint32_t>(io_[0x065U] & 7U) << 8U);
        const auto sweepTime = static_cast<std::uint8_t>((io_[0x060U] >> 4U) & 7U);
        sweepTimer_ = sweepTime == 0U ? std::uint8_t{8U} : sweepTime;
        const auto shift = io_[0x060U] & 7U;
        if (shift != 0U)
        {
            const auto delta = sweepShadowFrequency_ >> shift;
            if ((io_[0x060U] & 0x08U) == 0U && sweepShadowFrequency_ + delta > 2047U)
            {
                soundChannelEnabled_[0] = false;
            }
        }
    }
}

void EmulatorCore::ClockFrameSequencer()
{
    const auto step = frameSequencerStep_;
    frameSequencerStep_ = static_cast<std::uint8_t>((step + 1U) & 7U);

    if ((step & 1U) == 0U)
    {
        // Length counters run at 256 Hz when the channel's length flag is set.
        constexpr std::array<std::uint32_t, 4U> controlOffsets{0x065U, 0x06DU, 0x075U, 0x07DU};
        for (std::size_t channel = 0U; channel < soundLength_.size(); ++channel)
        {
            if ((io_[controlOffsets[channel]] & 0x40U) == 0U || soundLength_[channel] == 0U)
            {
                continue;
            }
            --soundLength_[channel];
            if (soundLength_[channel] == 0U)
            {
                soundChannelEnabled_[channel] = false;
            }
        }
    }

    if ((step == 2U || step == 6U) && soundChannelEnabled_[0])
    {
        // The 128 Hz sweep unit changes channel 1's frequency by shadow >> shift.
        if (sweepTimer_ > 0U)
        {
            --sweepTimer_;
        }
        if (sweepTimer_ == 0U)
        {
            const auto sweep = io_[0x060U];
            const auto sweepTime = static_cast<std::uint8_t>((sweep >> 4U) & 7U);
            sweepTimer_ = sweepTime == 0U ? std::uint8_t{8U} : sweepTime;
            const auto shift = sweep & 7U;
            const bool decrease = (sweep & 0x08U) != 0U;
            const auto nextFrequency = [this, shift, decrease]()
            {
                const auto delta = sweepShadowFrequency_ >> shift;
                return decrease ? sweepShadowFrequency_ - delta : sweepShadowFrequency_ + delta;
            };
            if (sweepTime != 0U)
            {
                const auto frequency = nextFrequency();
                if (frequency > 2047U)
                {
                    soundChannelEnabled_[0] = false;
                }
                else if (shift != 0U)
                {
                    sweepShadowFrequency_ = frequency;
                    io_[0x064U] = static_cast<std::uint8_t>(frequency);
                    io_[0x065U] =
                        static_cast<std::uint8_t>((io_[0x065U] & ~7U) | (frequency >> 8U));
                    if (nextFrequency() > 2047U)
                    {
                        soundChannelEnabled_[0] = false;
                    }
                }
            }
        }
    }

    if (step == 7U)
    {
        // The 64 Hz envelope unit steps volume every n ticks.
        constexpr std::array<std::size_t, 3U> envelopeChannels{0U, 1U, 3U};
        constexpr std::array<std::uint32_t, 3U> envelopeOffsets{0x063U, 0x069U, 0x079U};
        for (std::size_t index = 0U; index < envelopeChannels.size(); ++index)
        {
            const auto channel = envelopeChannels[index];
            const auto envelope = io_[envelopeOffsets[index]];
            const auto period = static_cast<std::uint8_t>(envelope & 7U);
            if (!soundChannelEnabled_[channel] || period == 0U)
            {
                continue;
            }
            if (soundEnvelopeTimer_[channel] > 0U)
            {
                --soundEnvelopeTimer_[channel];
            }
            if (soundEnvelopeTimer_[channel] != 0U)
            {
                continue;
            }
            soundEnvelopeTimer_[channel] = period;
            if ((envelope & 0x08U) != 0U && soundVolume_[channel] < 15U)
            {
                ++soundVolume_[channel];
            }
            else if ((envelope & 0x08U) == 0U && soundVolume_[channel] > 0U)
            {
                --soundVolume_[channel];
            }
        }
    }
}

void EmulatorCore::AdvanceSoundChannels(std::uint32_t cycles)
{
    for (std::size_t channel = 0U; channel < soundChannelEnabled_.size(); ++channel)
    {
        if (!soundChannelEnabled_[channel])
        {
            continue;
        }
        if (soundTimer_[channel] > cycles)
        {
            soundTimer_[channel] -= cycles;
            continue;
        }
        const auto period = SoundChannelPeriod(channel);
        const auto elapsed = cycles - soundTimer_[channel];
        const auto steps = 1U + elapsed / period;
        soundTimer_[channel] = period - elapsed % period;
        if (channel < 2U)
        {
            soundPosition_[channel] = (soundPosition_[channel] + steps) % 8U;
        }
        else if (channel == 2U)
        {
            const auto digits = (io_[0x070U] & 0x20U) != 0U ? 64U : 32U;
            soundPosition_[2] = (soundPosition_[2] + steps) % digits;
        }
        else
        {
            // Shift the LFSR right; a carry of 1 outputs high and applies the feedback taps.
            const auto taps =
                (io_[0x07CU] & 0x08U) != 0U ? std::uint16_t{0x60U} : std::uint16_t{0x6000U};
            for (std::uint32_t step = 0U; step < steps; ++step)
            {
                const bool carry = (noiseLfsr_ & 1U) != 0U;
                noiseLfsr_ = static_cast<std::uint16_t>(noiseLfsr_ >> 1U);
                if (carry)
                {
                    noiseLfsr_ = static_cast<std::uint16_t>(noiseLfsr_ ^ taps);
                }
                noiseOutputHigh_ = carry;
            }
        }
    }
}

void EmulatorCore::AdvanceAudio(std::uint32_t cycles)
{
    const bool masterEnabled = (io_[soundControlMasterOffset] & 0x80U) != 0U;
    while (cycles > 0U)
    {
        // Run the sound circuit up to the next output sample, then mix that sample.
        const auto untilSample = static_cast<std::uint32_t>(
            (soundSampleClock - audioSampleRemainder_ + audioSampleRate - 1U) / audioSampleRate);
        const auto chunk = std::min(cycles, std::max(untilSample, 1U));
        if (masterEnabled)
        {
            AdvanceSoundChannels(chunk);
            frameSequencerCycles_ += chunk;
            while (frameSequencerCycles_ >= frameSequencerPeriod)
            {
                frameSequencerCycles_ -= frameSequencerPeriod;
                ClockFrameSequencer();
            }
        }
        audioSampleRemainder_ += static_cast<std::uint64_t>(chunk) * audioSampleRate;
        if (audioSampleRemainder_ >= soundSampleClock)
        {
            audioSampleRemainder_ -= soundSampleClock;
            EmitAudioSample();
        }
        cycles -= chunk;
    }
}

void EmulatorCore::EmitAudioSample()
{
    std::int32_t left = 0;
    std::int32_t right = 0;
    if ((io_[soundControlMasterOffset] & 0x80U) != 0U)
    {
        // Each PSG channel reaches about +/-0x80 at full master volume and 100% ratio; each
        // Direct Sound FIFO reaches +/-0x200 at 100%.
        const auto control = RawIo16(soundControlLowOffset);
        const auto directSoundControl = RawIo16(soundControlHighOffset);
        std::int32_t psgLeft = 0;
        std::int32_t psgRight = 0;
        for (std::size_t channel = 0U; channel < soundChannelEnabled_.size(); ++channel)
        {
            const auto level = SoundChannelLevel(channel);
            if ((control & (1U << (channel + 8U))) != 0U)
            {
                psgRight += level;
            }
            if ((control & (1U << (channel + 12U))) != 0U)
            {
                psgLeft += level;
            }
        }
        psgRight *= static_cast<std::int32_t>(control & 7U) + 1;
        psgLeft *= static_cast<std::int32_t>((control >> 4U) & 7U) + 1;
        const auto ratioDivisor = (directSoundControl & 3U) == 0U   ? 4
                                  : (directSoundControl & 3U) == 1U ? 2
                                                                    : 1;
        left = psgLeft / ratioDivisor;
        right = psgRight / ratioDivisor;
        for (std::size_t fifo = 0U; fifo < directSoundSample_.size(); ++fifo)
        {
            const auto scale = (directSoundControl & (1U << (2U + fifo))) != 0U ? 4 : 2;
            const auto sample = static_cast<std::int32_t>(directSoundSample_[fifo]) * scale;
            if ((directSoundControl & (1U << (8U + fifo * 4U))) != 0U)
            {
                right += sample;
            }
            if ((directSoundControl & (1U << (9U + fifo * 4U))) != 0U)
            {
                left += sample;
            }
        }
    }
    // SOUNDBIAS centres the mix in the 10-bit output range, which clips at 0 and 0x3FF.
    const auto bias = static_cast<std::int32_t>(RawIo16(soundBiasOffset) & 0x3FEU);
    const auto output = [bias](std::int32_t value)
    {
        const auto clipped = std::clamp(value + bias, 0, 0x3FF) - bias;
        return static_cast<std::int16_t>(std::clamp(clipped * 64, -32768, 32767));
    };
    // Bound the buffer if a caller runs many instructions without collecting samples.
    constexpr std::size_t maximumBufferedSamples = 4U * audioSampleRate * 2U;
    if (audioSamples_.size() + 2U <= maximumBufferedSamples)
    {
        audioSamples_.push_back(output(left));
        audioSamples_.push_back(output(right));
    }
}

void EmulatorCore::ClockDirectSound(std::size_t timer, std::uint32_t overflows)
{
    if ((io_[soundControlMasterOffset] & 0x80U) == 0U)
    {
        return;
    }
    const auto control = RawIo16(soundControlHighOffset);
    for (std::size_t fifo = 0U; fifo < soundFifo_.size(); ++fifo)
    {
        const auto selectedTimer =
            static_cast<std::size_t>((control >> (fifo == 0U ? 10U : 14U)) & 1U);
        if (selectedTimer != timer)
        {
            continue;
        }
        const auto fifoAddress = ioBase + (fifo == 0U ? soundFifoAOffset : soundFifoBOffset);
        // Each overflow plays the next FIFO byte; the last byte holds when the FIFO runs dry.
        const auto samples = std::min(overflows, 64U);
        for (std::uint32_t sample = 0U; sample < samples; ++sample)
        {
            if (soundFifoCount_[fifo] > 0U)
            {
                directSoundSample_[fifo] = soundFifo_[fifo][soundFifoRead_[fifo]];
                soundFifoRead_[fifo] = (soundFifoRead_[fifo] + 1U) % soundFifo_[fifo].size();
                --soundFifoCount_[fifo];
            }
            if (soundFifoCount_[fifo] <= 16U)
            {
                // A half-empty FIFO requests four more words from the sound DMA channel
                // pointed at it.
                for (std::uint32_t channel = 1U; channel <= 2U; ++channel)
                {
                    if (dmaDestination_[channel] == fifoAddress)
                    {
                        TriggerDma(channel, DmaEvent::SoundFifo);
                    }
                }
            }
        }
    }
}

void EmulatorCore::RunInstructions(std::uint32_t instructionCount)
{
    for (std::uint32_t step = 0U; loaded_ && step < instructionCount; ++step)
    {
        AdvanceVideoCycles(StepCpu());
    }
}

std::uint32_t EmulatorCore::AccessCycles(std::uint32_t address, std::uint32_t width,
                                         bool sequential) const
{
    // Total bus cycles (1 + wait states) for one access, from GBATEK's memory timing table.
    constexpr std::array<std::uint32_t, 4U> firstAccessWaits{4U, 3U, 2U, 8U};
    constexpr std::array<std::array<std::uint32_t, 2U>, 3U> sequentialWaits{
        {{2U, 1U}, {4U, 1U}, {8U, 1U}}};
    const auto region = address >> 24U;
    if (region == (externalWorkRamBase >> 24U))
    {
        return width == 32U ? 6U : 3U;
    }
    if (region == (paletteRamBase >> 24U) || region == (videoRamBase >> 24U))
    {
        return width == 32U ? 2U : 1U;
    }
    if (region < 0x08U || region > 0x0FU || io_.empty())
    {
        return 1U;
    }
    const auto waitControl = static_cast<std::uint16_t>(
        io_[waitControlOffset] | (static_cast<std::uint16_t>(io_[waitControlOffset + 1U]) << 8U));
    if (region >= 0x0EU)
    {
        return firstAccessWaits[waitControl & 3U] + 1U;
    }
    // Game Pak wait states 0, 1, and 2 each cover a 32 MiB window and use a 16-bit bus, so a
    // 32-bit access is a first access followed by a sequential one.
    const auto waitState = (region - 0x08U) / 2U;
    const auto firstWait = firstAccessWaits[(waitControl >> (2U + waitState * 3U)) & 3U];
    const auto sequentialWait =
        sequentialWaits[waitState][(waitControl >> (4U + waitState * 3U)) & 1U];
    const auto firstAccess = (sequential ? sequentialWait : firstWait) + 1U;
    return width == 32U ? firstAccess + sequentialWait + 1U : firstAccess;
}

std::uint32_t EmulatorCore::FetchCycles(std::uint32_t address, std::uint32_t width) const
{
    const auto region = address >> 24U;
    const auto waitControl =
        io_.empty() ? std::uint16_t{0U}
                    : static_cast<std::uint16_t>(
                          io_[waitControlOffset] |
                          (static_cast<std::uint16_t>(io_[waitControlOffset + 1U]) << 8U));
    // Approximation: with the Game Pak prefetch buffer enabled, sequential opcode fetches from
    // ROM usually hit the buffer and cost one cycle per halfword.
    if (region >= 0x08U && region <= 0x0DU && (waitControl & prefetchEnableBit) != 0U)
    {
        return width / 16U;
    }
    return AccessCycles(address, width, true);
}

void EmulatorCore::AddDataCycles(std::uint32_t address, std::uint32_t width, std::uint32_t count)
{
    if (count == 0U)
    {
        return;
    }
    pendingCycles_ +=
        AccessCycles(address, width, false) + (count - 1U) * AccessCycles(address, width, true);
}

std::uint32_t EmulatorCore::StepCpu()
{
    pendingCycles_ = 0U;
    if (halted_)
    {
        const auto requested = static_cast<std::uint16_t>(
            Read16(interruptEnableAddress) & Read16(interruptFlagAddress) & interruptRequestMask);
        if (requested == 0U)
        {
            dmaStallCycles_ = 0U;
            return CyclesUntilNextEvent();
        }
        halted_ = false;
    }

    std::uint32_t cycles = 0U;
    if (InterruptPending())
    {
        EnterIrqException();
        // The exception refills the pipeline from the BIOS vector: one N and one S fetch.
        cycles = 3U;
    }
    else if (intrWaitActive_ && registers_[15] == intrWaitReturnAddress_ &&
             (cpsr_ & processorModeMask) == intrWaitMode_)
    {
        // IntrWait's BIOS loop: finish once a handler has acknowledged a requested interrupt in
        // the BIOS check flags, otherwise halt until the next interrupt.
        const auto biosFlags = Read16(biosInterruptCheckFlagAddress);
        if ((biosFlags & intrWaitMask_) == 0U)
        {
            halted_ = true;
            cycles = 1U;
        }
        else
        {
            Write16(biosInterruptCheckFlagAddress,
                    static_cast<std::uint16_t>(biosFlags & ~intrWaitMask_));
            intrWaitActive_ = false;
        }
    }
    else if (biosBusyCycles_ != 0U && registers_[15] == biosBusyReturnAddress_ &&
             (cpsr_ & processorModeMask) == biosBusyMode_)
    {
        // Finish a long BIOS call's time up to the next event, where an interrupt may arrive.
        cycles = std::min(biosBusyCycles_, CyclesUntilNextEvent());
        biosBusyCycles_ -= cycles;
    }

    if (cycles == 0U)
    {
        const bool thumb = IsThumb(cpsr_);
        const auto width = thumb ? 16U : 32U;
        const auto address = registers_[15];
        pendingCycles_ += FetchCycles(address, width);
        if (address < biosSize)
        {
            biosLatch_ = Read32(address);
        }
        if (thumb)
        {
            StepThumb();
        }
        else
        {
            StepArm();
        }
        if (registers_[15] != address + width / 8U)
        {
            // A taken branch discards the pipeline and refetches with one N and one S access.
            const auto targetWidth = IsThumb(cpsr_) ? 16U : 32U;
            pendingCycles_ += AccessCycles(registers_[15], targetWidth, false) +
                              FetchCycles(registers_[15] + targetWidth / 8U, targetWidth);
        }
        cycles = pendingCycles_;
    }
    cycles += dmaStallCycles_;
    dmaStallCycles_ = 0U;
    return std::max(cycles, 1U);
}

void EmulatorCore::AdvanceVideoCycles(std::uint32_t cycles)
{
    if (cycles == 0U)
    {
        return;
    }
    const auto previousCycle = videoCycles_;
    const auto currentCycle = videoCycles_ + cycles;
    // Timers and sound advance together in short pieces, so a long DMA stall or BIOS wait plays
    // each Direct Sound sample at its own time instead of skipping to the last one.
    constexpr std::uint32_t soundStepCycles = 128U;
    for (auto remaining = cycles; remaining != 0U;)
    {
        const auto piece = std::min(remaining, soundStepCycles);
        AdvanceTimers(piece);
        AdvanceAudio(piece);
        remaining -= piece;
    }

    const auto firstLine = previousCycle / cyclesPerScanline;
    const auto lastLine = currentCycle / cyclesPerScanline;
    for (auto absoluteLine = firstLine; absoluteLine <= lastLine; ++absoluteLine)
    {
        const auto lineStart = static_cast<std::uint64_t>(absoluteLine) * cyclesPerScanline;
        const auto line = static_cast<std::uint32_t>(absoluteLine % scanlinesPerFrame);
        const auto displayStatus = static_cast<std::uint16_t>(
            io_[displayStatusAddress - ioBase] |
            (static_cast<std::uint16_t>(io_[displayStatusAddress + 1U - ioBase]) << 8U));
        if (lineStart > previousCycle && lineStart <= currentCycle)
        {
            if (line == visibleScanlines)
            {
                if ((displayStatus & vblankIrqEnableBit) != 0U)
                {
                    io_[interruptFlagAddress - ioBase] |=
                        static_cast<std::uint8_t>(vblankInterruptBit);
                }
                for (std::uint32_t channel = 0U; channel < 4U; ++channel)
                {
                    TriggerDma(channel, DmaEvent::VBlank);
                }
                // The affine reference counters reload from BGxX/BGxY at the start of VBlank.
                for (std::size_t background = 0U; background < 2U; ++background)
                {
                    ReloadAffineReference(background, 0U);
                    ReloadAffineReference(background, 1U);
                }
                frameComplete_ = true;
            }
            const auto compareLine = static_cast<std::uint32_t>(displayStatus >> 8U);
            if ((displayStatus & (1U << 5U)) != 0U && line == compareLine)
            {
                io_[interruptFlagAddress - ioBase] |= static_cast<std::uint8_t>(vcountInterruptBit);
            }
        }

        const auto hblankCycle = lineStart + hblankStartCycle;
        if (hblankCycle > previousCycle && hblankCycle <= currentCycle)
        {
            if (line < visibleScanlines)
            {
                // The line is drawn from the registers as they are now; changes made in HBlank
                // (by IRQ handlers or HBlank DMA) take effect on the next line.
                RenderScanline(line);
                for (std::size_t background = 0U; background < 2U; ++background)
                {
                    const auto matrixOffset = 0x20U + background * 0x10U;
                    const auto pb = static_cast<std::int16_t>(
                        io_[matrixOffset + 2U] |
                        (static_cast<std::uint16_t>(io_[matrixOffset + 3U]) << 8U));
                    const auto pd = static_cast<std::int16_t>(
                        io_[matrixOffset + 6U] |
                        (static_cast<std::uint16_t>(io_[matrixOffset + 7U]) << 8U));
                    affineReference_[background][0] += pb;
                    affineReference_[background][1] += pd;
                }
                // HBlank DMA runs only for visible lines.
                for (std::uint32_t channel = 0U; channel < 4U; ++channel)
                {
                    TriggerDma(channel, DmaEvent::HBlank);
                }
            }
            if ((displayStatus & (1U << 4U)) != 0U)
            {
                io_[interruptFlagAddress - ioBase] |= static_cast<std::uint8_t>(hblankInterruptBit);
            }
        }
    }
    videoCycles_ = currentCycle;
}

std::uint32_t EmulatorCore::CyclesUntilNextEvent() const
{
    // A halted CPU sleeps until the next HBlank or line start, or the next timer overflow.
    const auto cycleInLine = static_cast<std::uint32_t>(videoCycles_ % cyclesPerScanline);
    auto cycles = cycleInLine < hblankStartCycle ? hblankStartCycle - cycleInLine
                                                 : cyclesPerScanline - cycleInLine;
    constexpr std::array<std::uint32_t, 4U> prescalers{1U, 64U, 256U, 1024U};
    for (std::size_t timer = 0U; timer < timerCounter_.size(); ++timer)
    {
        const auto controlOffset = 0x102U + static_cast<std::uint32_t>(timer) * timerRegisterStride;
        const auto control = static_cast<std::uint16_t>(
            io_[controlOffset] | (static_cast<std::uint16_t>(io_[controlOffset + 1U]) << 8U));
        if ((control & timerEnableBit) == 0U || (timer != 0U && (control & timerCascadeBit) != 0U))
        {
            continue;
        }
        const auto ticksToOverflow = 0x10000U - static_cast<std::uint32_t>(timerCounter_[timer]);
        const auto timerCycles =
            ticksToOverflow * prescalers[control & 3U] - timerPrescalerPhase_[timer];
        cycles = std::min(cycles, timerCycles);
    }
    return std::max(cycles, 1U);
}

void EmulatorCore::AdvanceTimers(std::uint32_t cycles)
{
    constexpr std::array<std::uint32_t, 4U> prescalers{1U, 64U, 256U, 1024U};
    std::array<std::uint32_t, 4U> overflowCounts{};
    for (std::size_t timer = 0U; timer < timerCounter_.size(); ++timer)
    {
        const auto registerOffset =
            0x100U + static_cast<std::uint32_t>(timer) * timerRegisterStride;
        const auto control = static_cast<std::uint16_t>(
            io_[registerOffset + 2U] |
            (static_cast<std::uint16_t>(io_[registerOffset + 3U]) << 8U));
        if ((control & timerEnableBit) == 0U)
        {
            continue;
        }

        std::uint32_t ticks = 0U;
        if (timer != 0U && (control & timerCascadeBit) != 0U)
        {
            ticks = overflowCounts[timer - 1U];
        }
        else
        {
            const auto prescaler = prescalers[control & 3U];
            const auto elapsed = static_cast<std::uint32_t>(timerPrescalerPhase_[timer]) + cycles;
            ticks = elapsed / prescaler;
            timerPrescalerPhase_[timer] = static_cast<std::uint16_t>(elapsed % prescaler);
        }
        overflowCounts[timer] = AdvanceTimer(timer, ticks);
        if (timer < 2U && overflowCounts[timer] != 0U)
        {
            ClockDirectSound(timer, overflowCounts[timer]);
        }
    }
}

std::uint32_t EmulatorCore::AdvanceTimer(std::size_t timer, std::uint32_t ticks)
{
    if (ticks == 0U)
    {
        return 0U;
    }
    const auto registerOffset = 0x100U + static_cast<std::uint32_t>(timer) * timerRegisterStride;
    const auto reload = static_cast<std::uint16_t>(
        io_[registerOffset] | (static_cast<std::uint16_t>(io_[registerOffset + 1U]) << 8U));
    const auto ticksToOverflow = 0x10000U - static_cast<std::uint32_t>(timerCounter_[timer]);
    if (ticks < ticksToOverflow)
    {
        timerCounter_[timer] = static_cast<std::uint16_t>(timerCounter_[timer] + ticks);
        return 0U;
    }

    ticks -= ticksToOverflow;
    const auto period = 0x10000U - static_cast<std::uint32_t>(reload);
    const auto overflowCount = 1U + ticks / period;
    const auto remainder = ticks % period;
    timerCounter_[timer] = static_cast<std::uint16_t>(reload + remainder);
    const auto control = static_cast<std::uint16_t>(
        io_[registerOffset + 2U] | (static_cast<std::uint16_t>(io_[registerOffset + 3U]) << 8U));
    if ((control & timerIrqEnableBit) != 0U)
    {
        io_[interruptFlagAddress - ioBase] |= static_cast<std::uint8_t>(1U << (3U + timer));
    }
    return overflowCount;
}

bool EmulatorCore::InterruptPending() const
{
    if ((Read16(interruptMasterEnableAddress) & 1U) == 0U || (cpsr_ & interruptDisableBit) != 0U)
    {
        return false;
    }
    return (Read16(interruptEnableAddress) & Read16(interruptFlagAddress) & interruptRequestMask) !=
           0U;
}

void EmulatorCore::SwitchProcessorMode(std::uint32_t cpsr)
{
    constexpr std::size_t fiqBank = 1U;
    const auto oldBank = BankIndex(cpsr_);
    const auto newBank = BankIndex(cpsr);
    if (oldBank != newBank)
    {
        bankedStackPointer_[oldBank] = registers_[13];
        bankedLinkRegister_[oldBank] = registers_[14];
        // FIQ mode also banks r8-r12.
        if (oldBank == fiqBank)
        {
            for (std::size_t index = 0U; index < fiqHighRegisters_.size(); ++index)
            {
                fiqHighRegisters_[index] = registers_[8U + index];
                registers_[8U + index] = userHighRegisters_[index];
            }
        }
        if (newBank == fiqBank)
        {
            for (std::size_t index = 0U; index < userHighRegisters_.size(); ++index)
            {
                userHighRegisters_[index] = registers_[8U + index];
                registers_[8U + index] = fiqHighRegisters_[index];
            }
        }
        registers_[13] = bankedStackPointer_[newBank];
        registers_[14] = bankedLinkRegister_[newBank];
    }
    cpsr_ = cpsr;
}

std::uint32_t EmulatorCore::SavedStatus() const
{
    // User and System mode have no SPSR; reading it there is unpredictable, so return CPSR.
    const auto bank = BankIndex(cpsr_);
    return bank == 0U ? cpsr_ : savedStatus_[bank];
}

void EmulatorCore::SetSavedStatus(std::uint32_t value)
{
    const auto bank = BankIndex(cpsr_);
    if (bank != 0U)
    {
        savedStatus_[bank] = value;
    }
}

std::uint32_t EmulatorCore::UserRegister(std::uint32_t index) const
{
    const auto bank = BankIndex(cpsr_);
    if (index >= 8U && index <= 12U && bank == BankIndex(processorModeFiq))
    {
        return userHighRegisters_[index - 8U];
    }
    if ((index == 13U || index == 14U) && bank != 0U)
    {
        return index == 13U ? bankedStackPointer_[0] : bankedLinkRegister_[0];
    }
    return registers_[index];
}

void EmulatorCore::SetUserRegister(std::uint32_t index, std::uint32_t value)
{
    const auto bank = BankIndex(cpsr_);
    if (index >= 8U && index <= 12U && bank == BankIndex(processorModeFiq))
    {
        userHighRegisters_[index - 8U] = value;
    }
    else if (index == 13U && bank != 0U)
    {
        bankedStackPointer_[0] = value;
    }
    else if (index == 14U && bank != 0U)
    {
        bankedLinkRegister_[0] = value;
    }
    else
    {
        registers_[index] = value;
    }
}

void EmulatorCore::EnterIrqException()
{
    const auto interruptedStatus = cpsr_;
    // LR_irq is the next instruction's address plus four, so SUBS PC, LR, #4 resumes there in
    // both ARM and Thumb state.
    const auto returnAddress = registers_[15] + 4U;
    SwitchProcessorMode((cpsr_ & ~(processorModeMask | thumbStateBit)) | processorModeIrq |
                        interruptDisableBit);
    savedStatus_[BankIndex(processorModeIrq)] = interruptedStatus;
    registers_[14] = returnAddress;
    registers_[15] = irqVectorAddress;
}

void EmulatorCore::ReloadAffineReference(std::size_t background, std::size_t coordinate)
{
    // BGxX/BGxY are signed 20.8 fixed-point values stored in the low 28 bits.
    const auto offset = 0x28U + background * 0x10U + coordinate * 4U;
    auto value = static_cast<std::uint32_t>(io_[offset]) |
                 (static_cast<std::uint32_t>(io_[offset + 1U]) << 8U) |
                 (static_cast<std::uint32_t>(io_[offset + 2U]) << 16U) |
                 (static_cast<std::uint32_t>(io_[offset + 3U]) << 24U);
    value &= 0x0FFFFFFFU;
    if ((value & 0x08000000U) != 0U)
    {
        value |= 0xF0000000U;
    }
    affineReference_[background][coordinate] = std::bit_cast<std::int32_t>(value);
}

namespace
{
// Line buffers hold 15-bit BGR colors; bit 15 marks a pixel no layer covers.
constexpr std::uint16_t transparentPixel = 0x8000U;
// Layer numbers match the bit positions of WININ, WINOUT, and BLDCNT's target fields.
constexpr std::uint32_t objectLayer = 4U;
constexpr std::uint32_t backdropLayer = 5U;
constexpr std::uint32_t noLayer = 6U;
constexpr std::uint32_t effectsEnableBit = 1U << 5U;
constexpr std::uint32_t mosaicOffset = 0x4CU;

[[nodiscard]] std::uint16_t BlendColors(std::uint16_t top, std::uint16_t bottom,
                                        std::uint32_t topWeight, std::uint32_t bottomWeight)
{
    std::uint32_t result = 0U;
    for (std::uint32_t shift = 0U; shift < 15U; shift += 5U)
    {
        const auto topChannel = static_cast<std::uint32_t>(top >> shift) & 31U;
        const auto bottomChannel = static_cast<std::uint32_t>(bottom >> shift) & 31U;
        result |= std::min<std::uint32_t>(
                      (topChannel * topWeight + bottomChannel * bottomWeight) / 16U, 31U)
                  << shift;
    }
    return static_cast<std::uint16_t>(result);
}

[[nodiscard]] std::uint16_t BrightenColor(std::uint16_t color, std::uint32_t factor)
{
    std::uint32_t result = 0U;
    for (std::uint32_t shift = 0U; shift < 15U; shift += 5U)
    {
        const auto channel = static_cast<std::uint32_t>(color >> shift) & 31U;
        result |= (channel + (31U - channel) * factor / 16U) << shift;
    }
    return static_cast<std::uint16_t>(result);
}

[[nodiscard]] std::uint16_t DarkenColor(std::uint16_t color, std::uint32_t factor)
{
    std::uint32_t result = 0U;
    for (std::uint32_t shift = 0U; shift < 15U; shift += 5U)
    {
        const auto channel = static_cast<std::uint32_t>(color >> shift) & 31U;
        result |= (channel - channel * factor / 16U) << shift;
    }
    return static_cast<std::uint16_t>(result);
}

// Window edges are a start coordinate and an exclusive end; a start past the end wraps around.
[[nodiscard]] bool InsideWindowRange(std::uint32_t position, std::uint32_t start, std::uint32_t end)
{
    return start <= end ? position >= start && position < end : position >= start || position < end;
}
} // namespace

void EmulatorCore::RenderScanline(std::uint32_t line)
{
    auto* const row = pixels_.data() + static_cast<std::size_t>(line) * screenWidth;
    // Forced blank fills the display with white regardless of the selected video mode.
    if ((displayControl_ & (1U << 7U)) != 0U)
    {
        std::fill(row, row + screenWidth, 0xFFFFFFFFU);
        return;
    }
    const auto mode = displayControl_ & 7U;
    if (mode > 5U)
    {
        std::fill(row, row + screenWidth, 0xFF000000U);
        return;
    }
    const auto paletteColor = [this](std::size_t index)
    {
        const auto offset = index * 2U;
        return static_cast<std::uint16_t>(
            (static_cast<std::uint32_t>(palette_[offset]) |
             (static_cast<std::uint32_t>(palette_[offset + 1U]) << 8U)) &
            0x7FFFU);
    };
    const auto videoColor = [this](std::size_t offset)
    {
        return static_cast<std::uint16_t>((static_cast<std::uint32_t>(vram_[offset]) |
                                           (static_cast<std::uint32_t>(vram_[offset + 1U]) << 8U)) &
                                          0x7FFFU);
    };

    const auto mosaic = RawIo16(mosaicOffset);
    const auto mosaicWidth = static_cast<std::size_t>(mosaic & 15U) + 1U;
    const auto mosaicHeight = static_cast<std::uint32_t>((mosaic >> 4U) & 15U) + 1U;
    const auto pageOffset = (displayControl_ & (1U << 4U)) != 0U ? 0xA000U : 0U;

    // Each enabled background is drawn into its own line, then the layers are combined.
    std::array<std::array<std::uint16_t, screenWidth>, 4> layers{};
    std::array<bool, 4> layerEnabled{};
    std::array<std::uint8_t, 4> layerPriority{};
    for (std::uint32_t background = 0U; background < 4U; ++background)
    {
        if ((displayControl_ & (1U << (8U + background))) == 0U)
        {
            continue;
        }
        const bool text = mode == 0U || (mode == 1U && background < 2U);
        const bool affine = (mode == 1U && background == 2U) || (mode == 2U && background >= 2U);
        const bool bitmap = mode >= 3U && background == 2U;
        if (!text && !affine && !bitmap)
        {
            continue;
        }
        const auto backgroundControl = RawIo16(0x08U + background * 2U);
        layerEnabled[background] = true;
        layerPriority[background] = static_cast<std::uint8_t>(backgroundControl & 3U);
        auto& layer = layers[background];
        layer.fill(transparentPixel);

        // Mosaic samples the top-left pixel of each block: earlier columns are already drawn.
        const bool mosaicEnabled = (backgroundControl & (1U << 6U)) != 0U;
        const auto sourceLine = mosaicEnabled ? line - line % mosaicHeight : line;
        const auto mosaicSource = [&](std::size_t x) -> std::size_t
        { return mosaicEnabled ? x - x % mosaicWidth : x; };

        const auto characterBase =
            static_cast<std::size_t>((backgroundControl >> 2U) & 3U) * 0x4000U;
        const auto screenBase = static_cast<std::size_t>((backgroundControl >> 8U) & 31U) * 0x800U;
        if (bitmap)
        {
            // Mode 3 is a full-screen bitmap of direct colors, mode 4 an indexed bitmap with two
            // pages, and mode 5 a 160x128 direct-color bitmap with two pages.
            for (std::size_t x = 0U; x < screenWidth; ++x)
            {
                const auto sourceX = mosaicSource(x);
                if (sourceX != x)
                {
                    layer[x] = layer[sourceX];
                    continue;
                }
                if (mode == 3U)
                {
                    layer[x] =
                        videoColor((static_cast<std::size_t>(sourceLine) * screenWidth + x) * 2U);
                }
                else if (mode == 4U)
                {
                    const auto colorIndex =
                        vram_[pageOffset + static_cast<std::size_t>(sourceLine) * screenWidth + x];
                    // Mode 4 palette index zero is transparent, so OBJ and backdrop remain visible.
                    if (colorIndex != 0U)
                    {
                        layer[x] = paletteColor(colorIndex);
                    }
                }
                else if (sourceLine < 128U && x < 160U)
                {
                    layer[x] = videoColor(pageOffset +
                                          (static_cast<std::size_t>(sourceLine) * 160U + x) * 2U);
                }
            }
            continue;
        }
        if (affine)
        {
            const auto size = (backgroundControl >> 14U) & 3U;
            const auto dimension = 128U << size;
            const auto tilesAcross = dimension / 8U;
            const auto matrixOffset = 0x20U + (background - 2U) * 0x10U;
            const auto pa =
                static_cast<std::int32_t>(static_cast<std::int16_t>(RawIo16(matrixOffset)));
            const auto pb =
                static_cast<std::int32_t>(static_cast<std::int16_t>(RawIo16(matrixOffset + 2U)));
            const auto pc =
                static_cast<std::int32_t>(static_cast<std::int16_t>(RawIo16(matrixOffset + 4U)));
            const auto pd =
                static_cast<std::int32_t>(static_cast<std::int16_t>(RawIo16(matrixOffset + 6U)));
            // The internal reference point already includes PB/PD for every earlier line; a
            // mosaic block steps back to its first line.
            const auto linesBack = static_cast<std::int32_t>(line - sourceLine);
            const auto referenceX = affineReference_[background - 2U][0] - pb * linesBack;
            const auto referenceY = affineReference_[background - 2U][1] - pd * linesBack;
            const bool wrap = (backgroundControl & (1U << 13U)) != 0U;
            for (std::size_t x = 0U; x < screenWidth; ++x)
            {
                const auto sourceColumn = mosaicSource(x);
                if (sourceColumn != x)
                {
                    layer[x] = layer[sourceColumn];
                    continue;
                }
                auto sourceX = (referenceX + pa * static_cast<std::int32_t>(x)) >> 8;
                auto sourceY = (referenceY + pc * static_cast<std::int32_t>(x)) >> 8;
                if (wrap)
                {
                    sourceX = static_cast<std::int32_t>(static_cast<std::uint32_t>(sourceX) &
                                                        (dimension - 1U));
                    sourceY = static_cast<std::int32_t>(static_cast<std::uint32_t>(sourceY) &
                                                        (dimension - 1U));
                }
                else if (sourceX < 0 || sourceY < 0 ||
                         sourceX >= static_cast<std::int32_t>(dimension) ||
                         sourceY >= static_cast<std::int32_t>(dimension))
                {
                    continue;
                }
                const auto worldX = static_cast<std::uint32_t>(sourceX);
                const auto worldY = static_cast<std::uint32_t>(sourceY);
                const auto tileNumber =
                    vram_[screenBase + (worldY / 8U) * tilesAcross + worldX / 8U];
                const auto colorIndex =
                    vram_[characterBase + static_cast<std::size_t>(tileNumber) * 64U +
                          (worldY & 7U) * 8U + (worldX & 7U)];
                if (colorIndex != 0U)
                {
                    layer[x] = paletteColor(colorIndex);
                }
            }
            continue;
        }
        const auto size = (backgroundControl >> 14U) & 3U;
        const auto width = (size & 1U) != 0U ? 512U : 256U;
        const auto height = (size & 2U) != 0U ? 512U : 256U;
        const auto scrollOffset = 0x10U + background * 4U;
        const auto horizontalScroll = RawIo16(scrollOffset) & 0x1FFU;
        const auto verticalScroll = RawIo16(scrollOffset + 2U) & 0x1FFU;
        const bool eightBit = (backgroundControl & (1U << 7U)) != 0U;
        const auto blocksAcross = width / 256U;
        const auto worldY = (sourceLine + verticalScroll) % height;
        const auto tileY = worldY / 8U;
        for (std::size_t x = 0U; x < screenWidth; ++x)
        {
            const auto sourceColumn = mosaicSource(x);
            if (sourceColumn != x)
            {
                layer[x] = layer[sourceColumn];
                continue;
            }
            const auto worldX = (x + horizontalScroll) % width;
            const auto tileX = worldX / 8U;
            const auto screenBlock = (tileY / 32U) * blocksAcross + tileX / 32U;
            const auto mapOffset =
                screenBase + screenBlock * 0x800U + ((tileY & 31U) * 32U + (tileX & 31U)) * 2U;
            const auto entry = static_cast<std::uint16_t>(
                vram_[mapOffset] | (static_cast<std::uint16_t>(vram_[mapOffset + 1U]) << 8U));
            auto pixelX = worldX & 7U;
            auto pixelY = worldY & 7U;
            if ((entry & (1U << 10U)) != 0U)
            {
                pixelX = 7U - pixelX;
            }
            if ((entry & (1U << 11U)) != 0U)
            {
                pixelY = 7U - pixelY;
            }
            const auto tileNumber = static_cast<std::size_t>(entry & 0x3FFU);
            std::size_t colorIndex = 0U;
            if (eightBit)
            {
                colorIndex = vram_[characterBase + tileNumber * 64U + pixelY * 8U + pixelX];
            }
            else
            {
                const auto packed =
                    vram_[characterBase + tileNumber * 32U + pixelY * 4U + pixelX / 2U];
                const auto nibble = (pixelX & 1U) == 0U ? packed & 15U : packed >> 4U;
                // Map entry bits 12-15 select the 16-color palette bank; bits 10-11 are
                // the flip flags and bits 0-9 the tile number.
                colorIndex = nibble == 0U ? 0U : nibble + ((entry >> 12U) & 15U) * 16U;
            }
            // Palette index zero is transparent for a tile layer, exposing layers below.
            if (colorIndex != 0U)
            {
                layer[x] = paletteColor(colorIndex);
            }
        }
    }

    ObjectLine objects{};
    objects.color.fill(transparentPixel);
    objects.priority.fill(4U);
    RenderObjects(line, objects);

    // Windows choose which layers, and whether color effects, each pixel shows. WIN0 takes
    // precedence over WIN1, which takes precedence over the object window.
    std::array<std::uint8_t, screenWidth> windowMask{};
    windowMask.fill(0x3FU);
    const bool window0 = (displayControl_ & (1U << 13U)) != 0U;
    const bool window1 = (displayControl_ & (1U << 14U)) != 0U;
    const bool objectWindow = (displayControl_ & (1U << 15U)) != 0U;
    if (window0 || window1 || objectWindow)
    {
        const auto windowInside = RawIo16(0x48U);
        const auto windowOutside = RawIo16(0x4AU);
        const auto windowVertical = [this, line](std::uint32_t window)
        {
            const auto bounds = RawIo16(0x44U + window * 2U);
            return InsideWindowRange(line, bounds >> 8U, bounds & 0xFFU);
        };
        const bool window0Lines = window0 && windowVertical(0U);
        const bool window1Lines = window1 && windowVertical(1U);
        const auto window0Bounds = RawIo16(0x40U);
        const auto window1Bounds = RawIo16(0x42U);
        for (std::size_t x = 0U; x < screenWidth; ++x)
        {
            const auto column = static_cast<std::uint32_t>(x);
            auto mask = windowOutside & 0x3FU;
            if (window0Lines &&
                InsideWindowRange(column, window0Bounds >> 8U, window0Bounds & 0xFFU))
            {
                mask = windowInside & 0x3FU;
            }
            else if (window1Lines &&
                     InsideWindowRange(column, window1Bounds >> 8U, window1Bounds & 0xFFU))
            {
                mask = (windowInside >> 8U) & 0x3FU;
            }
            else if (objectWindow && objects.window[x])
            {
                mask = (windowOutside >> 8U) & 0x3FU;
            }
            windowMask[x] = static_cast<std::uint8_t>(mask);
        }
    }

    const auto blendControl = RawIo16(blendControlAddress - ioBase);
    const auto blendAlpha = RawIo16(blendAlphaAddress - ioBase);
    const auto effect = (blendControl >> 6U) & 3U;
    const auto firstTargets = blendControl & 0x3FU;
    const auto secondTargets = (blendControl >> 8U) & 0x3FU;
    const auto topWeight = std::min<std::uint32_t>(blendAlpha & 31U, 16U);
    const auto bottomWeight = std::min<std::uint32_t>((blendAlpha >> 8U) & 31U, 16U);
    const auto brightness = std::min<std::uint32_t>(RawIo16(0x54U) & 31U, 16U);
    const auto backdrop = paletteColor(0U);
    for (std::size_t x = 0U; x < screenWidth; ++x)
    {
        const auto mask = static_cast<std::uint32_t>(windowMask[x]);
        // Find the two front-most visible layers. Objects sit in front of backgrounds of the
        // same priority, and lower-numbered backgrounds in front of higher-numbered ones.
        std::array<std::uint32_t, 2> found{backdropLayer, noLayer};
        std::array<std::uint16_t, 2> foundColor{backdrop, backdrop};
        std::size_t count = 0U;
        const auto take = [&](std::uint32_t layer, std::uint16_t color)
        {
            found[count] = layer;
            foundColor[count] = color;
            ++count;
        };
        for (std::uint8_t priority = 0U; priority < 4U && count < 2U; ++priority)
        {
            if ((mask & (1U << objectLayer)) != 0U && objects.color[x] != transparentPixel &&
                objects.priority[x] == priority)
            {
                take(objectLayer, objects.color[x]);
            }
            for (std::uint32_t background = 0U; background < 4U && count < 2U; ++background)
            {
                if (layerEnabled[background] && layerPriority[background] == priority &&
                    (mask & (1U << background)) != 0U && layers[background][x] != transparentPixel)
                {
                    take(background, layers[background][x]);
                }
            }
        }
        if (count == 1U)
        {
            found[1] = backdropLayer;
            foundColor[1] = backdrop;
        }

        auto color = foundColor[0];
        const bool secondIsTarget = found[1] != noLayer && (secondTargets & (1U << found[1])) != 0U;
        // Semi-transparent objects blend with a second target whatever the effect setting.
        if (found[0] == objectLayer && objects.semiTransparent[x] && secondIsTarget)
        {
            color = BlendColors(color, foundColor[1], topWeight, bottomWeight);
        }
        else if ((mask & effectsEnableBit) != 0U && (firstTargets & (1U << found[0])) != 0U)
        {
            if (effect == 1U && secondIsTarget)
            {
                color = BlendColors(color, foundColor[1], topWeight, bottomWeight);
            }
            else if (effect == 2U)
            {
                color = BrightenColor(color, brightness);
            }
            else if (effect == 3U)
            {
                color = DarkenColor(color, brightness);
            }
        }
        row[x] = ExpandColor(color);
    }
}

void EmulatorCore::RenderObjects(std::uint32_t line, ObjectLine& objects) const
{
    constexpr std::uint32_t objectEnableBit = 1U << 12U;
    if ((displayControl_ & objectEnableBit) == 0U)
    {
        return;
    }

    constexpr std::array<std::array<std::array<unsigned, 2>, 4>, 3> objectDimensions{{
        {{{8U, 8U}, {16U, 16U}, {32U, 32U}, {64U, 64U}}},
        {{{16U, 8U}, {32U, 8U}, {32U, 16U}, {64U, 32U}}},
        {{{8U, 16U}, {8U, 32U}, {16U, 32U}, {32U, 64U}}},
    }};
    const bool oneDimensionalMapping = (displayControl_ & (1U << 6U)) != 0U;
    const bool objectWindowEnabled = (displayControl_ & (1U << 15U)) != 0U;
    const bool bitmapMode = (displayControl_ & 7U) >= 3U;
    const auto mosaic = RawIo16(mosaicOffset);
    const auto mosaicWidth = static_cast<int>((mosaic >> 8U) & 15U) + 1;
    const auto mosaicHeight = static_cast<int>((mosaic >> 12U) & 15U) + 1;

    for (std::uint32_t object = 0; object < 128U; ++object)
    {
        const auto attributeOffset = static_cast<std::size_t>(object) * 8U;
        const auto attribute0 = static_cast<std::uint16_t>(
            oam_[attributeOffset] | (static_cast<std::uint16_t>(oam_[attributeOffset + 1U]) << 8U));
        const auto attribute1 = static_cast<std::uint16_t>(
            oam_[attributeOffset + 2U] |
            (static_cast<std::uint16_t>(oam_[attributeOffset + 3U]) << 8U));
        const auto attribute2 = static_cast<std::uint16_t>(
            oam_[attributeOffset + 4U] |
            (static_cast<std::uint16_t>(oam_[attributeOffset + 5U]) << 8U));
        const auto shape = (attribute0 >> 14U) & 3U;
        const auto objectMode = (attribute0 >> 10U) & 3U;
        const bool affine = (attribute0 & (1U << 8U)) != 0U;
        const bool doubleSize = affine && (attribute0 & (1U << 9U)) != 0U;
        if (shape == 3U || objectMode == 3U || (!affine && (attribute0 & (1U << 9U)) != 0U))
        {
            // Hidden objects and the reserved shape and mode draw nothing.
            continue;
        }
        const bool windowObject = objectMode == 2U;
        if (windowObject && !objectWindowEnabled)
        {
            continue;
        }
        const auto size = (attribute1 >> 14U) & 3U;
        const auto objectWidth = objectDimensions[shape][size][0];
        const auto objectHeight = objectDimensions[shape][size][1];
        const auto destinationWidth = doubleSize ? objectWidth * 2U : objectWidth;
        const auto destinationHeight = doubleSize ? objectHeight * 2U : objectHeight;
        auto originX = static_cast<int>(attribute1 & 0x01FFU);
        auto originY = static_cast<int>(attribute0 & 0x00FFU);
        if (originX >= 256)
        {
            originX -= 512;
        }
        if (originY >= 160)
        {
            originY -= 256;
        }

        // Only the object row that intersects this scanline is drawn.
        const auto lineOffset = static_cast<int>(line) - originY;
        if (lineOffset < 0 || lineOffset >= static_cast<int>(destinationHeight))
        {
            continue;
        }
        const bool mosaicEnabled = (attribute0 & (1U << 12U)) != 0U;
        const bool eightBit = (attribute0 & (1U << 13U)) != 0U;
        const bool horizontalFlip = (attribute1 & (1U << 12U)) != 0U;
        const bool verticalFlip = (attribute1 & (1U << 13U)) != 0U;
        auto tileNumber = static_cast<std::size_t>(attribute2 & 0x03FFU);
        if (eightBit)
        {
            // An 8-bit OBJ tile occupies an even pair of 32-byte tile units.
            tileNumber &= ~std::size_t{1U};
        }
        const auto priority = static_cast<std::uint8_t>((attribute2 >> 10U) & 3U);
        const auto paletteBank = static_cast<std::size_t>((attribute2 >> 12U) & 15U);
        const auto bytesPerTile = eightBit ? 64U : 32U;
        std::array<std::int32_t, 4> affineMatrix{0x100, 0, 0, 0x100};
        if (affine)
        {
            const auto matrixIndex = (attribute1 >> 9U) & 31U;
            const auto matrixBase = static_cast<std::size_t>(matrixIndex) * 32U + 6U;
            for (std::size_t parameter = 0; parameter < affineMatrix.size(); ++parameter)
            {
                const auto offset = matrixBase + parameter * 8U;
                affineMatrix[parameter] = static_cast<std::int16_t>(
                    oam_[offset] | (static_cast<std::uint16_t>(oam_[offset + 1U]) << 8U));
            }
        }

        // Mosaic objects repeat the first row and column of each screen-aligned block.
        const auto localY = static_cast<unsigned>(
            mosaicEnabled ? std::max(lineOffset - static_cast<int>(line) % mosaicHeight, 0)
                          : lineOffset);
        for (unsigned column = 0; column < destinationWidth; ++column)
        {
            const auto screenX = originX + static_cast<int>(column);
            if (screenX < 0 || screenX >= static_cast<int>(screenWidth))
            {
                continue;
            }
            const auto index = static_cast<std::size_t>(screenX);
            // Lower priority numbers win; among equal priorities the lower OAM index, drawn
            // first, stays in front.
            if (!windowObject && objects.color[index] != transparentPixel &&
                priority >= objects.priority[index])
            {
                continue;
            }
            const auto localX = static_cast<unsigned>(
                mosaicEnabled ? std::max(static_cast<int>(column) - screenX % mosaicWidth, 0)
                              : static_cast<int>(column));
            auto sourceX = horizontalFlip ? objectWidth - 1U - localX : localX;
            auto sourceY = verticalFlip ? objectHeight - 1U - localY : localY;
            if (affine)
            {
                const auto centeredX = static_cast<std::int32_t>(localX) -
                                       static_cast<std::int32_t>(destinationWidth / 2U);
                const auto centeredY = static_cast<std::int32_t>(localY) -
                                       static_cast<std::int32_t>(destinationHeight / 2U);
                const auto transformedX = affineMatrix[0] * centeredX + affineMatrix[1] * centeredY;
                const auto transformedY = affineMatrix[2] * centeredX + affineMatrix[3] * centeredY;
                const auto sourceCenterX = static_cast<std::int32_t>(objectWidth / 2U);
                const auto sourceCenterY = static_cast<std::int32_t>(objectHeight / 2U);
                const auto affineX = transformedX / 0x100 + sourceCenterX;
                const auto affineY = transformedY / 0x100 + sourceCenterY;
                if (affineX < 0 || affineY < 0 ||
                    affineX >= static_cast<std::int32_t>(objectWidth) ||
                    affineY >= static_cast<std::int32_t>(objectHeight))
                {
                    continue;
                }
                sourceX = static_cast<unsigned>(affineX);
                sourceY = static_cast<unsigned>(affineY);
            }
            const auto tileX = sourceX / 8U;
            const auto tileY = sourceY / 8U;
            const auto tileOffset =
                oneDimensionalMapping
                    ? tileNumber * 32U + tileY * (objectWidth / 8U) * bytesPerTile +
                          tileX * bytesPerTile
                    : (tileNumber / 32U + tileY) * 1024U +
                          ((tileNumber + tileX * (eightBit ? 2U : 1U)) % 32U) * 32U;
            const auto pixelOffset = tileOffset + (sourceY & 7U) * (eightBit ? 8U : 4U) +
                                     (eightBit ? sourceX & 7U : (sourceX & 7U) / 2U);
            const auto vramOffset = 0x10000U + pixelOffset;
            // Bitmap modes reserve OBJ character units 0-511 for the bitmap itself.
            if (vramOffset >= 0x18000U || (bitmapMode && vramOffset < 0x14000U))
            {
                continue;
            }
            const auto packed = vram_[vramOffset];
            const auto colorIndex = static_cast<std::uint8_t>(
                eightBit ? packed : ((sourceX & 1U) == 0U ? packed & 15U : packed >> 4U));
            if (colorIndex == 0U)
            {
                continue;
            }
            if (windowObject)
            {
                // Object-window sprites shape the window and are never drawn themselves.
                objects.window[index] = true;
                continue;
            }
            const auto paletteIndex =
                eightBit ? 256U + colorIndex : 256U + paletteBank * 16U + colorIndex;
            const auto paletteOffset = paletteIndex * 2U;
            objects.color[index] = static_cast<std::uint16_t>(
                (static_cast<std::uint32_t>(palette_[paletteOffset]) |
                 (static_cast<std::uint32_t>(palette_[paletteOffset + 1U]) << 8U)) &
                0x7FFFU);
            objects.priority[index] = priority;
            objects.semiTransparent[index] = objectMode == 1U;
        }
    }
}

void EmulatorCore::SetKeys(std::uint32_t keys)
{
    const auto pressedKeys = static_cast<std::uint16_t>(keys & 0x03FFU);
    const auto currentPressedKeys = static_cast<std::uint16_t>(~keyInput_) & 0x03FFU;
    // OS key-repeat events must not retrigger a keypad transition already in effect.
    if (pressedKeys == currentPressedKeys)
    {
        return;
    }

    const auto previousKeysPressed = static_cast<std::uint16_t>(~keyInput_) & 0x03FFU;
    keyInput_ = static_cast<std::uint16_t>(~pressedKeys) & 0x03FFU;
    if (!loaded_)
    {
        return;
    }

    const auto keyControl = Read16(keypadAddress + 2U);
    if ((keyControl & keypadIrqEnableBit) == 0U)
    {
        return;
    }
    const auto keyMask = keyControl & 0x03FFU;
    const auto keysPressed = static_cast<std::uint16_t>(~keyInput_) & 0x03FFU;
    const bool conditionMet = (keyControl & keypadIrqConditionBit) != 0U
                                  ? (keysPressed & keyMask) == keyMask
                                  : (keysPressed & keyMask) != 0U;
    const bool keyWasPressed = (keyControl & keypadIrqConditionBit) != 0U
                                   ? (previousKeysPressed & keyMask) == keyMask
                                   : (previousKeysPressed & keyMask) != 0U;
    if (conditionMet && !keyWasPressed)
    {
        const auto interruptFlags =
            static_cast<std::uint16_t>(Read16(interruptFlagAddress) | keypadInterruptBit);
        io_[interruptFlagAddress - ioBase] = static_cast<std::uint8_t>(interruptFlags);
        io_[interruptFlagAddress + 1U - ioBase] = static_cast<std::uint8_t>(interruptFlags >> 8U);
    }
}

const memory::Vector<std::uint32_t>& EmulatorCore::Pixels() const
{
    return pixels_;
}

const memory::Vector<std::int16_t>& EmulatorCore::AudioSamples() const
{
    return audioSamples_;
}

unsigned EmulatorCore::Width() const
{
    return screenWidth;
}

unsigned EmulatorCore::Height() const
{
    return screenHeight;
}

EmulatorCoreDiagnostics EmulatorCore::Diagnostics() const
{
    const auto countNonZero = [](const auto& bytes)
    {
        return static_cast<std::size_t>(std::count_if(
            bytes.begin(), bytes.end(), [](std::uint8_t value) { return value != 0U; }));
    };
    auto bitmapOffset = std::size_t{0U};
    auto bitmapSize = std::size_t{0U};
    if ((displayControl_ & 7U) == 3U)
    {
        bitmapSize = screenWidth * screenHeight * 2U;
    }
    else if ((displayControl_ & 7U) == 4U)
    {
        bitmapOffset = (displayControl_ & (1U << 4U)) != 0U ? 0xA000U : 0U;
        bitmapSize = screenWidth * screenHeight;
    }
    else if ((displayControl_ & 7U) == 5U)
    {
        bitmapOffset = (displayControl_ & (1U << 4U)) != 0U ? 0xA000U : 0U;
        bitmapSize = 160U * 128U * 2U;
    }
    auto nonZeroBitmapBytes = std::size_t{0U};
    if (bitmapSize != 0U && vram_.size() >= bitmapOffset + bitmapSize)
    {
        nonZeroBitmapBytes = static_cast<std::size_t>(
            std::count_if(vram_.begin() + static_cast<std::ptrdiff_t>(bitmapOffset),
                          vram_.begin() + static_cast<std::ptrdiff_t>(bitmapOffset + bitmapSize),
                          [](std::uint8_t value) { return value != 0U; }));
    }
    return {registers_[15],
            cpsr_,
            displayControl_,
            static_cast<std::uint16_t>(loaded_ ? Read16(interruptEnableAddress) : 0U),
            static_cast<std::uint16_t>(loaded_ ? Read16(interruptFlagAddress) : 0U),
            static_cast<std::uint16_t>(loaded_ ? Read16(interruptMasterEnableAddress) : 0U),
            static_cast<std::uint16_t>(loaded_ ? Read16(keypadAddress) : 0x03FFU),
            static_cast<std::uint16_t>(loaded_ ? Read16(keypadAddress + 2U) : 0U),
            static_cast<std::uint16_t>(intrWaitActive_ ? intrWaitMask_
                                       : halted_       ? interruptRequestMask
                                                       : 0U),
            static_cast<std::uint16_t>(loaded_ ? Read16(biosInterruptCheckFlagAddress) : 0U),
            halted_ && !intrWaitActive_,
            countNonZero(vram_),
            nonZeroBitmapBytes,
            countNonZero(palette_),
            {registers_[0], registers_[1], registers_[2], registers_[3], registers_[4]},
            instructionsExecuted_,
            unimplementedInstructionAddress_,
            unimplementedInstruction_,
            unsupportedSoftwareInterruptAddress_,
            unsupportedSoftwareInterruptNumber_,
            halted_ && intrWaitActive_ && (intrWaitMask_ & vblankInterruptBit) != 0U,
            halted_,
            loggedUnimplementedInstruction_,
            loggedUnsupportedSoftwareInterrupt_};
}
} // namespace gba
