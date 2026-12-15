#include "UI/Animation.hpp"

#include <algorithm>
#include <cmath>

namespace gba
{
namespace animation
{
float Approach(float current, float target, float rate, float deltaSeconds)
{
    if (rate <= 0.0F || deltaSeconds <= 0.0F)
    {
        return rate <= 0.0F ? target : current;
    }
    const float factor = 1.0F - std::exp(-rate * deltaSeconds);
    const float next = current + (target - current) * factor;
    constexpr float settleEpsilon = 0.001F;
    return std::abs(target - next) < settleEpsilon ? target : next;
}

float Lerp(float from, float to, float amount)
{
    return from + (to - from) * amount;
}

Color Lerp(Color from, Color to, float amount)
{
    return {Lerp(from.r, to.r, amount), Lerp(from.g, to.g, amount), Lerp(from.b, to.b, amount),
            Lerp(from.a, to.a, amount)};
}

Color WithOpacity(Color color, float opacity)
{
    color.a *= std::clamp(opacity, 0.0F, 1.0F);
    return color;
}

Color Brighten(Color color, float amount)
{
    const Color target =
        amount >= 0.0F ? Color{1.0F, 1.0F, 1.0F, color.a} : Color{0.0F, 0.0F, 0.0F, color.a};
    return Lerp(color, target, std::clamp(std::abs(amount), 0.0F, 1.0F));
}

float EaseOutCubic(float progress)
{
    const float inverse = 1.0F - std::clamp(progress, 0.0F, 1.0F);
    return 1.0F - inverse * inverse * inverse;
}

float EaseInOutCubic(float progress)
{
    const float t = std::clamp(progress, 0.0F, 1.0F);
    if (t < 0.5F)
    {
        return 4.0F * t * t * t;
    }
    const float inverse = -2.0F * t + 2.0F;
    return 1.0F - inverse * inverse * inverse * 0.5F;
}

float EaseOutBack(float progress)
{
    constexpr float overshoot = 1.70158F;
    constexpr float overshootPlusOne = overshoot + 1.0F;
    const float t = std::clamp(progress, 0.0F, 1.0F) - 1.0F;
    return 1.0F + overshootPlusOne * t * t * t + overshoot * t * t;
}

float Pulse(double timeSeconds, float periodSeconds)
{
    if (periodSeconds <= 0.0F)
    {
        return 1.0F;
    }
    constexpr double tau = 6.283185307179586;
    const double phase = std::fmod(timeSeconds, static_cast<double>(periodSeconds)) /
                         static_cast<double>(periodSeconds);
    return static_cast<float>(0.5 - 0.5 * std::cos(phase * tau));
}

std::uint64_t Hash(std::string_view value, std::uint64_t seed)
{
    constexpr std::uint64_t prime = 1099511628211ULL;
    std::uint64_t hash = seed;
    for (const char character : value)
    {
        hash ^= static_cast<std::uint8_t>(character);
        hash *= prime;
    }
    return hash;
}
} // namespace animation

void AnimationStore::BeginFrame(float deltaSeconds, bool enabled)
{
    ++frame_;
    deltaSeconds_ = std::clamp(deltaSeconds, 0.0F, 0.25F);
    enabled_ = enabled;
    active_ = activeThisFrame_;
    activeThisFrame_ = false;
    if (frame_ % 60U == 0U)
    {
        std::erase_if(entries_, [this](const auto& entry)
                      { return frame_ - entry.second.lastFrame > retainFrames_; });
    }
}

float AnimationStore::Animate(std::uint64_t id, float target, float rate, float initial)
{
    auto [position, inserted] = entries_.try_emplace(id, Entry{initial, frame_});
    auto& entry = position->second;
    if (!inserted && frame_ - entry.lastFrame > retainFrames_)
    {
        entry.value = initial;
    }
    entry.lastFrame = frame_;
    entry.value = enabled_ ? animation::Approach(entry.value, target, rate, deltaSeconds_) : target;
    if (entry.value != target)
    {
        activeThisFrame_ = true;
    }
    return entry.value;
}

float AnimationStore::Animate(std::uint64_t id, float target, float rate)
{
    return Animate(id, target, rate, target);
}

void AnimationStore::Reset(std::uint64_t id, float value)
{
    entries_.insert_or_assign(id, Entry{value, frame_});
}

std::size_t AnimationStore::Size() const
{
    return entries_.size();
}

bool AnimationStore::Enabled() const
{
    return enabled_;
}

bool AnimationStore::Active() const
{
    return active_;
}
} // namespace gba
