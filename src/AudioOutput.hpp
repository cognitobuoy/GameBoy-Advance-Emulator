#pragma once

#include "MemoryArena.hpp"

#include <cstdint>
#include <span>

namespace gba
{
class AudioOutput
{
  public:
    AudioOutput();
    ~AudioOutput();
    AudioOutput(const AudioOutput&) = delete;
    AudioOutput& operator=(const AudioOutput&) = delete;

    void Submit(std::span<const std::int16_t> interleavedStereoSamples);
    void Stop();

  private:
    struct Impl;
    memory::UniquePtr<Impl> impl_;
};
} // namespace gba
