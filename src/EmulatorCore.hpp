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
    std::array<std::uint32_t, 5> generalRegisters{};
    std::uint64_t instructionsExecuted{0};
    std::uint32_t unimplementedInstructionAddress{0};
    std::uint32_t unimplementedInstruction{0};
    bool waitingForFrame{false};
    bool hasUnimplementedInstruction{false};
};

class EmulatorCore
{
  public:
    static constexpr std::chrono::microseconds frameDuration{16743};
    static constexpr unsigned screenWidth = 240;
    static constexpr unsigned screenHeight = 160;

    EmulatorCore() = default;
    ~EmulatorCore();
    EmulatorCore(const EmulatorCore&) = delete;
    EmulatorCore& operator=(const EmulatorCore&) = delete;

    [[nodiscard]] bool Load(std::string_view path, std::string_view saveDirectory = {});
    void FlushSave();
    void RunFrame();
    void RunInstructions(std::uint32_t instructionCount);
    void SetKeys(std::uint32_t keys);
    [[nodiscard]] const memory::Vector<std::uint32_t>& Pixels() const;
    [[nodiscard]] unsigned Width() const;
    [[nodiscard]] unsigned Height() const;
    [[nodiscard]] EmulatorCoreDiagnostics Diagnostics() const;

  private:
    [[nodiscard]] std::uint8_t Read8(std::uint32_t address) const;
    [[nodiscard]] std::uint16_t Read16(std::uint32_t address) const;
    [[nodiscard]] std::uint32_t Read32(std::uint32_t address) const;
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
    void ServiceVBlankInterrupt();
    void SwitchProcessorMode(std::uint32_t cpsr);
    [[nodiscard]] bool VBlankInterruptPending() const;
    void LogUnimplementedInstruction(std::uint32_t address, std::uint32_t instruction, bool thumb);
    void HandleSoftwareInterrupt(std::uint32_t number);
    void TriggerDma(std::uint32_t channel);
    void Render();
    void RenderObjects();

    memory::Vector<std::uint8_t> rom_;
    memory::Vector<std::uint32_t> pixels_;
    memory::Vector<std::uint8_t> ewram_;
    memory::Vector<std::uint8_t> iwram_;
    memory::Vector<std::uint8_t> vram_;
    memory::Vector<std::uint8_t> palette_;
    memory::Vector<std::uint8_t> oam_;
    memory::Vector<std::uint8_t> io_;
    memory::Vector<std::uint8_t> saveData_;
    memory::Vector<std::uint8_t> eepromCommand_;
    memory::Vector<std::uint8_t> eepromReadBits_;
    std::string savePath_;
    std::uint8_t saveType_{0};
    std::uint8_t flashCommandState_{0};
    std::uint8_t flashCommand_{0};
    std::uint8_t flashBank_{0};
    std::uint8_t eepromAddressBits_{6};
    mutable std::size_t eepromReadPosition_{0};
    bool saveDirty_{false};
    std::uint32_t registers_[16]{};
    std::uint32_t userStackPointer_{0};
    std::uint32_t userLinkRegister_{0};
    std::uint32_t irqStackPointer_{0};
    std::uint32_t irqLinkRegister_{0};
    std::uint32_t spsrIrq_{0};
    std::uint16_t displayControl_{0};
    std::uint16_t keyInput_{0x03FF};
    std::uint64_t videoCycles_{0};
    std::uint32_t cpsr_{0x1F};
    bool waitingForFrame_{false};
    bool runningInterruptHandler_{false};
    bool loggedUnimplementedInstruction_{false};
    std::uint64_t instructionsExecuted_{0};
    std::uint32_t unimplementedInstructionAddress_{0};
    std::uint32_t unimplementedInstruction_{0};
    bool loaded_{false};
};
} // namespace gba
