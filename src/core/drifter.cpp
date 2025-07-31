#include "drifter.h"
#include <cstring>
#include "config.h"
#include "expose.h"

using namespace spotykach;

float __start_at_idx(const float start, const uint8_t layer_idx) 
{
    if (layer_idx == 1) return kDriftStartOffsetL1 + kDriftStartKofL1 * start;
    if (layer_idx == 2) return kDriftStartOffsetL2 + kDriftStartKofL2 * start;
    return start;
}

float __size_at_idx(const float size, const uint8_t layer_idx)
{
    if (layer_idx == 1) return kDriftSizeKofL1 * size;
    if (layer_idx == 2) return kDriftSizeKofL2 * size;
    return size;
}

Drifter::Drifter(Generator& gen, Dispatcher<Generator::kVoxCount>& dis):
_generator  { gen },
_dispatcher { dis },
_start      { 0.f },
_size       { 1.f }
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

void Drifter::layer(const Event* event, const uint8_t vox_idx) 
{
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
                _dispatcher.vox_off(vox_idx);
            }
        }
        else {
            _event[l].on = false;
        }
    }
};

void Drifter::set_start(float start) 
{
    _start = start;
    _resolve_layers();
};

void Drifter::set_start_offset(float value)
{
    if (std::abs(value) < 0.01) value = 0;
    for (auto i = 0; i < kLayerCount; i++) {
        if (_layer_to_vox[i] == kNone) continue;
        _generator.set_vox_start_offset(__start_at_idx(value, i), _layer_to_vox[i]);
    }
}

void Drifter::set_size(float size) 
{
    _size = size;
    _resolve_layers();
};

void Drifter::set_size_offset(float value) 
{
    if (std::abs(value) < 0.01) value = 0;
    for (auto i = 0; i < kLayerCount; i++) {
        if (_layer_to_vox[i] == kNone) continue;
        _generator.set_vox_size_offset(__size_at_idx(value, i), _layer_to_vox[i]);
    }
};

void Drifter::_resolve_layers() 
{
    for (auto l = 0; l < kLayerCount; l++) {
        auto& e = _event[l];
        e.p1 = __start_at_idx(_start, l);
        e.p2 = __size_at_idx(_size, l); 
    }
    for (auto i = 0; i < Generator::kVoxCount; i++) {
        if (_vox_to_layer[i] != kNone) {
            auto& e = _event[_vox_to_layer[i]];
            _generator.set_vox_start(e.p1, i);
            _generator.set_vox_size(e.p2, i);
        }
        else {
            _generator.set_vox_start(_start, i);
            _generator.set_vox_size(_size, i); 
        }
    }
}
