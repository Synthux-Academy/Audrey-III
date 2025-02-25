#pragma once

#include <cstdlib>

namespace spotykach {
    static constexpr size_t kWindowSlope = 240;
    static constexpr size_t kWindowHalf = 480;
    static constexpr size_t kWindowSize = 2 * kWindowHalf;

    static constexpr size_t kBufferSlope = kWindowHalf;

    static constexpr float kLFOFreqMin = .5f;
    static constexpr float kLFOFreqRange = 15.5f;
}