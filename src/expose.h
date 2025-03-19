#pragma once
#include "../nocopy.h"

class Expose {
public:
    static Expose& values() {
        static Expose instance;
        return instance;
    }

    void* buffer = nullptr;
    void* del_buffer = nullptr;

private:
Expose() = default;
NOCOPY(Expose)

};
