#include "touch.h"
#include "infrasonic.utils.h"
#include "expose.h"

using namespace synthux::audrey;

void Touch::init(Hardware* hw, Core* core)
{
    _hw = hw;
    _core = core;
    _touches.fill(kNoTouch);
}

static constexpr uint16_t kMaxTouches = 12;
static constexpr uint16_t kNoTouch = 0xffff;
static constexpr float kMult[] = { .5f, .67f, 1.f, 1.5f, 2.f };
inline float fb_freq_mult(const float val)
{
    auto idx = infrasonic::map(val, 0.f, 9.f, 0.f, 4.f);
    return kMult[(int)idx];
}
inline float fx_freq_mult(uint16_t idx)
{
    idx -= 2;
    auto norm = static_cast<float>(idx) / (kMaxTouches - 1);
    auto mult_idx = infrasonic::map(norm, 0.f, 1.f, 0.f, 4.f);
    return kMult[(int)mult_idx];
}
void Touch::process()
{
    #ifdef TOUCH
    auto state = _hw->GetMpr121TouchStates();
    if (state == _state) return;
    
    // Touches for feedback
    float values[kMaxTouches] = { 0 };
    uint16_t touch_count = 0;
    _fb_touches(state, values, touch_count);
    for (uint16_t i = 0; i < touch_count; i++) {
        values[i] = fb_freq_mult(values[i]);
    }
    _core->fb_engine().set_active_voxs(values, touch_count);

    // Tocuhes for fx
    auto idx = kNoTouch;
    _fx_touch(state, idx);
    auto& fx = _core->fx_engine();
    if (idx != kNoTouch) {
        fx.set_resonator_on(true);
        fx.set_resonator_freq_mult(fx_freq_mult(kMaxTouches - idx - 1));
    }
    else {
        fx.set_resonator_on(false);
    }
    _state = state;
    #endif
}

void Touch::_fb_touches(uint16_t state, float* values, uint16_t& count) 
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
void Touch::_fx_touch(uint16_t state, uint16_t& idx)
{
    uint16_t i, k;
    for (i = 0; i < kMaxTouches; i++) {
        auto pad = 1 << i;
        if ((pad & _state) && !(pad & state)) {
            // remove existing touch
            auto found = false;
            k = 0; 
            while (k < kMaxTouches) {
                if (_touches[k] == i) { 
                    _touches[k] = kNoTouch;
                    found = true;
                }
                if (found && k < kMaxTouches - 1) {
                    _touches[k] = _touches[k+1];
                    _touches[k+1] = kNoTouch;
                }
                k++;
            }
        }
    }
    for (i = 0; i < kMaxTouches; i++) {
        auto pad = 1 << i;
        if ((pad & state) && !(pad & _state)) {
            // add a new touch to the top
            k = kMaxTouches - 2;
            while (k > 0) {
                _touches[k] = _touches[k-1];
                k--;
            }
            _touches[0] = i;
            break;
        }
    }
    idx = _touches[0];
}
