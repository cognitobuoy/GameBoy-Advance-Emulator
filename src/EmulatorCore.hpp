#pragma once

#include "MemoryArena.hpp"

#include <array>
#include <chrono>
#include <cstdint>
#include <string>
#include <string_view>

namespace gba
{
struct EmulatorCoreDiagnostics
{
    std::uint32_t programCounter{0};
    std::uint32_t cpsr{0};
    std::uint32_t displayControl{0};
    std::uint16_t interruptEnable{0};
    std::uint16_t interruptFlags{0};
    std::uint16_t interruptMasterEnable{0};
    std::uint16_t keyInput{0};
    std::uint16_t keyControl{0};
    std::uint16_t waitingInterruptMask{0};
    std::uint16_t biosInterruptCheckFlags{0};
    bool waitingRequiresEnabledInterrupt{false};
    std::size_t nonZeroVideoRamBytes{0};
    std::size_t nonZeroBitmapBytes{0};
    std::size_t nonZeroPaletteBytes{0};
    std::array<std::uint32_t, 5> generalRegisters{};
    std::uint64_t instructionsExecuted{0};
    std::uint32_t unimplementedInstructionAddress{0};
    std::uint32_t unimplementedInstruction{0};
    std::uint32_t unsupportedSoftwareInterruptAddress{0};
    std::uint32_t unsupportedSoftwareInterruptNumber{0};
    bool waitingForFrame{false};
    bool waitingForInterrupt{false};
    bool hasUnimplementedInstruction{false};
    bool hasUnsupportedSoftwareInterrupt{false};
};

class EmulatorCore
{
  public:
    static constexpr std::chrono::microseconds frameDuration{16743};
    static constexpr unsigned screenWidth = 240;
    static constexpr unsigned screenHeight = 160;
    static constexpr unsigned audioSampleRate = 44100U;

    EmulatorCore() = default;
    ~EmulatorCore();
    EmulatorCore(const EmulatorCore&) = delete;
    EmulatorCore& operator=(const EmulatorCore&) = delete;

    [[nodiscard]] bool Load(std::string_view path, std::string_view saveDirectory = {});
    [[nodiscard]] bool Unload();
    void FlushSave();
    void RunFrame();
    void RunInstructions(std::uint32_t instructionCount);
    void SetKeys(std::uint32_t keys);
    [[nodiscard]] const memory::Vector<std::uint32_t>& Pixels() const;
    [[nodiscard]] const memory::Vector<std::int16_t>& AudioSamples() const;
    [[nodiscard]] unsigned Width() const;
    [[nodiscard]] unsigned Height() const;
    [[nodiscard]] EmulatorCoreDiagnostics Diagnostics() const;

  private:
    enum class DmaEvent : std::uint8_t
    {
        Immediate,
        HBlank,
        VBlank,
        SoundFifo
    };

    [[nodiscard]] std::uint8_t Read8(std::uint32_t address) const;
    [[nodiscard]] std::uint16_t Read16(std::uint32_t address) const;
    [[nodiscard]] std::uint32_t Read32(std::uint32_t address) const;
    [[nodiscard]] std::uint32_t ReadCpuWord(std::uint32_t address) const;
    [[nodiscard]] std::uint16_t ReadCpuHalfword(std::uint32_t address) const;
    [[nodiscard]] std::int32_t ReadCpuSignedHalfword(std::uint32_t address) const;
    void Write8(std::uint32_t address, std::uint8_t value);
    void Write16(std::uint32_t address, std::uint16_t value);
    void Write32(std::uint32_t address, std::uint32_t value);
    [[nodiscard]] std::uint8_t ReadCartridgeSave(std::uint32_t address) const;
    void WriteCartridgeSave(std::uint32_t address, std::uint8_t value);
    [[nodiscard]] std::uint16_t ReadEepromBit() const;
    void WriteEepromBit(std::uint16_t value);
    void StepArm();
    void StepThumb();
    void AdvanceVideoClock();
    void AdvanceVideoCycles(std::uint32_t cycles);
    void AdvanceTimers(std::uint32_t cycles);
    [[nodiscard]] std::uint32_t AdvanceTimer(std::size_t timer, std::uint32_t ticks);
    void ServiceInterrupt();
    void SwitchProcessorMode(std::uint32_t cpsr);
    [[nodiscard]] bool InterruptPending() const;
    void LogUnimplementedInstruction(std::uint32_t address, std::uint32_t instruction, bool thumb);
    void HandleSoftwareInterrupt(std::uint32_t number);
    void TriggerDma(std::uint32_t channel, DmaEvent event = DmaEvent::Immediate);
    void Render();
    void
    RenderObjects(const std::array<std::uint8_t, screenWidth * screenHeight>& backgroundPriority);
    void MixAudioFrame();

    memory::Vector<std::uint8_t> rom_;
    memory::Vector<std::uint32_t> pixels_;
    memory::Vector<std::int16_t> audioSamples_;
    memory::Vector<std::uint8_t> ewram_;
    memory::Vector<std::uint8_t> iwram_;
    memory::Vector<std::uint8_t> vram_;
    memory::Vector<std::uint8_t> palette_;
    memory::Vector<std::uint8_t> oam_;
    memory::Vector<std::uint8_t> io_;
    memory::Vector<std::uint8_t> saveData_;
    memory::Vector<std::uint8_t> eepromCommand_;
    memory::Vector<std::uint8_t> eepromReadBits_;
    std::array<double, 4U> soundPhase_{};
    std::array<std::array<std::int8_t, 32U>, 2U> soundFifo_{};
    std::array<std::size_t, 2U> soundFifoRead_{};
    std::array<std::size_t, 2U> soundFifoWrite_{};
    std::array<std::size_t, 2U> soundFifoCount_{};
    std::array<double, 2U> directSoundPhase_{};
    std::array<std::int8_t, 2U> directSoundSample_{};
    std::array<std::uint16_t, 4U> timerCounter_{};
    std::array<std::uint16_t, 4U> timerPrescalerPhase_{};
    std::uint16_t noiseLfsr_{0x7FFFU};
    std::uint64_t audioSampleRemainder_{0U};
    std::string savePath_;
    std::uint8_t saveType_{0};
    std::uint8_t flashCommandState_{0};
    std::uint8_t flashCommand_{0};
    std::uint8_t flashBank_{0};
    std::array<std::uint16_t, 2U> saveProbeOffsets_{};
    std::array<std::uint8_t, 2U> saveProbeValues_{};
    std::uint8_t eepromAddressBits_{6};
    mutable std::size_t eepromReadPosition_{0};
    bool saveDirty_{false};
    bool saveTypeInferred_{false};
    std::array<bool, 4U> soundChannelEnabled_{};
    std::uint32_t registers_[16]{};
    std::uint32_t userStackPointer_{0};
    std::uint32_t userLinkRegister_{0};
    std::uint32_t irqStackPointer_{0};
    std::uint32_t irqLinkRegister_{0};
    std::uint32_t spsrIrq_{0};
    std::uint16_t displayControl_{0};
    std::uint16_t keyInput_{0x03FF};
    std::uint16_t waitingInterruptMask_{0};
    std::uint64_t videoCycles_{0};
    std::uint32_t cpsr_{0x1F};
    bool waitingForFrame_{false};
    bool waitingForInterrupt_{false};
    bool waitingRequiresEnabledInterrupt_{false};
    bool runningInterruptHandler_{false};
    bool loggedUnimplementedInstruction_{false};
    std::uint64_t instructionsExecuted_{0};
    std::uint32_t unimplementedInstructionAddress_{0};
    std::uint32_t unimplementedInstruction_{0};
    std::uint32_t unsupportedSoftwareInterruptAddress_{0};
    std::uint32_t unsupportedSoftwareInterruptNumber_{0};
    bool loggedUnsupportedSoftwareInterrupt_{false};
    bool loaded_{false};
};
} // namespace gba
