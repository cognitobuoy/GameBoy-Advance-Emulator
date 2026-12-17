#pragma once

#include "MemoryArena.hpp"

#include <array>
#include <chrono>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace gba
{
// Whether cartridge save writes reach the disk. Discard runs a game without creating or changing
// its save file, for previews such as library thumbnails.
enum class SaveMode : std::uint8_t
{
    Persist,
    Discard
};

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

    [[nodiscard]] bool Load(std::string_view path, std::string_view saveDirectory = {},
                            SaveMode saveMode = SaveMode::Persist);
    [[nodiscard]] bool Unload();
    void FlushSave();
    // Captures the whole emulated machine, including cartridge save memory, as a checkpoint that
    // LoadState can return to. Returns an empty buffer when no game is loaded.
    [[nodiscard]] memory::Vector<std::uint8_t> SaveState() const;
    // Returns the machine to a checkpoint taken from the same ROM by this version of the
    // emulator. A damaged state, or one from another ROM or version, leaves the machine unchanged
    // and returns false.
    [[nodiscard]] bool LoadState(std::span<const std::uint8_t> state);
    // File versions of SaveState and LoadState. Saving replaces the file only once the new
    // state is completely written.
    [[nodiscard]] bool SaveStateFile(std::string_view path) const;
    [[nodiscard]] bool LoadStateFile(std::string_view path);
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
    [[nodiscard]] std::uint32_t ReadCpuHalfword(std::uint32_t address) const;
    [[nodiscard]] std::int32_t ReadCpuSignedHalfword(std::uint32_t address) const;
    void Write8(std::uint32_t address, std::uint8_t value);
    void Write16(std::uint32_t address, std::uint16_t value);
    void Write32(std::uint32_t address, std::uint32_t value);
    [[nodiscard]] std::uint8_t ReadCartridgeSave(std::uint32_t address) const;
    void WriteCartridgeSave(std::uint32_t address, std::uint8_t value);
    [[nodiscard]] std::uint16_t ReadEepromBit() const;
    void WriteEepromBit(std::uint16_t value);
    [[nodiscard]] std::uint32_t AccessCycles(std::uint32_t address, std::uint32_t width,
                                             bool sequential) const;
    [[nodiscard]] std::uint32_t FetchCycles(std::uint32_t address, std::uint32_t width) const;
    void AddDataCycles(std::uint32_t address, std::uint32_t width, std::uint32_t count = 1U);
    [[nodiscard]] std::uint32_t StepCpu();
    void StepArm();
    void StepThumb();
    void AdvanceVideoCycles(std::uint32_t cycles);
    [[nodiscard]] std::uint32_t CyclesUntilNextEvent() const;
    void AdvanceTimers(std::uint32_t cycles);
    [[nodiscard]] std::uint32_t AdvanceTimer(std::size_t timer, std::uint32_t ticks);
    void EnterIrqException();
    void SwitchProcessorMode(std::uint32_t cpsr);
    [[nodiscard]] std::uint32_t SavedStatus() const;
    void SetSavedStatus(std::uint32_t value);
    [[nodiscard]] std::uint32_t UserRegister(std::uint32_t index) const;
    void SetUserRegister(std::uint32_t index, std::uint32_t value);
    [[nodiscard]] bool InterruptPending() const;
    void LogUnimplementedInstruction(std::uint32_t address, std::uint32_t instruction, bool thumb);
    void HandleSoftwareInterrupt(std::uint32_t number);
    // Does a BIOS call's work and adds its estimated cycle cost to pendingCycles_.
    void RunSoftwareInterrupt(std::uint32_t number);
    void DecompressHuffman(std::uint32_t source, std::uint32_t destination);
    void TriggerDma(std::uint32_t channel, DmaEvent event = DmaEvent::Immediate);
    void ReloadAffineReference(std::size_t background, std::size_t coordinate);
    void RenderScanline(std::uint32_t line);
    // One scanline of the object layer, before it is combined with the backgrounds.
    struct ObjectLine
    {
        // 15-bit BGR colors; bit 15 marks pixels no object covers.
        std::array<std::uint16_t, screenWidth> color{};
        std::array<std::uint8_t, screenWidth> priority{};
        std::array<bool, screenWidth> semiTransparent{};
        // Pixels covered by an object-window sprite.
        std::array<bool, screenWidth> window{};
    };
    void RenderObjects(std::uint32_t line, ObjectLine& objects) const;
    [[nodiscard]] std::uint16_t RawIo16(std::uint32_t offset) const;
    [[nodiscard]] std::uint32_t RawIo32(std::uint32_t offset) const;
    [[nodiscard]] bool IsEepromAddress(std::uint32_t address) const;
    void MarkSaveDirty();
    // Visits every field a checkpoint holds, in file order, so saving and loading share one list.
    // Core is EmulatorCore when loading and const EmulatorCore when saving. Fields added in later
    // format versions are visited only for checkpoints of those versions.
    template <typename Archive, typename Core>
    static void VisitState(Archive& archive, Core& core, std::uint32_t version);
    // Whether loaded state fits the machine: buffer sizes, save chip, and the indexes it uses.
    [[nodiscard]] bool StateIsConsistent() const;
    // Identifies the ROM a checkpoint belongs to. Computed on first use and kept until unload.
    [[nodiscard]] std::uint64_t RomHash() const;
    [[nodiscard]] std::uint8_t ReadSoundRegister(std::uint32_t offset) const;
    void WriteSoundRegister(std::uint32_t offset, std::uint8_t value);
    [[nodiscard]] bool SoundChannelDacEnabled(std::size_t channel) const;
    [[nodiscard]] std::uint32_t SoundChannelPeriod(std::size_t channel) const;
    [[nodiscard]] std::int32_t SoundChannelLevel(std::size_t channel) const;
    void TriggerSoundChannel(std::size_t channel);
    void ClockFrameSequencer();
    void ClockDirectSound(std::size_t timer, std::uint32_t overflows);
    void AdvanceAudio(std::uint32_t cycles);
    void AdvanceSoundChannels(std::uint32_t cycles);
    void EmitAudioSample();

    // Fields are grouped by alignment (8, 4, 2, then 1 byte) to avoid padding.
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
    memory::Vector<std::uint8_t> bios_;
    std::string savePath_;
    std::array<std::size_t, 2U> soundFifoRead_{};
    std::array<std::size_t, 2U> soundFifoWrite_{};
    std::array<std::size_t, 2U> soundFifoCount_{};
    std::uint64_t audioSampleRemainder_{0U};
    std::uint64_t videoCycles_{0};
    std::uint64_t instructionsExecuted_{0};
    mutable std::size_t eepromReadPosition_{0};
    mutable std::uint64_t romHash_{0};

    std::uint32_t registers_[16]{};
    // Registers of inactive processor modes. Banks are indexed by BankIndex(): user/system,
    // FIQ, IRQ, supervisor, abort, and undefined. The active mode's values live in registers_.
    std::array<std::uint32_t, 6U> bankedStackPointer_{};
    std::array<std::uint32_t, 6U> bankedLinkRegister_{};
    std::array<std::uint32_t, 6U> savedStatus_{};
    std::array<std::uint32_t, 5U> userHighRegisters_{};
    std::array<std::uint32_t, 5U> fiqHighRegisters_{};
    std::uint32_t cpsr_{0x1F};
    std::uint32_t biosLatch_{0};
    std::uint32_t pendingCycles_{0};
    std::uint32_t dmaStallCycles_{0};
    std::uint32_t intrWaitReturnAddress_{0};
    std::uint32_t intrWaitMode_{0};
    // Time a long BIOS call still takes after its work is done. It passes while the CPU waits at
    // the call's return address in the call's mode; interrupts taken meanwhile resume it.
    std::uint32_t biosBusyCycles_{0};
    std::uint32_t biosBusyReturnAddress_{0};
    std::uint32_t biosBusyMode_{0};
    std::uint32_t unimplementedInstructionAddress_{0};
    std::uint32_t unimplementedInstruction_{0};
    std::uint32_t unsupportedSoftwareInterruptAddress_{0};
    std::uint32_t unsupportedSoftwareInterruptNumber_{0};
    std::array<std::array<std::int32_t, 2U>, 2U> affineReference_{};
    // DMA source and destination counters, latched when a channel's enable bit goes 0 -> 1.
    std::array<std::uint32_t, 4U> dmaSource_{};
    std::array<std::uint32_t, 4U> dmaDestination_{};
    // PSG state: length counters, envelope volumes and timers, cycles until each channel's
    // next waveform step, and the waveform position (duty step or wave RAM digit).
    std::array<std::uint32_t, 4U> soundLength_{};
    std::array<std::uint32_t, 4U> soundTimer_{};
    std::array<std::uint32_t, 4U> soundPosition_{};
    std::uint32_t sweepShadowFrequency_{0};
    std::uint32_t frameSequencerCycles_{0};
    std::uint32_t saveIdleFrames_{0};
    std::uint32_t saveDirtyFrames_{0};

    std::array<std::uint16_t, 4U> timerCounter_{};
    std::array<std::uint16_t, 4U> timerPrescalerPhase_{};
    std::array<std::uint16_t, 2U> saveProbeOffsets_{};
    std::uint16_t noiseLfsr_{0x4000U};
    std::uint16_t displayControl_{0};
    std::uint16_t keyInput_{0x03FF};
    std::uint16_t intrWaitMask_{0};

    std::array<std::uint8_t, 4U> soundVolume_{};
    std::array<std::uint8_t, 4U> soundEnvelopeTimer_{};
    std::array<std::uint8_t, 32U> waveRam_{};
    std::array<std::array<std::int8_t, 32U>, 2U> soundFifo_{};
    std::array<std::int8_t, 2U> directSoundSample_{};
    std::array<bool, 4U> soundChannelEnabled_{};
    std::array<std::uint8_t, 2U> saveProbeValues_{};
    std::uint8_t sweepTimer_{0};
    std::uint8_t frameSequencerStep_{0};
    std::uint8_t saveType_{0};
    std::uint8_t flashCommandState_{0};
    std::uint8_t flashCommand_{0};
    std::uint8_t flashBank_{0};
    std::uint8_t eepromAddressBits_{6};
    bool noiseOutputHigh_{false};
    bool saveDirty_{false};
    bool saveTypeInferred_{false};
    bool intrWaitActive_{false};
    bool halted_{false};
    bool frameComplete_{false};
    bool loggedUnimplementedInstruction_{false};
    bool loggedUnsupportedSoftwareInterrupt_{false};
    bool loaded_{false};
    bool persistSave_{true};
    mutable bool romHashValid_{false};
};
} // namespace gba
