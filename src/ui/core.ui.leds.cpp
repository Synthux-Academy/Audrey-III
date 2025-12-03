#include "core.ui.h"
#include "Utility/dsp.h"
#include "config.h"

using namespace spotykach;
using namespace infrasonic;
using namespace daisy;

float pulse_brightness(float time, float min_val = 0.5f, float max_val = 1.0f) {
    float normalized = (sinf(time * 6.0f * M_PI) + 1.0f) / 2.0f; // 0–1
    return min_val + normalized * (max_val - min_val);
}


void CoreUI::_draw_loading_leds(const float t)
{
    _leds_loaded = true; // temp disable loading animation
    const size_t num = 14;
    const float totalFadeInTime = 0.05f * (num - 1) + 0.1f;

    const uint16_t leds[num] = {
        Hardware::LED_BODY, Hardware::LED_ALT,
        Hardware::LED_ENV_A, Hardware::LED_LFO,
        Hardware::LED_VERB_MIX, Hardware::LED_VERB_SEND,
        Hardware::LED_VERB_DECAY, Hardware::LED_FDBACK,
        Hardware::LED_INPUT, Hardware::LED_FREQ,
        Hardware::LED_HIGH_PASS, Hardware::LED_ENV_B,
        Hardware::LED_LOW_PASS
    };

    for(size_t i = 0; i < num; i += 2)
    {
        float progress = (t - i * 0.05f) / 0.25f;
        if(t > totalFadeInTime)
            progress = 1.0f - (t - totalFadeInTime) / 1.5f;

        if(t > (totalFadeInTime * 2)) {
            _leds_loaded = true;
        }
        float brightness = fmax(0.f, fmin(1.f, progress));
        _hw.leds.Set(leds[i], 0xffffff, brightness);
        _hw.leds.Set(leds[i + 1], 0xffffff, brightness);
    };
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
        // _ring.set_point_hex_color(0x0000ff); // TODO set the color based on HP/LP
        _ring.set_point_rgb_color(255, 255 * _core.params.hpf.value.value(), 0);  // Gold/yellow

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
            _clusters[i].brightness -= bstep; // TODO: make fade out exponential. Unless reverb is on, then it should "bloom" more. This bloom should be set in the led.ring.h, as it means that the fade out to the sides should happen exponentially.
            if(_clusters[i].brightness <= 0.0f) {
                _clusters[i].state = 0; 
                _clusters[i].brightness = 0.0f;
            }
        }
    }

    if(t > next_spawn_time) {
        for (int i = 0; i < 5; i++) {
            if(_clusters[i].state == 0) {
                _clusters[i].position = get_cluster_pos(i, last_cluster_index, _core.params.frequency.value.value(), .2); // TODO: make sure the clusters do not overlap. Also TODO make the position based on magnet idea regarding pitch. Also TODO take the size of the surrounding clusters into acocunt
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

float CoreUI::_seconds_to_t(float seconds)
{
    return seconds * (_t_frame / _t_step);
}

void CoreUI::_draw_value_to_LED(spotykach::ParameterManager::Parameter& param, uint16_t led, float t ) {
    if(_touched.test(LFO)) {
        float lfo_amount = param.lfo_amount.value();
        _hw.leds.Set(led, kLFOColor, lfo_amount > 0.0f ? lfo_amount : 0.0f);
    } else if(_touched.test(ENV_A)) {
        float env_a_amount = param.env_a_amount.value();
        _hw.leds.Set(led, kEnvBColor, env_a_amount > 0.0f ? env_a_amount : 0.0f);
    } else if(_touched.test(ENV_B)) {
        float env_b_amount = param.env_b_amount.value();
        _hw.leds.Set(led, kEnvAColor, env_b_amount > 0.0f ? env_b_amount : 0.0f);
    }  else if(_touched.test(INPUT)) {
        float follower_amount = param.follower_amount.value();
        _hw.leds.Set(led, kFollowerColor, follower_amount > 0.0f ? follower_amount : 0.0f);
    }
}

void CoreUI::_draw_leds() 
{
    static float t = 0.0f;
    t += _t_frame;

    if(!_leds_loaded) {
        _ring.set_hex_color(0xffffff);
        _ring.set_brightness(0.0f + sinf(t * 1.0f * M_PI) * 0.7f);
        _ring.set_segment(0.0f, 0.999f);
        _draw_loading_leds(t);
        return;
    }

    // Single LEDS ///////////////////////////////////////
    _hw.leds.Set(Hardware::LED_LFO, kLFOColor, _core.mod().lfo_value());
    _hw.leds.Set(Hardware::LED_ENV_A, kEnvAColor, _core.mod().envelope_get_loop(Modulator::Ref::A) ? 1.0f : _core.mod().env_value(Modulator::Ref::A));
    _hw.leds.Set(Hardware::LED_ENV_B, kEnvBColor, _core.mod().envelope_get_loop(Modulator::Ref::B) ? 1.0f : _core.mod().env_value(Modulator::Ref::B));
    _hw.leds.Set(Hardware::LED_INPUT, kFollowerColor, _core.mod().follower_value());
    
    _draw_value_to_LED(_core.params.body, Hardware::LED_BODY, t);
    _draw_value_to_LED(_core.params.frequency, Hardware::LED_FREQ, t);
    _draw_value_to_LED(_core.params.lpf, Hardware::LED_LOW_PASS, t);
    _draw_value_to_LED(_core.params.hpf, Hardware::LED_HIGH_PASS, t);
    _draw_value_to_LED(_core.params.reverb_send, Hardware::LED_VERB_MIX, t);
    _draw_value_to_LED(_core.params.reverb_decay, Hardware::LED_VERB_DECAY, t);
    _draw_value_to_LED(_core.params.feedback, Hardware::LED_FDBACK, t);
    
    
    // BLINKING LEDS ///////////////////////////////////////
    if(_led_on) {
        // auto clock_color = _core.driver().is_external_sync() ? 0xff0000 : 0xffffff;
        auto clock_color =  0xffffff;
        _hw.leds.Set(Hardware::LED_ALT, clock_color, 1.0f);
    }

    _hw.leds.Set(Hardware::LED_ALT, 0xffffff, _touched.test(ALT) ? 1.0f : 0.0f);
    
    if (_hold_clear.is_holding()) {
         if(_touched.test(LFO)) {
            _hw.leds.Set(Hardware::LED_LFO, 0xffffff, _hold_clear.indicate() ? 1.f : 0.f);
        } else if (_touched.test(ENV_A)) {
            _hw.leds.Set(Hardware::LED_ENV_A, 0xffffff, _hold_clear.indicate() ? 1.f : 0.f);
        } else if (_touched.test(ENV_B)) {
            _hw.leds.Set(Hardware::LED_ENV_B, 0xffffff, _hold_clear.indicate() ? 1.f : 0.f);
        } else if (_touched.test(INPUT)) {
            _hw.leds.Set(Hardware::LED_INPUT, 0xffffff, _hold_clear.indicate() ? 1.f : 0.f);
        }
    }

    // RINGS ////////////////////////////////////////////////

    _ring.clear();
    _ring.set_hex_color(0xffffff);
    _ring.set_brightness(.5f);

    if( last_pot_moved > Hardware::CTRL_LAST) {
        _draw_audrey_ledring(t);
    }

    _draw_value_to_ring(_core.params.body, Hardware::CTRL_BODY);
    _draw_value_to_ring(_core.params.frequency, Hardware::CTRL_FREQ);
    _draw_value_to_ring(_core.params.lpf, Hardware::CTRL_LOW_PASS);
    _draw_value_to_ring(_core.params.hpf, Hardware::CTRL_HIGH_PASS);
    _draw_value_to_ring(_core.params.reverb_send, Hardware::CTRL_VERB_MIX);
    _draw_value_to_ring(_core.params.reverb_decay, Hardware::CTRL_VERB_DECAY);
    _draw_value_to_ring(_core.params.feedback, Hardware::CTRL_FDBACK);
    _draw_value_to_ring(_core.params.lfo_rate, Hardware::CTRL_LFO_RATE);
    _draw_value_to_ring(_core.params.input_level, Hardware::CTRL_ENV_LEN_A); // test input level
    _draw_value_to_ring(_core.params.dj, Hardware::CTRL_ENV_SHAPE_A); // test dj filter
    _draw_value_to_ring(_core.params.follower_speed, Hardware::CTRL_VERB_SEND); // test follower decay
    _draw_value_to_ring(_core.params.env_b_length, Hardware::CTRL_ENV_LEN_B);
    _draw_value_to_ring(_core.params.env_b_shape, Hardware::CTRL_ENV_SHAPE_B);
    
    if(last_pot_moved == Hardware::CTRL_LFO_RATE) {
        _ring.set_point_hex_color(kLFOColor);
        _ring.add_point(_core.mod().lfo_value(), 1.0f); 
    }

    if(last_pot_moved == Hardware::CTRL_VERB_SEND) {
        _ring.set_point_hex_color(kFollowerColor);
        _ring.add_point(_core.mod().follower_value(), 1.0f); 
    }

    if(last_pot_moved == Hardware::CTRL_ENV_LEN_A || last_pot_moved == Hardware::CTRL_ENV_SHAPE_A || _touched.test(ENV_A)) {
        _ring.set_point_hex_color(kEnvAColor);
        _ring.add_point(_core.mod().env_value(Modulator::Ref::A), 1.0f);
    }

    if(last_pot_moved == Hardware::CTRL_ENV_LEN_B || last_pot_moved == Hardware::CTRL_ENV_SHAPE_B || _touched.test(ENV_B)) {
        _ring.set_point_hex_color(kEnvBColor);
        _ring.add_point(_core.mod().env_value(Modulator::Ref::B), 1.0f);
    }
    

    _ring.apply(_hw, Hardware::LED_RING_A);
}

void CoreUI::_draw_mvalue(MValue& m_value, int color)
{
    _ring.set_point_hex_color(color);
    _ring.add_point(m_value.value(), 1.0f); 

    if (!m_value.is_tracking()) {
        _ring.set_point_hex_color(0xff0000);
        _ring.add_point(m_value.in_value(), 1.0f); 
    }
}

void CoreUI::_draw_value_to_ring(spotykach::ParameterManager::Parameter& param, uint16_t ctrl)
{

    if(last_pot_moved == ctrl) {
        float val = _core.params.get_modulated_value(param, _core.mod().lfo_value(), _core.mod().env_value(Modulator::Ref::A), _core.mod().env_value(Modulator::Ref::B), _core.mod().follower_value());

        if(_touched.test(ENV_A)) {
            _ring.set_point_hex_color(kEnvAColor); 
            _ring.add_point(param.value.value() + param.env_a_amount.value(), 0.8f);
            _ring.add_point(param.value.value() + val, 0.6f);

             _ring.set_point_hex_color(0xffffff); 
             _ring.add_point(param.value.value(), 0.8f);
        } else if(_touched.test(ENV_B)) {
            _ring.set_point_hex_color(kEnvBColor); 
            _ring.add_point(param.value.value() + param.env_b_amount.value(), 0.8f);
            _ring.add_point(param.value.value() + val, 0.6f);

             _ring.set_point_hex_color(0xffffff); 
             _ring.add_point(param.value.value(), 0.8f);
        } else if (_touched.test(LFO)) {
            // _draw_mvalue(param.lfo_amount, kLFOColor);
            _ring.set_point_hex_color(kLFOColor); 
            _ring.add_point(param.value.value() + param.lfo_amount.value(), 0.8f);
            _ring.add_point(param.value.value() + val, 0.6f);

             _ring.set_point_hex_color(0xffffff); 
             _ring.add_point(param.value.value(), 0.8f);


        } else if (_touched.test(INPUT)) {
            _ring.set_point_hex_color(kFollowerColor); 
            _ring.add_point(param.value.value() + param.follower_amount.value(), 0.8f);
            _ring.add_point(param.value.value() + val, 0.6f);

             _ring.set_point_hex_color(0xffffff); 
             _ring.add_point(param.value.value(), 0.8f);
        } else {

            if(val != 0.00f) {
                _ring.set_point_hex_color(kLFOColor); // TODO mix colors based on modulators
                _ring.add_point(param.value.value() + val, 0.8f);
            }
            _draw_mvalue(param.value, 0xffffff);
        }
    }
}
    
