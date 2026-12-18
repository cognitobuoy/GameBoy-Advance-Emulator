#include <catch2/catch_test_macros.hpp>

#include "AudioRateControl.hpp"

#include <cstdint>
#include <cstdlib>

namespace
{
[[nodiscard]] gba::memory::Vector<std::int16_t> Ramp(std::size_t frames, std::int16_t start)
{
    gba::memory::Vector<std::int16_t> samples;
    for (std::size_t frame = 0U; frame < frames; ++frame)
    {
        const auto value = static_cast<std::int16_t>(start + static_cast<std::int16_t>(frame));
        samples.push_back(value);
        samples.push_back(static_cast<std::int16_t>(-value));
    }
    return samples;
}
} // namespace

TEST_CASE("Audio rate control speeds up a short queue and slows down a long one")
{
    CHECK(gba::AudioRateFor(3000U, 3000U) == 1.0);
    CHECK(gba::AudioRateFor(1500U, 3000U) > 1.0);
    CHECK(gba::AudioRateFor(4500U, 3000U) < 1.0);
    // The change is capped, so the pitch never moves by an audible amount.
    CHECK(gba::AudioRateFor(0U, 3000U) == 1.0 + gba::maximumAudioRateAdjustment);
    CHECK(gba::AudioRateFor(100000U, 3000U) == 1.0 - gba::maximumAudioRateAdjustment);
    CHECK(gba::AudioRateFor(10U, 0U) == 1.0);
}

TEST_CASE("Audio resampler keeps the stream continuous")
{
    SECTION("a unit ratio passes samples through one frame late")
    {
        gba::AudioResampler resampler;
        gba::memory::Vector<std::int16_t> output;
        resampler.Resample(Ramp(4U, 10), 1.0, output);
        resampler.Resample(Ramp(4U, 14), 1.0, output);
        // The first frame comes from the (silent) previous chunk, then the ramp follows.
        REQUIRE(output.size() == 16U);
        CHECK(output[0] == 0);
        for (std::size_t frame = 1U; frame < 8U; ++frame)
        {
            CHECK(output[frame * 2U] == static_cast<std::int16_t>(9U + frame));
            CHECK(output[frame * 2U + 1U] ==
                  static_cast<std::int16_t>(-(9 + static_cast<int>(frame))));
        }
    }

    SECTION("a faster or slower rate changes the frame count over many chunks")
    {
        for (const double ratio :
             {1.0 + gba::maximumAudioRateAdjustment, 1.0 - gba::maximumAudioRateAdjustment})
        {
            gba::AudioResampler resampler;
            gba::memory::Vector<std::int16_t> output;
            constexpr std::size_t chunks = 100U;
            constexpr std::size_t framesPerChunk = 738U;
            for (std::size_t chunk = 0U; chunk < chunks; ++chunk)
            {
                resampler.Resample(Ramp(framesPerChunk, 0), ratio, output);
            }
            const auto expected = static_cast<double>(chunks * framesPerChunk) * ratio;
            CHECK(std::abs(static_cast<double>(output.size() / 2U) - expected) <= 2.0);
        }
    }

    SECTION("interpolated samples lie between their neighbours")
    {
        gba::AudioResampler resampler;
        gba::memory::Vector<std::int16_t> output;
        resampler.Resample(Ramp(200U, 1000), 1.0 + gba::maximumAudioRateAdjustment, output);
        // Frames 0 and 1 cross the jump from the silent previous frame to the ramp.
        for (std::size_t frame = 3U; frame < output.size() / 2U; ++frame)
        {
            const auto step = output[frame * 2U] - output[(frame - 1U) * 2U];
            CHECK(step >= 0);
            CHECK(step <= 1);
        }
    }
}
