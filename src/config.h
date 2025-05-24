#pragma once

#include <cstdlib>

namespace spotykach {
    static constexpr uint8_t kPPQN = 48;
    static constexpr uint8_t kPPQNExtern = 4;
    static constexpr uint8_t kExternPPBar = 4 * kPPQNExtern;

    static constexpr size_t kWindowSlope = 960; //20ms @ 48K 1x
    static constexpr size_t kWindowHalf = 1440; //30ms @ 48k 1x
    static constexpr size_t kWindowSize = 2 * kWindowHalf;

    static constexpr size_t kSliceSlope = 192;
    static constexpr size_t kSliceMinSize = 2 * kSliceSlope + 1056; //22ms sustain @ 48K 1x

    static constexpr size_t kBufMinLength = 48000; //1s @ 48K 1x

    static constexpr float kLFOFreqMin = .01f;
    static constexpr float kLFOFreqRange = 4.99f;

    static constexpr float kDefaultFeedback = 0.891; //-0.5dB
}