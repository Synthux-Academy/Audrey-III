#pragma once

#include <array>
#include "generator.h"
#include "dispatcher.h"

namespace spotykach {

class Drifter {
public:
    static const uint8_t kLayerCount = 3;
    static const uint8_t kAnyVox = 0xff;

    Drifter(Generator&, Dispatcher<Generator::kSlicesCount>&);
    ~Drifter() = default;

    float start(const uint8_t layer_idx) const { return _start[layer_idx]; }
    void set_drift(const float start);

    float length(const uint8_t layer_idx) const { return _length[layer_idx]; }
    void set_length(const float length);

    void layer(const Event* event, const uint8_t vox_idx = kAnyVox);

private:
    Generator& _generator;
    Dispatcher<Generator::kSlicesCount>& _dispatcher;

    std::array<Event, kLayerCount> _event;
    std::array<float, kLayerCount> _start;
    std::array<float, kLayerCount> _length;

    std::array<uint8_t, Generator::kSlicesCount> _vox_2_layer;
    std::array<uint8_t, kLayerCount> _layer_2_vox;
};

};
