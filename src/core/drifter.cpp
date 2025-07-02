#include "drifter.h"
#include <cstring>
#include "expose.h"

using namespace spotykach;

Drifter::Drifter(Generator& gen, Dispatcher<Generator::kVoxCount>& dis):
_generator  { gen },
_dispatcher { dis } 
{
    std::memset(_event.data(), 0, sizeof(Event) * kLayerCount);
    for (auto& e: _event) {
        e.p1 = 0.f;
        e.p2 = 1.f;
        e.p1_on = true;
        e.p2_on = true;
    }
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

            if (vox_idx != kAnyVox) {
                _vox_to_layer[vox_idx] = kNone;
                _layer_to_vox[l] = kNone;
                _dispatcher.vox_off(vox_idx);
            }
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

void Drifter::set_start(float start) 
{
    for (auto l = 0; l < kLayerCount; l++) {
        _event[l].p1 = __start_at_idx(start, l);
    }
    for (auto i = 0; i < Generator::kVoxCount; i++) {
        if (_vox_to_layer[i] != kNone) {
            _generator.set_vox_start(_event[_vox_to_layer[i]].p1, i);
        }
        else {
            _generator.set_vox_start(start, i);
        }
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

void Drifter::set_size(float size) 
{
    for (auto l = 0; l < kLayerCount; l++) {
        _event[l].p2 = __size_at_idx(size, l); 
    }
    for (auto i = 0; i < Generator::kVoxCount; i++) {
        if (_vox_to_layer[i] != kNone) {
            _generator.set_vox_size(_event[_vox_to_layer[i]].p2, i);
        }
        else {
            _generator.set_vox_size(size, i); 
        }
    }
};

void Drifter::set_size_offset(const float offset) 
{
    for (auto i = 0; i < kLayerCount; i++) {
        if (_layer_to_vox[i] == kNone) continue;
        _generator.set_vox_size_offset(offset, _layer_to_vox[i]);
    }
};
