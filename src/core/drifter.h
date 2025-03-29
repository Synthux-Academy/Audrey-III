#pragma once

#include <array>
#include <functional>
#include "event.h"

namespace spotykach {

class Drifter {
public:
    static const uint8_t kLayerCount = 4;
    static const uint8_t kOmniLayer = 0xff;

    Drifter();
    ~Drifter() = default;

    float start(const uint8_t layer_idx) const { return _start[layer_idx]; }
    void set_start(const float start);

    float length(const uint8_t layer_idx) const { return _length[layer_idx]; }
    void set_length(const float length);

    const Event* event(const uint8_t idx) const { return &(_event[idx]); };
    void layer(const Event* event, const uint8_t layer_idx = kOmniLayer);

private:
    std::array<Event, kLayerCount> _event;
    std::array<float, kLayerCount> _start;
    std::array<float, kLayerCount> _length;
};

};
