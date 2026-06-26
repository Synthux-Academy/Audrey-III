#include "touch.h"

using namespace synthux::audrey;

void Touch::init(Hardware* hw, Core* core)
{
    _hw = hw;
    _core = core;
}

static constexpr uint16_t kMaxTouches = 12;
void Touch::process()
{
    auto state = _hw->GetMpr121TouchStates();
    if (state == _state) return;
    
    float values[kMaxTouches] = { 0 };
    uint16_t touch_count = 0;
    _touches(state, values, touch_count);
    _core->engine().set_active_voxs(values, touch_count);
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
                group_summ += i;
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
