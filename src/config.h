#pragma once

#include <cstdlib>

namespace spotykach {
    // Clock ........................................
    static constexpr uint8_t kPPQN = 48;
    static constexpr uint8_t kPPQNExtern = 4;
    static constexpr uint8_t kExternPPBar = 4 * kPPQNExtern;

    // Buffer
    static constexpr size_t kRecordFade = 192; // 4ms

    // Grain ........................................
    static constexpr size_t kWindowShortSlope = 384;
    static constexpr size_t kWindowSlope = 320; //20ms @ 48K 1x
    static constexpr size_t kWindowHalf = 14; //30ms @ 48k 1x // TODO: set back to 1440
    static constexpr size_t kWindowSize = 2 * kWindowHalf;

    // Slice ........................................
    static constexpr size_t kSliceSlope = 48; //1ms
    static constexpr size_t kSliceMinSize = 2 * kSliceSlope + 1056; //22ms sustain @ 48K 1x

    // LFO ..........................................
    static constexpr float kLFOFreqMin = .001f;
    static constexpr float kLFOFreqRange = 32.99f;

    // Overdub ......................................
    static constexpr float kDefaultFeedback = 0.95f; //-3db at -60...0dB scale

    // Drift .........................................
    static constexpr float kDriftStartOffsetL1  = .08f;
    static constexpr float kDriftStartOffsetL2  = .15f;
    static constexpr float kDriftStartKofL1     = 1.42f;
    static constexpr float kDriftStartKofL2     = 1.85f;
    static constexpr float kDriftSizeKofL1      = .62f;
    static constexpr float kDriftSizeKofL2      = .38f;

    // Slice points ..................................
    static constexpr uint8_t kMaxSlicePointCount = 8; // TODO: set back to 32
}