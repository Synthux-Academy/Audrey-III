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

    float so_a = -2;
    float so_b = -2;

    float pm_a = -2;
    float pm_b = -2;

    float mix_a = -2;
    float mix_b = -2;

    float miom_a = -2;
    float miom_b = -2;

    bool dac = false;

private:
Expose() = default;
NOCOPY(Expose)

};
