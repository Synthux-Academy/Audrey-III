#include "core.ui.h"
#include "config.h"
#include "expose.h"

using namespace daisy;
using namespace infrasonic;
using namespace synthux::audrey;

// static float pulse_brightness(float time, float min_val = .5f, float max_val = 1.f) {
//     float normalized = (sinf(time * 6.f * M_PI) + 1.f) / 2.f; // 0–1
//     return min_val + normalized * (max_val - min_val);
// }

float CoreUI::_seconds_to_t(float seconds)
{
    return seconds * (_t_frame / _t_step);
}

void CoreUI::_draw_leds() 
{
    // RING ////////////////////////////////////////////////
    _ring.clear();

    // static float t = 0.0f;
    // t += _t_frame;

    // if(!_leds_loaded) {
    //     _ring.set_hex_color(0xffffff);
    //     _ring.set_brightness(0.0f + sinf(t * 1.0f * M_PI) * 0.7f);
    //     _ring.set_segment(0.0f, 0.999f);
    //     _draw_loading_leds(t);
    //     return;
    // }

    // if(last_pot_moved != Hardware::CTRL_PUMP || last_pot_moved != Hardware::CTRL_INPUT) {
    //     _draw_audrey_ledring(t);
    // }

    // _ring.set_brightness(1.0f);

    // if (_is_tap_pushed) {
    //     _draw_value_to_ring(_core.params().pump_decay, Hardware::CTRL_PUMP);
    //     _draw_value_to_ring(_core.params().dj, Hardware::CTRL_INPUT);
    // } 
    // else {
    //     _draw_value_to_ring(_core.params().pump_depth, Hardware::CTRL_PUMP);
    //     _draw_value_to_ring(_core.params().input_level, Hardware::CTRL_INPUT);
    // }

    #ifdef TOUCH
    uint16_t states = _hw.GetMpr121TouchStates();
    if (states > 0) {
        uint32_t color = 0xffffff;
        auto sw_a = _hw.GetSwitchA();
        auto sw_b = _hw.GetSwitchB();
        if (sw_a && !sw_b) {
            color = 0xff0000;
        }
        else if (!sw_a && sw_b) {
            color = 0x00ff00;
        }
        _ring.set_point_hex_color(color);
        for (uint16_t i = 0; i < 12; i++) {
            if ((1 << i) & states) {
                _ring.add_point(((11 - i) / 11.f), .8, true);
            } 
        }        
    }
    #endif

    _ring.apply(_hw, Hardware::LED_RING_A);
}
void CoreUI::_draw_loading_leds(const float t)
{
    _leds_loaded = true; // temp disable loading animation
    // const size_t num = 14;
    // const float totalFadeInTime = 0.05f * (num - 1) + 0.1f;

    // const uint16_t leds[num] = {
    //     Hardware::LED_BODY, Hardware::LED_ALT,
    //     Hardware::LED_ENV_A, Hardware::LED_LFO,
    //     Hardware::LED_VERB_MIX, Hardware::LED_VERB_SEND,
    //     Hardware::LED_VERB_DECAY, Hardware::LED_FDBACK,
    //     Hardware::LED_INPUT, Hardware::LED_FREQ,
    //     Hardware::LED_HIGH_PASS, Hardware::LED_ENV_B,
    //     Hardware::LED_LOW_PASS
    // };

    // for(size_t i = 0; i < num; i += 2)
    // {
    //     float progress = (t - i * 0.05f) / 0.25f;
    //     if(t > totalFadeInTime)
    //         progress = 1.0f - (t - totalFadeInTime) / 1.5f;

    //     if(t > (totalFadeInTime * 2)) {
    //         _leds_loaded = true;
    //     }
    //     float brightness = fmax(0.f, fmin(1.f, progress));
    //     _hw.leds.Set(leds[i], 0xffffff, brightness);
    //     _hw.leds.Set(leds[i + 1], 0xffffff, brightness);
    // };
}
void CoreUI::_draw_audrey_ledring(const float t)
{
    static float next_spawn_time = 0.0f;
    static std::default_random_engine ui_rng(std::random_device{}());
    static std::uniform_real_distribution<float> pos_dist(0.3f, 0.8f);
    static int last_cluster_index = 0;
    
    auto get_cluster_pos = [&](int cluster_index, int last_index, float magnet_pos, float magnet_strength) -> float {
        // Step 1: get basic random offset
        float base_pos = _clusters[last_index].position + pos_dist(ui_rng);
        float wrapped = base_pos - floorf(base_pos);  // wrap to 0..1

        // Step 2: compute bias toward magnet
        // The closer wrapped is to magnet_pos, the smaller the "pull"
        float delta = magnet_pos - wrapped;

        // Apply exponential-style pull (smooth, stronger with magnet_strength)
        float biased = wrapped + delta * magnet_strength;

        // Step 3: wrap again to 0..1
        biased = biased - floorf(biased);

        return biased;
    };

    for (int i = 0; i < 5; i++) {
        if(_clusters[i].state == 0) continue;
        _ring.set_point_rgb_color(255, 255 * _core.params().hpf.value(), 0);  // Gold/yellow

        _ring.add_cluster(_clusters[i].position, _clusters[i].brightness, _clusters[i].size);
        
        if(_clusters[i].state == 1) { // growing
            float fade_duration = 0.25f;
            float bstep = _t_frame / fade_duration; // brightness decrease per frame
            _clusters[i].brightness += bstep;
            if(_clusters[i].brightness >= 0.99f) {
                _clusters[i].state = 2; 
            }
        } else if(_clusters[i].state == 2) { // shrinking
            float fade_duration =  3.0f; // should be dynamic but somehow this mapping does ntow ork.
            float bstep = _t_frame / fade_duration; // brightness decrease per frame
            _clusters[i].brightness -= bstep; 
            if(_clusters[i].brightness <= 0.0f) {
                _clusters[i].state = 0; 
                _clusters[i].brightness = 0.0f;
            }
        }
    }

    if (t > next_spawn_time) {
        for (int i = 0; i < 5; i++) {
            if(_clusters[i].state == 0) {
                _clusters[i].position = get_cluster_pos(i, last_cluster_index, _core.params().frequency.value(), .2);
                _clusters[i].size = 3; // WHen reverb is active, make this bigger
                _clusters[i].brightness = 0.0f;
                _clusters[i].time = 1.0f;
                _clusters[i].state = 1;
                last_cluster_index = i;
                break;
            }
        }
        
        next_spawn_time = t + _seconds_to_t(2.0f); // 3 seconds between spawns. TODO add a bit of randomness here. Also mapc
    }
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
