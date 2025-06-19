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

void Drifter::set_drift(const float drift) 
{
    _start[0] = drift;
    _start[1] = 1.1f * drift;
    _start[2] = 1.45f * drift;
    //TODO set to generator
};

void Drifter::set_length(const float length) 
{
    _length[0] = length;
    _length[1] = 0.5 * length;
    _length[2] = 0.3 * length;
    //TODO set to generator
};
