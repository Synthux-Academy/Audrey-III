#pragma once
#include "../nocopy.h"

class Expose {
public:
    static Expose& values() {
        static Expose instance;
        return instance;
    }

    float value = 0;

private:
Expose() = default;
NOCOPY(Expose)

};
