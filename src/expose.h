#pragma once
#include "../nocopy.h"

class Expose {
public:
    static Expose& values() {
        static Expose instance;
        return instance;
    }

    float freq = 0;
    float amnt = 0;
    int mode = -1;

private:
Expose() = default;
NOCOPY(Expose)

};
