#pragma once

#include <array>
#include "generator.h"
#include "dispatcher.h"

namespace spotykach {

class Drifter {
public:
    static const uint8_t kLayerCount = 3;
    static const uint8_t kAnyVox = 0xff;

    Drifter(Generator&, Dispatcher<Generator::kVoxCount>&);
    ~Drifter() = default;

    float start(const uint8_t vox_idx) const;
    void set_drift(const float);

    float length(const uint8_t vox_idx) const;
    void set_length(const float);

    void layer(const Event* event, const uint8_t vox_idx = kAnyVox);

private:
    static constexpr uint8_t kNone = 0xfe;

    Generator& _generator;
    Dispatcher<Generator::kVoxCount>& _dispatcher;

    std::array<Event, kLayerCount> _event;
    std::array<float, kLayerCount> _start;
    std::array<float, kLayerCount> _length;

    std::array<uint8_t, Generator::kVoxCount> _vox_to_layer;
    std::array<uint8_t, kLayerCount> _layer_to_vox;
};

};
