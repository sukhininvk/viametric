#pragma once

#include <algorithm>
#include <array>

namespace viametric
{
struct FrameTiming
{
    std::array<float, 120> milliseconds{};
    float framesPerSecond = 0;

    void Record(float deltaSeconds, float fps)
    {
        std::shift_left(milliseconds.begin(), milliseconds.end(), 1);
        milliseconds.back() = deltaSeconds * 1000.0f;
        framesPerSecond = fps;
    }
};
} // namespace viametric
