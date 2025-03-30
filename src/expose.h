#pragma once
#include "../nocopy.h"

class Expose {
public:
    static Expose& values() {
        static Expose instance;
        return instance;
    }

private:
Expose() = default;
NOCOPY(Expose)

};
