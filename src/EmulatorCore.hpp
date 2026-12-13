#pragma once

#include "MemoryArena.hpp"

#include <chrono>
#include <cstdint>
#include <string_view>

namespace gba
{
class EmulatorCore
{
  public:
    static constexpr std::chrono::microseconds frameDuration{16743};
    static constexpr unsigned screenWidth = 240;
    static constexpr unsigned screenHeight = 160;

    EmulatorCore() = default;
    EmulatorCore(const EmulatorCore&) = delete;
    EmulatorCore& operator=(const EmulatorCore&) = delete;

    [[nodiscard]] bool Load(std::string_view path);
    void RunFrame();
    void SetKeys(std::uint32_t keys);
    [[nodiscard]] const memory::Vector<std::uint32_t>& Pixels() const;
    [[nodiscard]] unsigned Width() const;
    [[nodiscard]] unsigned Height() const;

  private:
    [[nodiscard]] std::uint8_t Read8(std::uint32_t address) const;
    [[nodiscard]] std::uint16_t Read16(std::uint32_t address) const;
    [[nodiscard]] std::uint32_t Read32(std::uint32_t address) const;
    void Write8(std::uint32_t address, std::uint8_t value);
    void Write16(std::uint32_t address, std::uint16_t value);
    void Write32(std::uint32_t address, std::uint32_t value);
    void StepArm();
    void StepThumb();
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
    std::uint32_t registers_[16]{};
    std::uint16_t displayControl_{0};
    std::uint16_t keyInput_{0x03FF};
    std::uint32_t cpsr_{0x1F};
    bool waitingForFrame_{false};
    bool loggedUnimplementedInstruction_{false};
    bool loaded_{false};
};
} // namespace gba
