#include "touch.h"
#include "infrasonic.utils.h"
#include "expose.h"

using namespace synthux::audrey;

void Touch::init(Hardware* hw, Core* core)
{
    _hw = hw;
    _core = core;
}

static constexpr uint16_t kMaxTouches = 12;
static constexpr float kMult[] = { .5f, .67f, 1.f, 1.5f, 2.f };
inline float freq_mult(const float val)
 {
    auto idx = infrasonic::map(val, 0.f, 9.f, 0.f, 4.f);
    return kMult[(int)idx];
}
void Touch::process()
{
    #ifdef TOUCH
    auto state = _hw->GetMpr121TouchStates();
    if (state == _state) return;
    _state = state;

    float values[kMaxTouches] = { 0 };
    uint16_t touch_count = 0;
    _touches(state, values, touch_count);
    for (uint16_t i = 0; i < touch_count; i++) {
        values[i] = freq_mult(values[i]);
    }
    _core->fb_engine().set_active_voxs(values, touch_count);
    #endif
}

static constexpr uint16_t kNoTouch = 0xffff;
void Touch::_touches(uint16_t state, float* values, uint16_t& count) 
{
    float group_summ = 0;
    float group_count = 0;
    uint16_t value_idx = 0;
    uint16_t touch_idx = kNoTouch;
    for (auto i = 0; i < kMaxTouches; i++) {
        if (1 << i & state) {
            if (touch_idx == kNoTouch || i - touch_idx == 1) {
                group_summ += (11 - i);
                group_count += 1;
                touch_idx = i;
                values[value_idx] = group_summ / group_count;
                count = value_idx + 1;
            }
        }
        else if (touch_idx != kNoTouch) {
            value_idx ++;
            group_summ = 0;
            group_count = 0;
            touch_idx = kNoTouch;
        }
    }
}
