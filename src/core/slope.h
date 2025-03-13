#pragma once

#include <cstdlib>

namespace bleeptools {
    static constexpr size_t kWindowSlope = 240;
    static constexpr size_t kWindowHalf = 480;
    static constexpr size_t kWindowSize = 2 * kWindowHalf;

    static constexpr size_t kBufferSlope = kWindowHalf;
}
