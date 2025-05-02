#pragma once

#include <cstdlib>

namespace spotykach {
    static constexpr size_t kWindowSlope = 960; //960
    static constexpr size_t kWindowHalf = 1440; //1440
    static constexpr size_t kWindowSize = 2 * kWindowHalf;

    static constexpr size_t kSliceSlope = 192;

    static constexpr float kLFOFreqMin = .01f;
    static constexpr float kLFOFreqRange = 15.99f;
}