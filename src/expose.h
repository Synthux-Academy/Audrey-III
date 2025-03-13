#pragma once
#include "../nocopy.h"

class Expose {
public:
    static Expose& values() {
        static Expose instance;
        return instance;
    }

    bool event = false;

private:
Expose() = default;
NOCOPY(Expose)

};
