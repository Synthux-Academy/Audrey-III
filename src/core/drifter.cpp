#include "drifter.h"
#include <cstring>
#include "expose.h"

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

float __start_at_idx(const float start, const uint8_t layer_idx)
{
    if (layer_idx == 1) return 1.1f * start;
    if (layer_idx == 2) return 1.45f * start;
    return start;
}

void Drifter::set_start(const float value) 
{
    for (auto i = 0; i < kLayerCount; i++) {
        auto vox_idx = _layer_to_vox[i];
        if (vox_idx == kNone) continue;
        _start[i] = __start_at_idx(value, i);
        _generator.set_vox_start(_start[vox_idx], vox_idx);
    }
};

void Drifter::set_start_offset(const float value)
{
    for (auto i = 0; i < kLayerCount; i++) {
        if (_layer_to_vox[i] == kNone) continue;
        _generator.set_vox_start_offset(__start_at_idx(value, i), _layer_to_vox[i]);
    }
}

float __size_at_idx(const float size, const uint8_t layer_idx)
{
    if (layer_idx == 1) return .62f * size;
    if (layer_idx == 2) return .38f * size;
    return size;
}

void Drifter::set_size(const float size) 
{
    for (auto i = 0; i < kLayerCount; i++) {
        if (_layer_to_vox[i] == kNone) continue;
        _length[i] = __size_at_idx(size, i);
        _generator.set_vox_size(size, _layer_to_vox[i]);
    }
};

void Drifter::set_size_offset(const float offset) 
{
    for (auto i = 0; i < kLayerCount; i++) {
        if (_layer_to_vox[i] == kNone) continue;
        _generator.set_vox_size_offset(offset, _layer_to_vox[i]);
    }
};
