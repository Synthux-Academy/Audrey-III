#include "drifter.h"
#include <cstring>

using namespace spotykach;

Drifter::Drifter(Generator& gen, Dispatcher<Generator::kVoxCount>& dis):
_generator  { gen },
_dispatcher { dis } 
{
    std::memset(_event.data(), 0, sizeof(Event) * kLayerCount);
    _start.fill(0.f);
    _length.fill(1.f);
    _vox_to_layer.fill(kNone);
    _layer_to_vox.fill(kNone);
};

void Drifter::layer(const Event* event, const uint8_t vox_idx) {
    for (uint8_t l = 0; l < kLayerCount; l++) {
        if (vox_idx == kAnyVox || _vox_to_layer[vox_idx] == l) {
            auto& e = _event[l];
            e.on = event->on;
            e.sustain = event->sustain;
            e.p1 = _start[l];
            e.p1_on = true;
            e.p2 = _length[l];
            e.p2_on = true;
            e.hold = l == 0; // always hold the first layer
            auto vox = _dispatcher.event_on(&e);
            _vox_to_layer[vox] = l;
            _layer_to_vox[l] = vox;
            Expose::values().vox[vox] = 1;
            Expose::values().layer[_vox_to_layer[vox]] = 1;
        }
        else {
            _event[l].on = false;
        }
    }
};

float __start_at_idx(const float start, const uint8_t idx)
{
    if (idx == 1) return 1.1f * start;
    if (idx == 2) return 1.45f * start;
    return start;
}

void Drifter::set_start(const float value) 
{
    for (auto i = 0; i < Generator::kVoxCount; i++) {
        _start[i] = __start_at_idx(value, i);
        _generator.set_vox_start(_start[i], i);
    }
};

void Drifter::set_start_offset(const float value)
{
    for (auto i = 0; i < Generator::kVoxCount - 1; i++) {
        _generator.set_vox_start_offset(__start_at_idx(value, i), i);
    }
}

float __size_at_idx(const float size, const uint8_t idx)
{
    if (idx == 1) return 0.5 * size;
    if (idx == 2) return 0.3 * size;
    return size;
}

void Drifter::set_size(const float size) 
{
    for (auto i = 0; i < Generator::kVoxCount - 1; i++) {
        _length[i] = __size_at_idx(size, i);
        _generator.set_vox_size(size, i);
    }
};

void Drifter::set_size_offset(const float offset) 
{
    for (auto i = 0; i < Generator::kVoxCount - 1; i++) {
        _generator.set_vox_size_offset(offset, i);
    }
};
