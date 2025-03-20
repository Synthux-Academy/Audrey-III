#pragma once
#include "../nocopy.h"

class Expose {
public:
    static Expose& values() {
        static Expose instance;
        return instance;
    }

    bool speed_changed = false;
    bool position_changed = false;

private:
Expose() = default;
NOCOPY(Expose)

};
