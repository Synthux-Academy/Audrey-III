#pragma once

#include <array>
#include "generator.h"
#include "dispatcher.h"
#include "nocopy.h"

namespace spotykach {

class Drifter {
public:
    static const uint8_t kLayerCount = 3;
    static const uint8_t kAnyVox = 0xff;

    Drifter(Generator&, Dispatcher<Generator::kVoxCount>&);
    ~Drifter() = default;

    void set_start(const float);
    void set_start_offset(const float);

    void set_size(const float);
    void set_size_offset(const float);

    void layer(const Event* event, const uint8_t vox_idx = kAnyVox);

private:
    NOCOPY(Drifter)

    void _resolve_layers();
    void _resolve_layers_offset();

    static constexpr uint8_t kNone = 0xfe;

    Generator& _generator;
    Dispatcher<Generator::kVoxCount>& _dispatcher;

    std::array<Event, kLayerCount> _event;

    std::array<uint8_t, Generator::kVoxCount> _vox_to_layer;
    std::array<uint8_t, kLayerCount> _layer_to_vox;

    float _start;
    float _start_offset;

    float _size;
    float _size_offset;
};

};
