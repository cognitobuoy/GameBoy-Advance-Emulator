#pragma once

#include "MemoryArena.hpp"

#include <chrono>
#include <cstdint>
#include <string_view>

struct mCore;

namespace gba
{
class EmulatorCore
{
  public:
    static constexpr std::chrono::microseconds frameDuration{16743};
    EmulatorCore() = default;
    ~EmulatorCore();
    EmulatorCore(const EmulatorCore&) = delete;
    EmulatorCore& operator=(const EmulatorCore&) = delete;

    [[nodiscard]] bool Load(std::string_view path);
    void RunFrame();
    void SetKeys(std::uint32_t keys);
    [[nodiscard]] const memory::Vector<std::uint32_t>& Pixels() const;
    [[nodiscard]] unsigned Width() const;
    [[nodiscard]] unsigned Height() const;

  private:
    ::mCore* core_{nullptr};
    memory::Vector<std::uint32_t> pixels_;
    unsigned width_{0};
    unsigned height_{0};
};
} // namespace gba
