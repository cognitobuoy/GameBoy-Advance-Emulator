#include "EmulatorCore.hpp"

#include "Logger.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>

namespace gba
{
namespace
{
constexpr std::uint32_t cyclesPerFrame = 280896U;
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
constexpr std::uint32_t processorModeIrq = 0x12U;
constexpr std::uint32_t interruptDisableBit = 1U << 7U;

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
constexpr std::uint32_t userInterruptHandlerAddress = 0x03007FFCU;
constexpr std::uint32_t biosInterruptCheckFlagAddress = 0x03007FF8U;
constexpr std::uint32_t blendControlAddress = ioBase + 0x50U;
constexpr std::uint32_t blendAlphaAddress = ioBase + 0x52U;
constexpr std::uint32_t keypadAddress = 0x04000130U;
constexpr std::uint16_t vblankInterruptBit = 1U;
constexpr std::uint16_t hblankInterruptBit = 1U << 1U;
constexpr std::uint16_t vcountInterruptBit = 1U << 2U;
constexpr std::uint16_t keypadInterruptBit = 1U << 12U;
constexpr std::uint16_t dmaInterruptMask = (1U << 8U) | (1U << 9U) | (1U << 10U) | (1U << 11U);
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
constexpr std::uint16_t timerInterruptMask = (1U << 3U) | (1U << 4U) | (1U << 5U) | (1U << 6U);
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
constexpr std::uint32_t soundSampleClock = 16777216U;
constexpr std::uint32_t directSoundSampleRate = 32768U;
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
constexpr std::uint32_t softwareInterruptRegisterRamReset = 0x01U;
constexpr std::uint32_t softwareInterruptHalt = 0x02U;
constexpr std::uint32_t softwareInterruptDiv = 0x06U;
constexpr std::uint32_t softwareInterruptDivArm = 0x07U;
constexpr std::uint32_t softwareInterruptSqrt = 0x08U;
constexpr std::uint32_t softwareInterruptLz77Wram = 0x11U;
constexpr std::uint32_t softwareInterruptLz77Vram = 0x12U;
constexpr std::uint32_t softwareInterruptBitUnpack = 0x10U;
constexpr std::uint32_t softwareInterruptRunLengthWram = 0x14U;
constexpr std::uint32_t softwareInterruptRunLengthVram = 0x15U;
constexpr std::uint32_t softwareInterruptIntrWait = 0x04U;
constexpr std::uint32_t softwareInterruptVBlankIntrWait = 0x05U;
constexpr std::uint32_t softwareInterruptCpuSet = 0x0BU;
constexpr std::uint32_t softwareInterruptCpuFastSet = 0x0CU;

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

[[nodiscard]] std::uint32_t ExpandColor(std::uint16_t color)
{
    const auto red = static_cast<std::uint32_t>(color & 31U);
    const auto green = static_cast<std::uint32_t>((color >> 5U) & 31U);
    const auto blue = static_cast<std::uint32_t>((color >> 10U) & 31U);
    return ((red << 3U | red >> 2U) << 16U) | ((green << 3U | green >> 2U) << 8U) |
           (blue << 3U | blue >> 2U) | 0xFF000000U;
}
} // namespace

EmulatorCore::~EmulatorCore()
{
    [[maybe_unused]] const bool unloaded = Unload();
}

bool EmulatorCore::Load(std::string_view path, std::string_view saveDirectory)
{
    if (!Unload())
    {
        return false;
    }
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
    std::error_code fileSizeError;
    const auto existingSaveSize = std::filesystem::file_size(saveFilePath, fileSizeError);
    if (!fileSizeError)
    {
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
    }
    const auto saveSize = saveType_ == saveTypeSram       ? 32U * 1024U
                          : saveType_ == saveTypeFlash64  ? 64U * 1024U
                          : saveType_ == saveTypeFlash128 ? 128U * 1024U
                          : saveType_ == saveTypeEeprom
                              ? eepromAddressBits_ == 6U ? 512U : 8U * 1024U
                              : 0U;
    saveData_.assign(saveSize, 0xFFU);
    if (saveSize != 0U)
    {
        std::ifstream saveFile(savePath_, std::ios::binary | std::ios::ate);
        if (saveFile)
        {
            const auto saveLength = saveFile.tellg();
            if (saveLength > 0)
            {
                const auto copyLength =
                    std::min<std::size_t>(saveData_.size(), static_cast<std::size_t>(saveLength));
                saveFile.seekg(0);
                [[maybe_unused]] const bool saveRead =
                    saveFile
                        .read(reinterpret_cast<char*>(saveData_.data()),
                              static_cast<std::streamsize>(copyLength))
                        .good();
            }
        }
    }
    eepromCommand_.clear();
    eepromReadBits_.clear();
    eepromReadPosition_ = 0U;
    std::fill(soundPhase_.begin(), soundPhase_.end(), 0.0);
    std::fill(soundFifoRead_.begin(), soundFifoRead_.end(), 0U);
    std::fill(soundFifoWrite_.begin(), soundFifoWrite_.end(), 0U);
    std::fill(soundFifoCount_.begin(), soundFifoCount_.end(), 0U);
    std::fill(directSoundPhase_.begin(), directSoundPhase_.end(), 0.0);
    directSoundSample_.fill(0);
    timerCounter_.fill(0U);
    timerPrescalerPhase_.fill(0U);
    soundChannelEnabled_.fill(false);
    noiseLfsr_ = 0x7FFFU;
    audioSampleRemainder_ = 0U;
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
    pixels_.assign(static_cast<std::size_t>(screenWidth) * screenHeight, 0xFF000000U);
    std::fill(std::begin(registers_), std::end(registers_), 0U);
    registers_[13] = internalWorkRamBase + internalWorkRamSize - 0x100U;
    userStackPointer_ = registers_[13];
    userLinkRegister_ = 0U;
    irqStackPointer_ = internalWorkRamBase + internalWorkRamSize - 0x60U;
    irqLinkRegister_ = 0U;
    spsrIrq_ = 0U;
    registers_[15] = cartridgeBase;
    cpsr_ = 0x1FU;
    displayControl_ = 0;
    keyInput_ = 0x03FF;
    waitingInterruptMask_ = 0U;
    videoCycles_ = 0U;
    waitingForFrame_ = false;
    waitingForInterrupt_ = false;
    waitingRequiresEnabledInterrupt_ = false;
    runningInterruptHandler_ = false;
    loggedUnimplementedInstruction_ = false;
    instructionsExecuted_ = 0U;
    unimplementedInstructionAddress_ = 0U;
    unimplementedInstruction_ = 0U;
    unsupportedSoftwareInterruptAddress_ = 0U;
    unsupportedSoftwareInterruptNumber_ = 0U;
    loggedUnsupportedSoftwareInterrupt_ = false;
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
    soundPhase_.fill(0.0);
    soundFifoRead_.fill(0U);
    soundFifoWrite_.fill(0U);
    soundFifoCount_.fill(0U);
    directSoundPhase_.fill(0.0);
    directSoundSample_.fill(0);
    timerCounter_.fill(0U);
    timerPrescalerPhase_.fill(0U);
    soundChannelEnabled_.fill(false);
    waitingInterruptMask_ = 0U;
    waitingForInterrupt_ = false;
    waitingRequiresEnabledInterrupt_ = false;
    noiseLfsr_ = 0x7FFFU;
    audioSampleRemainder_ = 0U;
    std::fill(std::begin(registers_), std::end(registers_), 0U);
    userStackPointer_ = 0U;
    userLinkRegister_ = 0U;
    irqStackPointer_ = 0U;
    irqLinkRegister_ = 0U;
    spsrIrq_ = 0U;
    displayControl_ = 0U;
    keyInput_ = 0x03FFU;
    videoCycles_ = 0U;
    cpsr_ = 0x1FU;
    waitingForFrame_ = false;
    runningInterruptHandler_ = false;
    loggedUnimplementedInstruction_ = false;
    instructionsExecuted_ = 0U;
    unimplementedInstructionAddress_ = 0U;
    unimplementedInstruction_ = 0U;
    unsupportedSoftwareInterruptAddress_ = 0U;
    unsupportedSoftwareInterruptNumber_ = 0U;
    loggedUnsupportedSoftwareInterrupt_ = false;
    loaded_ = false;
    return true;
}

void EmulatorCore::FlushSave()
{
    if (!saveDirty_ || savePath_.empty())
    {
        return;
    }
    const std::filesystem::path saveFilePath(savePath_);
    std::error_code directoryError;
    if (saveFilePath.has_parent_path())
    {
        std::filesystem::create_directories(saveFilePath.parent_path(), directoryError);
    }
    if (directoryError)
    {
        GBA_LOG_WARNING("Could not create cartridge save directory: %s",
                        saveFilePath.parent_path().string().c_str());
        return;
    }
    std::ofstream saveFile(savePath_, std::ios::binary | std::ios::trunc);
    if (saveFile)
    {
        saveFile.write(reinterpret_cast<const char*>(saveData_.data()),
                       static_cast<std::streamsize>(saveData_.size()));
        if (saveFile)
        {
            saveDirty_ = false;
            return;
        }
    }
    GBA_LOG_WARNING("Could not persist cartridge save: %s", savePath_.c_str());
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
        return io_[(address - ioBase) & (ioSize - 1U)];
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
    if ((address >> 24U) == 0x0DU && saveType_ == saveTypeEeprom)
    {
        return ReadEepromBit();
    }
    const auto alignedAddress = address & ~1U;
    return static_cast<std::uint16_t>(
        Read8(alignedAddress) | (static_cast<std::uint16_t>(Read8(alignedAddress + 1U)) << 8U));
}

std::uint32_t EmulatorCore::Read32(std::uint32_t address) const
{
    const auto alignedAddress = address & ~3U;
    return static_cast<std::uint32_t>(Read16(alignedAddress)) |
           (static_cast<std::uint32_t>(Read16(alignedAddress + 2U)) << 16U);
}

std::uint32_t EmulatorCore::ReadCpuWord(std::uint32_t address) const
{
    // ARM7TDMI aligns LDR/SWP reads, then rotates the word by the discarded address bits.
    return std::rotr(Read32(address), static_cast<int>((address & 3U) * 8U));
}

std::uint16_t EmulatorCore::ReadCpuHalfword(std::uint32_t address) const
{
    // ARM7TDMI LDRH discards address bit zero and rotates an odd read by eight bits.
    const auto value = Read16(address & ~1U);
    return (address & 1U) == 0U ? value : static_cast<std::uint16_t>((value >> 8U) | (value << 8U));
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
        if ((ioOffset >= soundFifoAOffset && ioOffset < soundFifoAOffset + 4U) ||
            (ioOffset >= soundFifoBOffset && ioOffset < soundFifoBOffset + 4U))
        {
            const auto fifo = ioOffset >= soundFifoBOffset ? 1U : 0U;
            if (soundFifoCount_[fifo] < soundFifo_[fifo].size())
            {
                soundFifo_[fifo][soundFifoWrite_[fifo]] = std::bit_cast<std::int8_t>(value);
                soundFifoWrite_[fifo] = (soundFifoWrite_[fifo] + 1U) % soundFifo_[fifo].size();
                ++soundFifoCount_[fifo];
            }
        }
        else if (ioOffset == soundControlMasterOffset)
        {
            const bool masterEnabled = (value & 0x80U) != 0U;
            io_[ioOffset] = static_cast<std::uint8_t>((value & 0x80U) |
                                                      (masterEnabled ? io_[ioOffset] & 0x0FU : 0U));
            if (!masterEnabled)
            {
                soundChannelEnabled_.fill(false);
                std::fill(soundFifoCount_.begin(), soundFifoCount_.end(), 0U);
            }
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
        else
        {
            io_[ioOffset] = value;
            if ((ioOffset == 0x065U || ioOffset == 0x06DU || ioOffset == 0x075U ||
                 ioOffset == 0x07DU) &&
                (value & 0x80U) != 0U && (io_[soundControlMasterOffset] & 0x80U) != 0U)
            {
                const auto channel = ioOffset == 0x065U   ? 0U
                                     : ioOffset == 0x06DU ? 1U
                                     : ioOffset == 0x075U ? 2U
                                                          : 3U;
                soundChannelEnabled_[channel] = true;
                io_[soundControlMasterOffset] |= static_cast<std::uint8_t>(1U << channel);
                if (channel == 3U)
                {
                    noiseLfsr_ = 0x7FFFU;
                }
                io_[ioOffset] &= 0x7FU;
            }
            if (ioOffset == soundControlHighOffset + 1U)
            {
                if ((value & (1U << 3U)) != 0U)
                {
                    soundFifoRead_[0] = 0U;
                    soundFifoWrite_[0] = 0U;
                    soundFifoCount_[0] = 0U;
                }
                if ((value & (1U << 7U)) != 0U)
                {
                    soundFifoRead_[1] = 0U;
                    soundFifoWrite_[1] = 0U;
                    soundFifoCount_[1] = 0U;
                }
                io_[ioOffset] &= static_cast<std::uint8_t>(~((1U << 3U) | (1U << 7U)));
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
        if (address >= dmaRegisterBase && address < dmaRegisterBase + 4U * dmaChannelStride)
        {
            const auto channelOffset = (address - dmaRegisterBase) % dmaChannelStride;
            if (channelOffset == dmaControlOffset + 1U)
            {
                TriggerDma((address - dmaRegisterBase) / dmaChannelStride);
            }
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
    if ((address >> 24U) == 0x0DU && saveType_ == saveTypeEeprom)
    {
        WriteEepromBit(value);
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
                    saveDirty_ = true;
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
                saveDirty_ = true;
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
            saveDirty_ = true;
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
        saveDirty_ = true;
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
            saveDirty_ = true;
        }
        else if (value == 0x30U)
        {
            const auto sectorBase =
                (static_cast<std::size_t>(flashBank_) * 0x10000U + offset) & ~std::size_t{0x0FFFU};
            const auto sectorEnd = std::min(sectorBase + 0x1000U, saveData_.size());
            std::fill(saveData_.begin() + static_cast<std::ptrdiff_t>(sectorBase),
                      saveData_.begin() + static_cast<std::ptrdiff_t>(sectorEnd), 0xFFU);
            saveDirty_ = true;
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
    const auto addressLength = 2U + eepromAddressBits_;
    const bool writeCommand = eepromCommand_[1] == 0U;
    const auto expectedLength = addressLength + (writeCommand ? 64U : 0U) + 1U;
    if (eepromCommand_.size() < expectedLength)
    {
        return;
    }
    if (eepromCommand_[expectedLength - 1U] != 0U)
    {
        eepromCommand_.clear();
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
        saveDirty_ = true;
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
    AdvanceVideoClock();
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
        HandleSoftwareInterrupt(instruction & 0x00FFFFFFU);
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
        registers_[destination] =
            savedStatus ? ((cpsr_ & processorModeMask) == processorModeIrq ? spsrIrq_ : 0U) : cpsr_;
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
            if ((cpsr_ & processorModeMask) == processorModeIrq)
            {
                spsrIrq_ = (spsrIrq_ & ~writeMask) | (source & writeMask);
            }
        }
        else
        {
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
        if ((instruction & (1U << 21U)) != 0U)
        {
            result += registers_[accumulator];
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
        const auto base = registers_[baseRegister];
        const auto adjusted = (instruction & (1U << 23U)) != 0U ? base + offset : base - offset;
        const auto transferAddress = (instruction & (1U << 24U)) != 0U ? adjusted : base;
        if (load)
        {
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
        if ((instruction & (1U << 21U)) != 0U || (instruction & (1U << 24U)) == 0U)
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
        if ((instruction & (1U << 20U)) != 0U)
        {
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
        if ((instruction & (1U << 21U)) != 0U || (instruction & (1U << 24U)) == 0U)
        {
            registers_[rn] = adjusted;
        }
        return;
    }
    // Block transfers move a selected register list through consecutive memory addresses.
    if ((instruction & armBlockTransferMask) == armBlockTransferPattern)
    {
        const auto baseRegister = (instruction >> 16U) & 15U;
        const auto registerList = instruction & 0xFFFFU;
        const auto count = static_cast<std::uint32_t>(std::popcount(registerList));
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
                // IRQ mode has a separate user SP/LR bank; ^ transfers access that bank.
                if (userBankTransfer && (cpsr_ & processorModeMask) == processorModeIrq &&
                    registerIndex == 13U)
                {
                    userStackPointer_ = value;
                }
                else if (userBankTransfer && (cpsr_ & processorModeMask) == processorModeIrq &&
                         registerIndex == 14U)
                {
                    userLinkRegister_ = value;
                }
                else if (registerIndex != 15U)
                {
                    registers_[registerIndex] = value;
                }
            }
            else
            {
                const auto value =
                    userBankTransfer && (cpsr_ & processorModeMask) == processorModeIrq &&
                            registerIndex == 13U
                        ? userStackPointer_
                    : userBankTransfer && (cpsr_ & processorModeMask) == processorModeIrq &&
                            registerIndex == 14U
                        ? userLinkRegister_
                        : registers_[registerIndex] + (registerIndex == 15U ? 8U : 0U);
                Write32(transferAddress, value);
            }
            transferAddress += 4U;
        }
        if (writeBack)
        {
            registers_[baseRegister] = up ? base + count * 4U : base - count * 4U;
        }
        if (exceptionReturn && (cpsr_ & processorModeMask) == processorModeIrq)
        {
            // LDM^ including PC restores the interrupted CPSR from the IRQ SPSR.
            SwitchProcessorMode(spsrIrq_);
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
        const auto registerValue = registers_[rm] + (rm == 15U ? 4U : 0U);
        const bool shiftByRegister = (instruction & (1U << 4U)) != 0U;
        const auto shiftAmount = shiftByRegister ? registers_[(instruction >> 8U) & 15U] & 0xFFU
                                                 : (instruction >> 7U) & 31U;
        shiftedOperand = ShiftOperand(registerValue, (instruction >> 5U) & 3U, shiftAmount,
                                      shiftByRegister, oldCarry);
    }
    const auto operand = shiftedOperand.value;
    const auto left = registers_[rn] + (rn == 15U ? 4U : 0U);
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
    if (writeResult && rd == 15U && setFlags && (cpsr_ & processorModeMask) == processorModeIrq)
    {
        SwitchProcessorMode(spsrIrq_);
        registers_[15] = result & (IsThumb(cpsr_) ? ~1U : ~3U);
        return;
    }
    if (writeResult)
    {
        registers_[rd] = rd == 15U ? result & ~3U : result;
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
    AdvanceVideoClock();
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
        if (operation == 0U)
        {
            registers_[destination] += sourceValue;
        }
        else if (operation == 1U)
        {
            const auto result = registers_[destination] - sourceValue;
            cpsr_ = SetSubFlags(cpsr_, registers_[destination], sourceValue, false, result);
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
                operation == thumbArithmeticShiftRight)
            {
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
                        carry = (destination & 0x80000000U) != 0U;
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
        if (load)
        {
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
        if (load)
        {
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
        if (load)
        {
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

void EmulatorCore::HandleSoftwareInterrupt(std::uint32_t number)
{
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
    }
    else if (number == softwareInterruptHalt)
    {
        waitingInterruptMask_ = 0xFFFFU;
        waitingRequiresEnabledInterrupt_ = true;
        waitingForInterrupt_ = true;
        waitingForFrame_ = true;
    }
    else if (number == softwareInterruptIntrWait || number == softwareInterruptVBlankIntrWait)
    {
        const auto interruptMask = number == softwareInterruptVBlankIntrWait ? 1U : registers_[1];
        waitingInterruptMask_ = static_cast<std::uint16_t>(interruptMask);
        waitingRequiresEnabledInterrupt_ = false;
        io_[interruptMasterEnableAddress - ioBase] = 1U;
        io_[interruptMasterEnableAddress + 1U - ioBase] = 0U;
        if (number == softwareInterruptVBlankIntrWait || registers_[0] != 0U)
        {
            const auto interruptFlags =
                static_cast<std::uint16_t>(Read16(interruptFlagAddress) & ~interruptMask);
            io_[interruptFlagAddress - ioBase] = static_cast<std::uint8_t>(interruptFlags);
            io_[interruptFlagAddress + 1U - ioBase] =
                static_cast<std::uint8_t>(interruptFlags >> 8U);
            Write16(
                biosInterruptCheckFlagAddress,
                static_cast<std::uint16_t>(Read16(biosInterruptCheckFlagAddress) & ~interruptMask));
        }
        const auto pendingInterrupts =
            Read16(interruptFlagAddress) &
            (waitingRequiresEnabledInterrupt_ ? Read16(interruptEnableAddress) : 0xFFFFU);
        const auto biosPending = Read16(biosInterruptCheckFlagAddress) & interruptMask;
        waitingForInterrupt_ = ((pendingInterrupts | biosPending) & interruptMask) == 0U;
        if (!waitingForInterrupt_)
        {
            Write16(
                biosInterruptCheckFlagAddress,
                static_cast<std::uint16_t>(Read16(biosInterruptCheckFlagAddress) & ~interruptMask));
        }
        waitingForFrame_ = waitingForInterrupt_;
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
    else if (number == softwareInterruptRegisterRamReset)
    {
        const auto flags = registers_[0];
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
    const auto channelBase = dmaRegisterBase + channel * dmaChannelStride;
    const auto control = Read16(channelBase + dmaControlOffset);
    constexpr std::uint16_t enableBit = 1U << 15U;
    constexpr std::uint16_t transfer32Bit = 1U << 10U;
    constexpr std::uint16_t destinationControlMask = 3U << 5U;
    constexpr std::uint16_t sourceControlMask = 3U << 7U;
    constexpr std::uint16_t startTimingMask = 3U << 12U;
    constexpr std::uint16_t repeatBit = 1U << 9U;
    const auto destination = Read32(channelBase + 4U);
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

    auto source = Read32(channelBase);
    auto transferDestination = destination;
    const auto countMask = channel == 3U ? 0xFFFFU : 0x3FFFU;
    auto count = static_cast<std::uint32_t>(Read16(channelBase + 8U)) & countMask;
    if (count == 0U)
    {
        count = channel == 3U ? 0x10000U : 0x4000U;
    }
    const bool eepromWriteTransfer =
        (destination >> 24U) == 0x0DU && (saveType_ == saveTypeEeprom || saveTypeInferred_);
    const bool eepromReadTransfer = (source >> 24U) == 0x0DU && saveTypeInferred_ &&
                                    (count == 9U || count == 17U || count == 68U || count == 73U ||
                                     count == 81U || count == 82U);
    if (saveTypeInferred_ && (eepromWriteTransfer || eepromReadTransfer))
    {
        saveType_ = saveTypeEeprom;
        saveTypeInferred_ = false;
    }
    if (saveType_ == saveTypeEeprom && (destination >> 24U) == 0x0DU)
    {
        eepromAddressBits_ =
            count == 17U || count == 18U || count == 81U || count == 82U ? 14U : 6U;
        eepromCommand_.clear();
    }
    if (saveType_ == saveTypeEeprom && ((destination >> 24U) == 0x0DU || (source >> 24U) == 0x0DU))
    {
        const auto eepromSize = eepromAddressBits_ == 6U ? 512U : 8U * 1024U;
        if (saveData_.size() != eepromSize)
        {
            saveData_.resize(eepromSize, 0xFFU);
        }
    }
    if (saveType_ == saveTypeEeprom && (source >> 24U) == 0x0DU)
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

    if (destinationControl == 3U)
    {
        transferDestination = Read32(channelBase + 4U);
    }
    Write32(channelBase, source);
    Write32(channelBase + 4U, transferDestination);
    const bool repeatingTimedDma = (control & repeatBit) != 0U && timing != 0U;
    if (repeatingTimedDma)
    {
        io_[channelBase + dmaControlOffset - ioBase] = static_cast<std::uint8_t>(control & 0xFFU);
        io_[channelBase + dmaControlOffset + 1U - ioBase] =
            static_cast<std::uint8_t>(control >> 8U);
    }
    else
    {
        Write16(channelBase + dmaControlOffset, static_cast<std::uint16_t>(control & ~enableBit));
    }
}

void EmulatorCore::RunFrame()
{
    RunInstructions(cyclesPerFrame);
    if (loaded_)
    {
        Render();
        MixAudioFrame();
        FlushSave();
    }
}

void EmulatorCore::MixAudioFrame()
{
    constexpr std::uint16_t soundMasterEnable = 1U << 7U;
    constexpr std::uint16_t soundChannelStatusMask = 0x000FU;
    constexpr std::array<double, 4U> dutyRatios{0.125, 0.25, 0.5, 0.75};
    audioSampleRemainder_ += static_cast<std::uint64_t>(cyclesPerFrame) * audioSampleRate;
    const auto sampleCount = static_cast<std::size_t>(audioSampleRemainder_ / soundSampleClock);
    audioSampleRemainder_ %= soundSampleClock;
    audioSamples_.assign(sampleCount * 2U, 0);

    const auto soundControlMaster = static_cast<std::uint16_t>(
        io_[soundControlMasterOffset] |
        (static_cast<std::uint16_t>(io_[soundControlMasterOffset + 1U]) << 8U));
    if ((soundControlMaster & soundMasterEnable) == 0U)
    {
        soundChannelEnabled_.fill(false);
        directSoundPhase_.fill(0.0);
        directSoundSample_.fill(0);
        io_[soundControlMasterOffset] &= static_cast<std::uint8_t>(~soundChannelStatusMask);
        return;
    }

    const auto soundControl = static_cast<std::uint16_t>(
        io_[soundControlLowOffset] |
        (static_cast<std::uint16_t>(io_[soundControlLowOffset + 1U]) << 8U));
    const auto directSoundControl = static_cast<std::uint16_t>(
        io_[soundControlHighOffset] |
        (static_cast<std::uint16_t>(io_[soundControlHighOffset + 1U]) << 8U));
    const auto timerSampleRate = [this](std::size_t timer)
    {
        constexpr std::array<std::uint32_t, 4U> prescalers{1U, 64U, 256U, 1024U};
        const auto timerOffset = 0x100U + static_cast<std::uint32_t>(timer) * timerRegisterStride;
        const auto reload = static_cast<std::uint16_t>(
            io_[timerOffset] | (static_cast<std::uint16_t>(io_[timerOffset + 1U]) << 8U));
        const auto control = static_cast<std::uint16_t>(
            io_[timerOffset + 2U] | (static_cast<std::uint16_t>(io_[timerOffset + 3U]) << 8U));
        if ((control & (1U << 7U)) == 0U)
        {
            return 0.0;
        }
        const auto period = 0x10000U - static_cast<std::uint32_t>(reload);
        const auto prescaler = prescalers[control & 3U];
        return static_cast<double>(soundSampleClock) / static_cast<double>(period * prescaler);
    };
    std::array<double, 2U> directSoundRates{};
    for (std::size_t fifo = 0U; fifo < directSoundRates.size(); ++fifo)
    {
        const auto timer = (directSoundControl & (1U << (fifo == 0U ? 10U : 14U))) != 0U ? 1U : 0U;
        directSoundRates[fifo] = timerSampleRate(timer);
        if (directSoundRates[fifo] == 0.0)
        {
            directSoundRates[fifo] = directSoundSampleRate;
        }
    }
    const auto squareSample = [this, &dutyRatios](std::size_t channel, std::size_t dutyOffset,
                                                  std::size_t envelopeOffset,
                                                  std::size_t frequencyOffset)
    {
        if (!soundChannelEnabled_[channel])
        {
            return 0.0;
        }
        const auto frequency = static_cast<std::uint16_t>(io_[frequencyOffset] |
                                                          ((io_[frequencyOffset + 1U] & 7U) << 8U));
        const auto divider = 2048U - frequency;
        if (divider == 0U)
        {
            return 0.0;
        }
        const auto frequencyHz = 131072.0 / static_cast<double>(divider);
        soundPhase_[channel] = std::fmod(soundPhase_[channel] + frequencyHz / audioSampleRate, 1.0);
        const auto duty = static_cast<std::size_t>(io_[dutyOffset] >> 6U);
        const auto envelope = static_cast<double>(io_[envelopeOffset] >> 4U) / 15.0;
        return (soundPhase_[channel] < dutyRatios[duty] ? 1.0 : -1.0) * envelope;
    };

    for (std::size_t sampleIndex = 0U; sampleIndex < sampleCount; ++sampleIndex)
    {
        std::array<double, 4U> channelSamples{};
        channelSamples[0] = squareSample(0U, 0x062U, 0x063U, 0x064U);
        channelSamples[1] = squareSample(1U, 0x068U, 0x069U, 0x06CU);

        if (soundChannelEnabled_[2] && (io_[0x070U] & 0x80U) != 0U)
        {
            const auto frequency =
                static_cast<std::uint16_t>(io_[0x074U] | ((io_[0x075U] & 7U) << 8U));
            const auto divider = 2048U - frequency;
            if (divider != 0U)
            {
                soundPhase_[2] = std::fmod(
                    soundPhase_[2] + (65536.0 / static_cast<double>(divider)) / audioSampleRate,
                    1.0);
                const auto wavePosition = static_cast<std::size_t>(soundPhase_[2] * 32.0) & 31U;
                const auto waveByte = io_[0x090U + wavePosition / 2U];
                const auto waveNibble = static_cast<std::uint8_t>(
                    (wavePosition & 1U) == 0U ? waveByte >> 4U : waveByte & 0x0FU);
                constexpr std::array<double, 4U> waveVolume{0.0, 1.0, 0.5, 0.25};
                const auto volumeCode = static_cast<std::size_t>((io_[0x073U] >> 5U) & 3U);
                channelSamples[2] =
                    (static_cast<double>(waveNibble) - 8.0) * waveVolume[volumeCode] / 8.0;
            }
        }

        if (soundChannelEnabled_[3])
        {
            const auto polynomial = io_[0x07CU];
            const auto ratioCode = static_cast<unsigned>(polynomial & 7U);
            const auto divisor = ratioCode == 0U ? 0.5 : static_cast<double>(ratioCode);
            const auto shift = static_cast<unsigned>(polynomial >> 4U);
            const auto noiseFrequency =
                524288.0 / divisor / static_cast<double>(1U << (shift + 1U));
            soundPhase_[3] += noiseFrequency / audioSampleRate;
            while (soundPhase_[3] >= 1.0)
            {
                soundPhase_[3] -= 1.0;
                const auto feedback =
                    static_cast<std::uint16_t>((noiseLfsr_ ^ (noiseLfsr_ >> 1U)) & 1U);
                noiseLfsr_ = static_cast<std::uint16_t>((noiseLfsr_ >> 1U) | (feedback << 14U));
                if ((polynomial & (1U << 3U)) != 0U)
                {
                    noiseLfsr_ = static_cast<std::uint16_t>(
                        (noiseLfsr_ & ~(1U << 6U)) | (static_cast<std::uint32_t>(feedback) << 6U));
                }
            }
            const auto envelope = static_cast<double>(io_[0x079U] >> 4U) / 15.0;
            channelSamples[3] = (noiseLfsr_ & 1U) != 0U ? -envelope : envelope;
        }

        std::int32_t left = 0;
        std::int32_t right = 0;
        for (std::size_t channel = 0U; channel < channelSamples.size(); ++channel)
        {
            const auto amplitude = static_cast<std::int32_t>(channelSamples[channel] * 4096.0);
            if ((soundControl & (1U << (channel + 12U))) != 0U)
            {
                left += amplitude;
            }
            if ((soundControl & (1U << (channel + 8U))) != 0U)
            {
                right += amplitude;
            }
        }
        const auto leftVolume = static_cast<std::int32_t>((soundControl >> 4U) & 7U) + 1;
        const auto rightVolume = static_cast<std::int32_t>(soundControl & 7U) + 1;
        left = left * leftVolume / 8;
        right = right * rightVolume / 8;

        for (std::size_t fifo = 0U; fifo < soundFifo_.size(); ++fifo)
        {
            if (soundFifoCount_[fifo] <= 16U)
            {
                for (std::uint32_t channel = 1U; channel < 4U; ++channel)
                {
                    const auto dmaBase = dmaRegisterBase + channel * dmaChannelStride;
                    if (Read32(dmaBase + 4U) ==
                        ioBase + (fifo == 0U ? soundFifoAOffset : soundFifoBOffset))
                    {
                        TriggerDma(channel, DmaEvent::SoundFifo);
                    }
                }
            }
            directSoundPhase_[fifo] += directSoundRates[fifo] / audioSampleRate;
            while (directSoundPhase_[fifo] >= 1.0)
            {
                directSoundPhase_[fifo] -= 1.0;
                if (soundFifoCount_[fifo] != 0U)
                {
                    directSoundSample_[fifo] = soundFifo_[fifo][soundFifoRead_[fifo]];
                    soundFifoRead_[fifo] = (soundFifoRead_[fifo] + 1U) % soundFifo_[fifo].size();
                    --soundFifoCount_[fifo];
                }
                else
                {
                    directSoundSample_[fifo] = 0;
                }
            }
            const auto ratio =
                (directSoundControl & (1U << (fifo == 0U ? 2U : 3U))) != 0U ? 64 : 32;
            const auto amplitude = static_cast<std::int32_t>(directSoundSample_[fifo]) * ratio;
            const auto rightRoute = fifo == 0U ? 1U << 8U : 1U << 12U;
            const auto leftRoute = fifo == 0U ? 1U << 9U : 1U << 13U;
            if ((directSoundControl & rightRoute) != 0U)
            {
                right += amplitude;
            }
            if ((directSoundControl & leftRoute) != 0U)
            {
                left += amplitude;
            }
        }

        const auto sampleOffset = sampleIndex * 2U;
        audioSamples_[sampleOffset] = static_cast<std::int16_t>(std::clamp(left, -32768, 32767));
        audioSamples_[sampleOffset + 1U] =
            static_cast<std::int16_t>(std::clamp(right, -32768, 32767));
    }
}

void EmulatorCore::RunInstructions(std::uint32_t instructionCount)
{
    if (!loaded_)
    {
        return;
    }
    if (waitingForInterrupt_)
    {
        const auto pendingInterrupts =
            Read16(interruptFlagAddress) &
            (waitingRequiresEnabledInterrupt_ ? Read16(interruptEnableAddress) : 0xFFFFU);
        const auto biosPending =
            waitingRequiresEnabledInterrupt_
                ? 0U
                : Read16(biosInterruptCheckFlagAddress) & waitingInterruptMask_;
        const auto pending = (pendingInterrupts | biosPending) & waitingInterruptMask_;
        if (pending == 0U)
        {
            const auto frameAdvance =
                static_cast<std::uint32_t>(cyclesPerFrame - videoCycles_ % cyclesPerFrame);
            AdvanceVideoCycles(frameAdvance);
            waitingForFrame_ = true;
            return;
        }
        if (InterruptPending())
        {
            ServiceInterrupt();
        }
        const auto interruptFlags =
            static_cast<std::uint16_t>(Read16(interruptFlagAddress) & ~waitingInterruptMask_);
        io_[interruptFlagAddress - ioBase] = static_cast<std::uint8_t>(interruptFlags);
        io_[interruptFlagAddress + 1U - ioBase] = static_cast<std::uint8_t>(interruptFlags >> 8U);
        Write16(biosInterruptCheckFlagAddress,
                static_cast<std::uint16_t>(Read16(biosInterruptCheckFlagAddress) &
                                           ~waitingInterruptMask_));
        waitingForInterrupt_ = false;
        waitingRequiresEnabledInterrupt_ = false;
    }
    waitingForFrame_ = false;
    for (std::uint32_t cycle = 0; cycle < instructionCount && !waitingForFrame_; ++cycle)
    {
        if (!runningInterruptHandler_ && InterruptPending())
        {
            ServiceInterrupt();
        }
        if (waitingForFrame_)
        {
            break;
        }
        if (IsThumb(cpsr_))
        {
            StepThumb();
        }
        else
        {
            StepArm();
        }
        if (!runningInterruptHandler_ && InterruptPending())
        {
            ServiceInterrupt();
        }
    }
    if (waitingForFrame_)
    {
        const auto frameAdvance =
            static_cast<std::uint32_t>(cyclesPerFrame - videoCycles_ % cyclesPerFrame);
        AdvanceVideoCycles(frameAdvance);
    }
}

void EmulatorCore::AdvanceVideoClock()
{
    AdvanceVideoCycles(1U);
}

void EmulatorCore::AdvanceVideoCycles(std::uint32_t cycles)
{
    if (cycles == 0U)
    {
        return;
    }
    const auto previousCycle = videoCycles_;
    const auto currentCycle = videoCycles_ + cycles;
    AdvanceTimers(cycles);

    const auto firstLine = previousCycle / cyclesPerScanline;
    const auto lastLine = currentCycle / cyclesPerScanline;
    for (auto absoluteLine = firstLine; absoluteLine <= lastLine; ++absoluteLine)
    {
        const auto lineStart = static_cast<std::uint64_t>(absoluteLine) * cyclesPerScanline;
        const auto hblankCycle = lineStart + hblankStartCycle;
        if (hblankCycle > previousCycle && hblankCycle <= currentCycle)
        {
            if ((io_[displayStatusAddress - ioBase] & (1U << 4U)) != 0U)
            {
                io_[interruptFlagAddress - ioBase] |= 1U << 1U;
            }
            for (std::uint32_t channel = 0U; channel < 4U; ++channel)
            {
                TriggerDma(channel, DmaEvent::HBlank);
            }
        }

        if (lineStart <= previousCycle || lineStart > currentCycle)
        {
            continue;
        }
        const auto line = static_cast<std::uint32_t>(absoluteLine % scanlinesPerFrame);
        if (line == visibleScanlines)
        {
            io_[interruptFlagAddress - ioBase] |= static_cast<std::uint8_t>(vblankInterruptBit);
            for (std::uint32_t channel = 0U; channel < 4U; ++channel)
            {
                TriggerDma(channel, DmaEvent::VBlank);
            }
        }
        const auto displayStatus = Read16(displayStatusAddress);
        const auto compareLine = static_cast<std::uint32_t>(displayStatus >> 8U);
        if ((displayStatus & (1U << 5U)) != 0U && line == compareLine)
        {
            io_[interruptFlagAddress - ioBase] |= 1U << 2U;
        }
    }
    videoCycles_ = currentCycle;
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
    const auto pending = Read16(interruptEnableAddress) & Read16(interruptFlagAddress);
    const bool vblankPending = (pending & vblankInterruptBit) != 0U &&
                               (Read16(displayStatusAddress) & vblankIrqEnableBit) != 0U;
    const bool hblankPending =
        (pending & hblankInterruptBit) != 0U && (Read16(displayStatusAddress) & (1U << 4U)) != 0U;
    const bool vcountPending =
        (pending & vcountInterruptBit) != 0U && (Read16(displayStatusAddress) & (1U << 5U)) != 0U;
    return vblankPending || hblankPending || vcountPending ||
           (pending & (keypadInterruptBit | timerInterruptMask | dmaInterruptMask)) != 0U;
}

void EmulatorCore::SwitchProcessorMode(std::uint32_t cpsr)
{
    const auto oldMode = cpsr_ & processorModeMask;
    const auto newMode = cpsr & processorModeMask;
    if (oldMode != newMode)
    {
        if (oldMode == processorModeIrq)
        {
            irqStackPointer_ = registers_[13];
            irqLinkRegister_ = registers_[14];
        }
        else
        {
            userStackPointer_ = registers_[13];
            userLinkRegister_ = registers_[14];
        }

        if (newMode == processorModeIrq)
        {
            registers_[13] = irqStackPointer_;
            registers_[14] = irqLinkRegister_;
        }
        else
        {
            registers_[13] = userStackPointer_;
            registers_[14] = userLinkRegister_;
        }
    }
    cpsr_ = cpsr;
}

void EmulatorCore::ServiceInterrupt()
{
    auto pending = Read16(interruptEnableAddress) & Read16(interruptFlagAddress);
    if ((Read16(displayStatusAddress) & vblankIrqEnableBit) == 0U)
    {
        pending &= static_cast<std::uint16_t>(~vblankInterruptBit);
    }
    if ((Read16(displayStatusAddress) & (1U << 4U)) == 0U)
    {
        pending &= static_cast<std::uint16_t>(~hblankInterruptBit);
    }
    if ((Read16(displayStatusAddress) & (1U << 5U)) == 0U)
    {
        pending &= static_cast<std::uint16_t>(~vcountInterruptBit);
    }
    pending &=
        static_cast<std::uint16_t>(vblankInterruptBit | hblankInterruptBit | vcountInterruptBit |
                                   keypadInterruptBit | timerInterruptMask | dmaInterruptMask);
    if (pending == 0U)
    {
        return;
    }
    const auto interruptBit =
        static_cast<std::uint16_t>(1U << std::countr_zero(static_cast<unsigned int>(pending)));
    Write16(biosInterruptCheckFlagAddress,
            static_cast<std::uint16_t>(Read16(biosInterruptCheckFlagAddress) | interruptBit));
    const auto handler = Read32(userInterruptHandlerAddress);
    if (handler == 0U || handler == 0xFFFFFFFFU)
    {
        return;
    }
    if (interruptBit == vblankInterruptBit)
    {
        const auto vblankStart = static_cast<std::uint64_t>(visibleScanlines) * cyclesPerScanline;
        const auto framePosition = videoCycles_ % cyclesPerFrame;
        if (framePosition < vblankStart)
        {
            AdvanceVideoCycles(static_cast<std::uint32_t>(vblankStart - framePosition));
        }
    }
    auto interruptFlags = static_cast<std::uint16_t>(Read16(interruptFlagAddress) | interruptBit);
    io_[interruptFlagAddress - ioBase] = static_cast<std::uint8_t>(interruptFlags);
    io_[interruptFlagAddress + 1U - ioBase] = static_cast<std::uint8_t>(interruptFlags >> 8U);

    constexpr std::uint32_t interruptReturnAddress = 0xFFFF0000U;
    constexpr std::uint32_t thumbStateMask = 1U << 5U;
    constexpr std::uint32_t handlerInstructionLimit = 4096U;
    std::array<std::uint32_t, 16> savedRegisters{};
    std::copy(std::begin(registers_), std::end(registers_), savedRegisters.begin());
    const auto savedCpsr = cpsr_;
    const auto savedWaitingForFrame = waitingForFrame_;
    const auto savedUserStackPointer = userStackPointer_;
    const auto savedUserLinkRegister = userLinkRegister_;
    const auto savedIrqStackPointer = irqStackPointer_;
    const auto savedIrqLinkRegister = irqLinkRegister_;
    const auto savedIrqCpsr = spsrIrq_;
    const bool handlerIsThumb = (handler & 1U) != 0U;
    spsrIrq_ = savedCpsr;
    const auto irqCpsr = (savedCpsr & ~(processorModeMask | thumbStateMask)) | processorModeIrq |
                         interruptDisableBit;
    SwitchProcessorMode(irqCpsr);
    if (handlerIsThumb)
    {
        cpsr_ |= thumbStateMask;
    }
    registers_[14] = handlerIsThumb ? interruptReturnAddress | 1U : interruptReturnAddress + 4U;
    registers_[15] = handler & (handlerIsThumb ? ~1U : ~3U);
    waitingForFrame_ = false;
    runningInterruptHandler_ = true;
    for (std::uint32_t instruction = 0U;
         instruction < handlerInstructionLimit && registers_[15] != interruptReturnAddress &&
         registers_[15] != interruptReturnAddress + 4U;
         ++instruction)
    {
        if (IsThumb(cpsr_))
        {
            StepThumb();
        }
        else
        {
            StepArm();
        }
    }
    interruptFlags = static_cast<std::uint16_t>(Read16(interruptFlagAddress) & ~interruptBit);
    io_[interruptFlagAddress - ioBase] = static_cast<std::uint8_t>(interruptFlags);
    io_[interruptFlagAddress + 1U - ioBase] = static_cast<std::uint8_t>(interruptFlags >> 8U);
    runningInterruptHandler_ = false;
    std::copy(savedRegisters.begin(), savedRegisters.end(), std::begin(registers_));
    cpsr_ = savedCpsr;
    waitingForFrame_ = savedWaitingForFrame;
    userStackPointer_ = savedUserStackPointer;
    userLinkRegister_ = savedUserLinkRegister;
    irqStackPointer_ = savedIrqStackPointer;
    irqLinkRegister_ = savedIrqLinkRegister;
    spsrIrq_ = savedIrqCpsr;
}

void EmulatorCore::Render()
{
    // Forced blank fills the display with white regardless of the selected video mode.
    if ((displayControl_ & (1U << 7U)) != 0U)
    {
        std::fill(pixels_.begin(), pixels_.end(), 0xFFFFFFFFU);
        return;
    }
    const auto mode = displayControl_ & 7U;
    constexpr auto pixelCount = static_cast<std::size_t>(screenWidth) * screenHeight;
    std::array<std::uint8_t, pixelCount> backgroundPriority{};
    backgroundPriority.fill(4U);
    if (mode >= 3U && mode <= 5U && (displayControl_ & (1U << 10U)) == 0U)
    {
        // Bitmap modes still use BG2's display-enable bit; sprites can draw over the backdrop.
        const auto backdrop = static_cast<std::uint16_t>(
            palette_[0] | (static_cast<std::uint16_t>(palette_[1]) << 8U));
        std::fill(pixels_.begin(), pixels_.end(), ExpandColor(backdrop));
        RenderObjects(backgroundPriority);
        return;
    }
    // Mode 3 is a full-screen 240x160 bitmap of direct 15-bit colors.
    if (mode == 3U)
    {
        backgroundPriority.fill(static_cast<std::uint8_t>(Read16(ioBase + 0x0CU) & 3U));
        for (std::size_t index = 0; index < pixels_.size(); ++index)
        {
            const auto byteOffset = index * 2U;
            const auto color = static_cast<std::uint16_t>(
                vram_[byteOffset] | (static_cast<std::uint16_t>(vram_[byteOffset + 1U]) << 8U));
            pixels_[index] = ExpandColor(color);
        }
    }
    // Mode 4 is an indexed 240x160 bitmap; DISPCNT selects one of two pages.
    else if (mode == 4U)
    {
        const auto backgroundPriorityValue = static_cast<std::uint8_t>(Read16(ioBase + 0x0CU) & 3U);
        const auto backdrop = static_cast<std::uint16_t>(
            palette_[0] | (static_cast<std::uint16_t>(palette_[1]) << 8U));
        std::fill(pixels_.begin(), pixels_.end(), ExpandColor(backdrop));
        const auto pageOffset = (displayControl_ & (1U << 4U)) != 0U ? 0xA000U : 0U;
        for (std::size_t index = 0; index < pixels_.size(); ++index)
        {
            const auto colorIndex = vram_[pageOffset + index];
            // Mode 4 palette index zero is transparent, so OBJ and backdrop remain visible.
            if (colorIndex == 0U)
            {
                continue;
            }
            const auto paletteOffset = static_cast<std::size_t>(colorIndex) * 2U;
            const auto color = static_cast<std::uint16_t>(
                palette_[paletteOffset] |
                (static_cast<std::uint16_t>(palette_[paletteOffset + 1U]) << 8U));
            pixels_[index] = ExpandColor(color);
            backgroundPriority[index] = backgroundPriorityValue;
        }
    }
    // Mode 5 pixels outside the 160x128 bitmap are transparent over palette entry zero.
    else if (mode == 5U)
    {
        const auto backgroundPriorityValue = static_cast<std::uint8_t>(Read16(ioBase + 0x0CU) & 3U);
        const auto backdrop = static_cast<std::uint16_t>(
            palette_[0] | (static_cast<std::uint16_t>(palette_[1]) << 8U));
        std::fill(pixels_.begin(), pixels_.end(), ExpandColor(backdrop));
        const auto pageOffset = (displayControl_ & (1U << 4U)) != 0U ? 0xA000U : 0U;
        for (std::size_t index = 0; index < pixels_.size(); ++index)
        {
            const auto x = index % screenWidth;
            const auto y = index / screenWidth;
            if (x >= 160U || y >= 128U)
            {
                continue;
            }
            const auto byteOffset = pageOffset + (y * 160U + x) * 2U;
            const auto color = static_cast<std::uint16_t>(
                vram_[byteOffset] | (static_cast<std::uint16_t>(vram_[byteOffset + 1U]) << 8U));
            pixels_[index] = ExpandColor(color);
            backgroundPriority[index] = backgroundPriorityValue;
        }
    }
    // Text and affine backgrounds are layered by hardware priority.
    else if (mode <= 2U)
    {
        std::array<std::uint8_t, pixelCount> bestBackground{};
        bestBackground.fill(4U);
        const auto backdrop = static_cast<std::uint16_t>(
            palette_[0] | (static_cast<std::uint16_t>(palette_[1]) << 8U));
        std::fill(pixels_.begin(), pixels_.end(), ExpandColor(backdrop));

        const auto firstBackground = mode == 2U ? 2U : 0U;
        const auto backgroundCount = mode == 0U ? 4U : mode == 1U ? 3U : 4U;
        for (std::uint32_t background = firstBackground; background < backgroundCount; ++background)
        {
            if ((displayControl_ & (1U << (8U + background))) == 0U)
            {
                continue;
            }
            const auto controlAddress = ioBase + 0x08U + background * 2U;
            const auto backgroundControl = Read16(controlAddress);
            const auto characterBase =
                static_cast<std::size_t>((backgroundControl >> 2U) & 3U) * 0x4000U;
            const auto screenBase =
                static_cast<std::size_t>((backgroundControl >> 8U) & 31U) * 0x800U;
            const auto priority = static_cast<std::uint8_t>(backgroundControl & 3U);
            if (mode != 0U && background >= 2U)
            {
                const auto size = (backgroundControl >> 14U) & 3U;
                const auto dimension = 128U << size;
                const auto tilesAcross = dimension / 8U;
                const auto matrixAddress = ioBase + 0x20U + (background - 2U) * 0x10U;
                const auto pa = static_cast<std::int16_t>(Read16(matrixAddress));
                const auto pb = static_cast<std::int16_t>(Read16(matrixAddress + 2U));
                const auto pc = static_cast<std::int16_t>(Read16(matrixAddress + 4U));
                const auto pd = static_cast<std::int16_t>(Read16(matrixAddress + 6U));
                const auto signExtendReference = [](std::uint32_t value)
                {
                    value &= 0x0FFFFFFFU;
                    if ((value & 0x08000000U) != 0U)
                    {
                        value |= 0xF0000000U;
                    }
                    return std::bit_cast<std::int32_t>(value);
                };
                const auto referenceX = signExtendReference(Read32(matrixAddress + 8U));
                const auto referenceY = signExtendReference(Read32(matrixAddress + 12U));
                const bool wrap = (backgroundControl & (1U << 13U)) != 0U;
                for (std::size_t y = 0U; y < screenHeight; ++y)
                {
                    for (std::size_t x = 0U; x < screenWidth; ++x)
                    {
                        const auto transformedX =
                            referenceX +
                            static_cast<std::int32_t>(pa) * static_cast<std::int32_t>(x) +
                            static_cast<std::int32_t>(pb) * static_cast<std::int32_t>(y);
                        const auto transformedY =
                            referenceY +
                            static_cast<std::int32_t>(pc) * static_cast<std::int32_t>(x) +
                            static_cast<std::int32_t>(pd) * static_cast<std::int32_t>(y);
                        auto sourceX = transformedX >> 8U;
                        auto sourceY = transformedY >> 8U;
                        if (wrap)
                        {
                            sourceX = static_cast<std::int32_t>(
                                static_cast<std::uint32_t>(sourceX) & (dimension - 1U));
                            sourceY = static_cast<std::int32_t>(
                                static_cast<std::uint32_t>(sourceY) & (dimension - 1U));
                        }
                        else if (sourceX < 0 || sourceY < 0 ||
                                 sourceX >= static_cast<std::int32_t>(dimension) ||
                                 sourceY >= static_cast<std::int32_t>(dimension))
                        {
                            continue;
                        }

                        const auto worldX = static_cast<std::uint32_t>(sourceX);
                        const auto worldY = static_cast<std::uint32_t>(sourceY);
                        const auto mapOffset =
                            screenBase + (worldY / 8U) * tilesAcross + worldX / 8U;
                        const auto tileNumber = vram_[mapOffset];
                        const auto characterOffset = characterBase +
                                                     static_cast<std::size_t>(tileNumber) * 64U +
                                                     (worldY & 7U) * 8U + (worldX & 7U);
                        const auto colorIndex = vram_[characterOffset];
                        if (colorIndex == 0U)
                        {
                            continue;
                        }
                        const auto index = y * screenWidth + x;
                        if (priority > backgroundPriority[index] ||
                            (priority == backgroundPriority[index] &&
                             background >= bestBackground[index]))
                        {
                            continue;
                        }
                        const auto paletteOffset = static_cast<std::size_t>(colorIndex) * 2U;
                        const auto color = static_cast<std::uint16_t>(
                            palette_[paletteOffset] |
                            (static_cast<std::uint16_t>(palette_[paletteOffset + 1U]) << 8U));
                        pixels_[index] = ExpandColor(color);
                        backgroundPriority[index] = priority;
                        bestBackground[index] = static_cast<std::uint8_t>(background);
                    }
                }
                continue;
            }
            const auto size = (backgroundControl >> 14U) & 3U;
            const auto width = (size & 1U) != 0U ? 512U : 256U;
            const auto height = (size & 2U) != 0U ? 512U : 256U;
            const auto scrollAddress = ioBase + 0x10U + background * 4U;
            const auto horizontalScroll = Read16(scrollAddress) & 0x1FFU;
            const auto verticalScroll = Read16(scrollAddress + 2U) & 0x1FFU;
            const bool eightBit = (backgroundControl & (1U << 7U)) != 0U;
            const auto blocksAcross = width / 256U;
            for (std::size_t y = 0; y < screenHeight; ++y)
            {
                for (std::size_t x = 0; x < screenWidth; ++x)
                {
                    const auto worldX = (x + horizontalScroll) % width;
                    const auto worldY = (y + verticalScroll) % height;
                    const auto tileX = worldX / 8U;
                    const auto tileY = worldY / 8U;
                    const auto screenBlock = (tileY / 32U) * blocksAcross + tileX / 32U;
                    const auto mapOffset = screenBase + screenBlock * 0x800U +
                                           ((tileY & 31U) * 32U + (tileX & 31U)) * 2U;
                    const auto entry = static_cast<std::uint16_t>(
                        vram_[mapOffset] |
                        (static_cast<std::uint16_t>(vram_[mapOffset + 1U]) << 8U));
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
                    std::uint8_t colorIndex = 0;
                    if (eightBit)
                    {
                        colorIndex = vram_[characterBase + tileNumber * 64U + pixelY * 8U + pixelX];
                    }
                    else
                    {
                        const auto packed =
                            vram_[characterBase + tileNumber * 32U + pixelY * 4U + pixelX / 2U];
                        const auto nibble = (pixelX & 1U) == 0U ? packed & 15U : packed >> 4U;
                        colorIndex =
                            static_cast<std::uint8_t>(nibble + ((entry >> 8U) & 15U) * 16U);
                    }
                    // Palette index zero is transparent for a tile layer, exposing layers below.
                    if (colorIndex == 0U)
                    {
                        continue;
                    }
                    const auto index = y * screenWidth + x;
                    if (priority > backgroundPriority[index] ||
                        (priority == backgroundPriority[index] &&
                         background >= bestBackground[index]))
                    {
                        continue;
                    }
                    const auto paletteOffset = static_cast<std::size_t>(colorIndex) * 2U;
                    const auto color = static_cast<std::uint16_t>(
                        palette_[paletteOffset] |
                        (static_cast<std::uint16_t>(palette_[paletteOffset + 1U]) << 8U));
                    pixels_[index] = ExpandColor(color);
                    backgroundPriority[index] = priority;
                    bestBackground[index] = static_cast<std::uint8_t>(background);
                }
            }
        }
    }
    else
    {
        std::fill(pixels_.begin(), pixels_.end(), 0xFF000000U);
    }
    RenderObjects(backgroundPriority);
}

void EmulatorCore::RenderObjects(
    const std::array<std::uint8_t, screenWidth * screenHeight>& backgroundPriority)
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
    constexpr auto pixelCount = static_cast<std::size_t>(screenWidth) * screenHeight;
    std::array<std::uint8_t, pixelCount> bestPriority{};
    std::array<std::uint8_t, pixelCount> bestObject{};
    bestPriority.fill(4U);
    bestObject.fill(0xFFU);
    const bool oneDimensionalMapping = (displayControl_ & (1U << 6U)) != 0U;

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
        if (shape == 3U || objectMode == 2U || objectMode == 3U ||
            (!affine && (attribute0 & (1U << 9U)) != 0U))
        {
            // Object-window and reserved modes do not draw ordinary object pixels.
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

        for (unsigned localY = 0; localY < destinationHeight; ++localY)
        {
            const auto screenY = originY + static_cast<int>(localY);
            if (screenY < 0 || screenY >= static_cast<int>(screenHeight))
            {
                continue;
            }
            for (unsigned localX = 0; localX < destinationWidth; ++localX)
            {
                const auto screenX = originX + static_cast<int>(localX);
                if (screenX < 0 || screenX >= static_cast<int>(screenWidth))
                {
                    continue;
                }
                const auto index = static_cast<std::size_t>(screenY) * screenWidth +
                                   static_cast<std::size_t>(screenX);
                if (priority > backgroundPriority[index])
                {
                    continue;
                }
                if (priority > bestPriority[index] ||
                    (priority == bestPriority[index] && object >= bestObject[index]))
                {
                    continue;
                }
                auto sourceX = horizontalFlip ? objectWidth - 1U - localX : localX;
                auto sourceY = verticalFlip ? objectHeight - 1U - localY : localY;
                if (affine)
                {
                    const auto centeredX = static_cast<std::int32_t>(localX) -
                                           static_cast<std::int32_t>(destinationWidth / 2U);
                    const auto centeredY = static_cast<std::int32_t>(localY) -
                                           static_cast<std::int32_t>(destinationHeight / 2U);
                    const auto transformedX =
                        affineMatrix[0] * centeredX + affineMatrix[1] * centeredY;
                    const auto transformedY =
                        affineMatrix[2] * centeredX + affineMatrix[3] * centeredY;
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
                const bool bitmapMode = (displayControl_ & 7U) >= 3U;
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
                const auto paletteIndex =
                    eightBit ? 256U + colorIndex : 256U + paletteBank * 16U + colorIndex;
                const auto paletteOffset = paletteIndex * 2U;
                const auto color = static_cast<std::uint16_t>(
                    palette_[paletteOffset] |
                    (static_cast<std::uint16_t>(palette_[paletteOffset + 1U]) << 8U));
                if (objectMode == 1U)
                {
                    const auto blendControl = Read16(blendControlAddress);
                    const auto firstTargets = blendControl & 0x003FU;
                    const auto secondTargets = (blendControl >> 8U) & 0x003FU;
                    const auto blendAlpha = Read16(blendAlphaAddress);
                    if ((blendControl & (3U << 6U)) == (1U << 6U) &&
                        (firstTargets & (1U << 4U)) != 0U && (secondTargets & (1U << 5U)) != 0U)
                    {
                        const auto eva = std::min<std::uint32_t>(blendAlpha & 31U, 16U);
                        const auto evb = std::min<std::uint32_t>((blendAlpha >> 8U) & 31U, 16U);
                        const auto backgroundColor =
                            static_cast<std::uint16_t>(((pixels_[index] >> 19U) & 31U) |
                                                       (((pixels_[index] >> 11U) & 31U) << 5U) |
                                                       (((pixels_[index] >> 3U) & 31U) << 10U));
                        const auto blendChannel =
                            [eva, evb](std::uint32_t foreground, std::uint32_t background)
                        { return std::min((foreground * eva + background * evb) / 16U, 31U); };
                        const auto red = blendChannel(color & 31U, backgroundColor & 31U);
                        const auto green =
                            blendChannel((color >> 5U) & 31U, (backgroundColor >> 5U) & 31U);
                        const auto blue =
                            blendChannel((color >> 10U) & 31U, (backgroundColor >> 10U) & 31U);
                        pixels_[index] = ExpandColor(
                            static_cast<std::uint16_t>(red | (green << 5U) | (blue << 10U)));
                    }
                    else
                    {
                        pixels_[index] = ExpandColor(color);
                    }
                }
                else
                {
                    pixels_[index] = ExpandColor(color);
                }
                bestPriority[index] = priority;
                bestObject[index] = static_cast<std::uint8_t>(object);
            }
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
            waitingInterruptMask_,
            static_cast<std::uint16_t>(loaded_ ? Read16(biosInterruptCheckFlagAddress) : 0U),
            waitingRequiresEnabledInterrupt_,
            countNonZero(vram_),
            nonZeroBitmapBytes,
            countNonZero(palette_),
            {registers_[0], registers_[1], registers_[2], registers_[3], registers_[4]},
            instructionsExecuted_,
            unimplementedInstructionAddress_,
            unimplementedInstruction_,
            unsupportedSoftwareInterruptAddress_,
            unsupportedSoftwareInterruptNumber_,
            waitingForFrame_,
            waitingForInterrupt_,
            loggedUnimplementedInstruction_,
            loggedUnsupportedSoftwareInterrupt_};
}
} // namespace gba
