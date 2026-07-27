#include "core.ui.h"
#include "config.h"

using namespace daisy;
using namespace infrasonic;
using namespace synthux::audrey;

float CoreUI::_seconds_to_t(float seconds)
{
    return seconds * (_t_frame / _t_step);
}

void CoreUI::_draw_leds() 
{
    _ring.clear();

    _ring.set_segment(_dot, _dot + 0.1f);

    _ring.apply(_hw);
}
void CoreUI::_draw_loading_leds(const float t)
{
    _leds_loaded = true;
}
void CoreUI::_draw_value_to_ring(MValue& param, uint16_t ctrl)
{
    if(ctrl == last_pot_moved) {
        _draw_mvalue(param, 0xffffff, 0.0f);
    }
}
void CoreUI::_draw_mvalue(MValue& m_value, int color, float additional_val)
{
    _ring.set_point_hex_color(color);
    _ring.add_point(m_value.value() + additional_val, 1.0f); 

    if (!m_value.is_tracking()) {
        _ring.set_point_hex_color(0xff0000);
        _ring.add_point(m_value.in_value() + additional_val, 1.0f); 
    }
}
