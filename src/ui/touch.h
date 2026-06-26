#pragma once

#include <stdint.h>
#include <core/core.h>
#include <hw/hardware.h>

namespace synthux {
namespace audrey {

class Touch {
public:
    void init(Hardware*, Core*);
    void process();

private:
    void _touches(uint16_t state, float* values, uint16_t& count);

    Hardware* _hw;
    Core*     _core;
    uint16_t _state;
};

};
};
