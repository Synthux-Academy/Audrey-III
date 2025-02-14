#pragma once
#include "../nocopy.h"

class Expose {
public:
    static Expose& values() {
        static Expose instance;
        return instance;
    }

    bool play = false;
    bool read = false;
    float out = 0;

private:
Expose() = default;
NOCOPY(Expose)

};
