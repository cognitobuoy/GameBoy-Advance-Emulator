#pragma once

namespace gba
{
struct Color
{
    float r;
    float g;
    float b;
    float a{1.0F};

    [[nodiscard]] bool operator==(const Color&) const = default;
};
} // namespace gba
