#pragma once
#include "nocopy.h"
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
    float miom_a = -2;
    float miom_b = -2;
    float cf = -2;

    int p1 = 0;
    int p2 = 0;
    float p3 = -2;
    float p4 = -2;
    float p5 = -2;

private:
Expose() = default;
NOCOPY(Expose)

};

#ifndef IP1
#define IP1(a) Expose::values().p1 = a;
#endif

#ifndef IP2
#define IP2(a) Expose::values().p2 = a;
#endif

#ifndef FP3
#define FP3(a) Expose::values().p3 = a;
#endif

#ifndef FP4
#define FP4(a) Expose::values().p4 = a;
#endif

#ifndef FP5
#define FP5(a) Expose::values().p5 = a;
#endif
