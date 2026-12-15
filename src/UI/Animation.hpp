#pragma once

#include "MemoryArena.hpp"
#include "UI/Color.hpp"

#include <cstdint>
#include <string_view>

namespace gba
{
namespace animation
{
// Moves current toward target with frame-rate independent exponential smoothing: after
// 1 / rate seconds about 63% of the remaining distance is covered. Values within a small
// epsilon of the target snap to it so animations settle exactly.
[[nodiscard]] float Approach(float current, float target, float rate, float deltaSeconds);
[[nodiscard]] float Lerp(float from, float to, float amount);
[[nodiscard]] Color Lerp(Color from, Color to, float amount);
// Returns color with its alpha multiplied by opacity.
[[nodiscard]] Color WithOpacity(Color color, float opacity);
// Moves each RGB channel toward white (positive amount) or black (negative amount).
[[nodiscard]] Color Brighten(Color color, float amount);
[[nodiscard]] float EaseOutCubic(float progress);
[[nodiscard]] float EaseInOutCubic(float progress);
[[nodiscard]] float EaseOutBack(float progress);
// A 0..1 wave with the given period in seconds, for pulses and caret blinking.
[[nodiscard]] float Pulse(double timeSeconds, float periodSeconds);
// FNV-1a hash used to derive stable widget identifiers from labels.
[[nodiscard]] std::uint64_t Hash(std::string_view value,
                                 std::uint64_t seed = 14695981039346656037ULL);
} // namespace animation

// Remembers animated values between frames, keyed by widget identifier. Values that are not
// requested for a few frames are forgotten, so widgets that disappear restart from their
// initial value when they come back.
class AnimationStore
{
  public:
    void BeginFrame(float deltaSeconds, bool enabled);
    // Returns the value for id after stepping it toward target. A new id starts at initial.
    [[nodiscard]] float Animate(std::uint64_t id, float target, float rate, float initial);
    [[nodiscard]] float Animate(std::uint64_t id, float target, float rate);
    // Restarts the value for id at value.
    void Reset(std::uint64_t id, float value);
    [[nodiscard]] std::size_t Size() const;
    [[nodiscard]] bool Enabled() const;
    // True while any value requested in the previous frame was still moving.
    [[nodiscard]] bool Active() const;

  private:
    struct Entry
    {
        float value{0.0F};
        std::uint64_t lastFrame{0};
    };
    static constexpr std::uint64_t retainFrames_ = 3;

    memory::UnorderedMap<std::uint64_t, Entry> entries_;
    std::uint64_t frame_{0};
    float deltaSeconds_{0.0F};
    bool enabled_{true};
    bool active_{false};
    bool activeThisFrame_{false};
};
} // namespace gba
