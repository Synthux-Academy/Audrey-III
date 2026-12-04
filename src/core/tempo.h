#pragma once

#include <array>
#include <algorithm>
#include <cstdint>
#include "nocopy.h"

namespace synthux {

class Tempo {
public:
    static constexpr auto kMax = 250.f;
    static constexpr auto kMin = 20.f;
    // Taps further apart than one beat at the lowest tempo start over
    static constexpr uint32_t kMaxTapIntervalMs = static_cast<uint32_t>(60000.f / kMin);

    static float abs_to_norm(const float abs)
    {
        return (abs - kMin) / (kMax - kMin);
    }

    Tempo();
    ~Tempo() = default;

    void set_norm(const float value) { 
        _bpm = kMin + std::clamp(value, 0.f, 1.f) * (kMax - kMin);
    }
    float bpm() const { return _bpm; }

    void tap();

private:
    NOCOPY(Tempo)

    std::array<size_t, 4> _times;
    size_t _prev_time;
    float _avg;
    float _bpm;
    uint8_t _pointer;
    bool _full;
};

};
