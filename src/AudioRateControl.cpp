#include "AudioRateControl.hpp"

#include <algorithm>
#include <cmath>

namespace gba
{
double AudioRateFor(std::size_t queuedFrames, std::size_t targetFrames)
{
    if (targetFrames == 0U)
    {
        return 1.0;
    }
    const auto target = static_cast<double>(targetFrames);
    const auto error = std::clamp((target - static_cast<double>(queuedFrames)) / target, -1.0, 1.0);
    return 1.0 + maximumAudioRateAdjustment * error;
}

void AudioResampler::Resample(std::span<const std::int16_t> input, double ratio,
                              memory::Vector<std::int16_t>& output)
{
    const auto inputFrames = input.size() / 2U;
    if (inputFrames == 0U || ratio <= 0.0)
    {
        return;
    }
    const auto step = 1.0 / ratio;
    // Frame 0 is the previous chunk's last frame and frame k is input frame k - 1, so every
    // position below inputFrames has a frame on each side to interpolate between.
    const auto frameAt = [&](std::size_t index, std::size_t channel)
    {
        return index == 0U ? static_cast<double>(previous_[channel])
                           : static_cast<double>(input[(index - 1U) * 2U + channel]);
    };
    output.reserve(output.size() +
                   (static_cast<std::size_t>(static_cast<double>(inputFrames) * ratio) + 2U) * 2U);
    const auto end = static_cast<double>(inputFrames);
    while (position_ < end)
    {
        const auto index = static_cast<std::size_t>(position_);
        const auto fraction = position_ - static_cast<double>(index);
        for (std::size_t channel = 0U; channel < 2U; ++channel)
        {
            const auto value = frameAt(index, channel) +
                               (frameAt(index + 1U, channel) - frameAt(index, channel)) * fraction;
            output.push_back(static_cast<std::int16_t>(std::lround(value)));
        }
        position_ += step;
    }
    position_ -= end;
    previous_ = {input[(inputFrames - 1U) * 2U], input[(inputFrames - 1U) * 2U + 1U]};
}

void AudioResampler::Reset()
{
    position_ = 0.0;
    previous_ = {};
}
} // namespace gba
