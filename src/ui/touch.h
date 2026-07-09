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

    bool has_touch() const { return _touches[0] != kNoTouch; }
    uint16_t fx_touch_idx(const uint8_t map_base) const;

private:
    void _fb_touches(uint16_t state, float* values, uint16_t& count);
    void _fx_touch(uint16_t state);

    static constexpr uint16_t kNoTouch = 0xffff;
    static constexpr uint16_t kMaxTouches = 12;
    static constexpr uint16_t kPadCount = 10;

    Hardware* _hw;
    Core*     _core;
    uint16_t _state;
    std::array<uint16_t, kMaxTouches> _touches;
};

};
};
