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

    int p1 = 0;
    int p2 = 0;

private:
Expose() = default;
NOCOPY(Expose)

};

#ifndef P1
#define P1(a) Expose::values().p1 = a;
#endif

#ifndef P2
#define P2(a) Expose::values().p2 = a;
#endif