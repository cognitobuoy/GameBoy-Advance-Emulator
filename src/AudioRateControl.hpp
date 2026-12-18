#pragma once

#include "MemoryArena.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace gba
{
// The emulator makes each frame's audio on its own frame timer, but the sound card plays it on
// its own clock. The two never match exactly, and frames arrive unevenly, so a fixed queue slowly
// drains (gaps) or overfills (dropped audio). Dynamic rate control keeps the host queue near a
// target length by playing each frame's samples very slightly faster or slower.

// The most the playback rate is changed, as a fraction: half a percent is too little to hear.
inline constexpr double maximumAudioRateAdjustment = 0.005;

// Output frames to make per input frame, given how many frames the host has queued: above 1 when
// the queue is short of its target, below 1 when it is over.
[[nodiscard]] double AudioRateFor(std::size_t queuedFrames, std::size_t targetFrames);

// Resamples interleaved 16-bit stereo by linear interpolation. It keeps the last input frame
// and the fractional read position between calls, so consecutive chunks join without clicks.
class AudioResampler
{
  public:
    // Appends `input` resampled to about `ratio` output frames per input frame to `output`.
    void Resample(std::span<const std::int16_t> input, double ratio,
                  memory::Vector<std::int16_t>& output);
    void Reset();

  private:
    // Read position in input frames, where 0 is the last frame of the previous chunk.
    double position_{0.0};
    std::array<std::int16_t, 2> previous_{};
};
} // namespace gba
