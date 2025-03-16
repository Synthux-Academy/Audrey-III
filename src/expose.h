#pragma once
#include "../nocopy.h"

class Expose {
public:
    static Expose& values() {
        static Expose instance;
        return instance;
    }

    uint8_t on_index = 0xff;
    uint8_t off_index = 0xff;
    bool is_mono = false;

private:
Expose() = default;
NOCOPY(Expose)

};
