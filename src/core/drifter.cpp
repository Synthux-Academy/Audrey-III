#include "drifter.h"
#include <cstring>

using namespace spotykach;

Drifter::Drifter() {
    std::memset(_event.data(), 0, sizeof(Event) * kLayerCount);
    _start.fill(0.f);
    _length.fill(1.f);
};

void Drifter::layer(const Event* event, const uint8_t layer_idx) {
    for (uint8_t l = 0; l < kLayerCount; l++) {
        if (layer_idx == kOmniLayer || layer_idx == l) {
            auto& e = _event[l];
            e.on = event->on;
            e.one_shot = event->one_shot;
            e.p1 = _start[l];
            e.p1_on = true;
            e.p2 = _length[l];
            e.p2_on = true;
        }
        else {
            _event[l].on = false;
        }
    }
};

void Drifter::set_drift(const float start) {
    _start[0] = 0;
    _start[1] = .1f + .3f * start;
    _start[2] = .2f + .4f * start;
    _start[3] = .3f + .6f * start;
};

void Drifter::set_length(const float length) {
    _length[0] = length;
    _length[1] = 0.5 * length;
    _length[2] = 0.3 * length;
    _length[3] = 0.15 * length;
};
