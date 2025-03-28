#pragma once

#include <array>
#include "event.h"

namespace spotykach {

class Drifter {
public:
    static const uint8_t kOmniLayer = 0xff;

    Drifter() = default;
    ~Drifter() = default;

    float start(const uint8_t layer_idx) const { _start[layer_idx]; }
    void set_start(const float start);

    float length(const uint8_t layer_idx) const { _length[layer_idx]; }
    void set_length(const float length);

    void trigger(const Event* event, const uint8_t layer_idx = kOmniLayer);

private:
    static const uint8_t kLayerCount = 4;

    std::array<float, kLayerCount> _start;
    std::array<float, kLayerCount> _length;
};

};
