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

    float bpm = 0;

private:
Expose() = default;
NOCOPY(Expose)

};
