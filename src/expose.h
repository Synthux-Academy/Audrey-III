#pragma once
#include "../nocopy.h"
#include <array>

class Expose {
public:
    static Expose& values() {
        static Expose instance;
        return instance;
    }

    std::array<uint8_t, 8> vox;
    std::array<uint8_t, 4> layer;

    bool event = false;
    int16_t rec_start = -1;
    int16_t rec_end = -1;
    int16_t slot = -1;
    bool wrap_length = false;
    bool wrap_end = false;

private:
Expose() = default;
NOCOPY(Expose)

};
