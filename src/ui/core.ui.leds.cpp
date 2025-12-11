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
            _clusters[i].brightness -= bstep; 
            if(_clusters[i].brightness <= 0.0f) {
                _clusters[i].state = 0; 
                _clusters[i].brightness = 0.0f;
            }
        }
    }

    if(t > next_spawn_time) {
        for (int i = 0; i < 5; i++) {
            if(_clusters[i].state == 0) {
                _clusters[i].position = get_cluster_pos(i, last_cluster_index, _core.params.frequency.value.value(), .2);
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
    int color = 0;
    float amount = 0.0f;
    int touched_step = get_pad_int();
    
    if(_touched.test(LFO)) {
        amount = param.lfo_amount.value();
        color = kLFOColor;
    } else if(_touched.test(ENV_A)) {
        amount = param.env_a_amount.value();
        color = kEnvAColor;
    } else if(_touched.test(ENV_B)) {
        amount = param.env_b_amount.value();
        color = kEnvBColor;
    }  else if(_touched.test(INPUT)) {
        amount = param.follower_amount.value();
        color = kFollowerColor;
    } else if (touched_step > -1 && _core.params.get_step_value(touched_step, param).value() > 0.0f) {
        amount = param.value.value();
        color = 0x0000ff;
    }

    _hw.leds.Set(led, color, amount > 0.01f || amount < -0.01f ? daisysp::fmap(amount, 0.0f, 1.0f) : 0.0f);
}

void CoreUI::_draw_leds() 
{
    static float t = 0.0f;
    t += _t_frame;

    const uint16_t stepper_leds[4] = {
        Hardware::LED_ENV_A, 
        Hardware::LED_FREQ,
        Hardware::LED_FDBACK,
        Hardware::LED_LOW_PASS
    };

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
    if(_clock_on || _touched.test(ALT)) {
        auto clock_color = _core.is_external_sync() ? 0xff0000 : 0xffffff;
        _hw.leds.Set(Hardware::LED_ALT, clock_color, 1.0f);
    }
    
    if (_hold_clear.is_holding()) {
         if(_touched.test(LFO)) {
            _hw.leds.Set(Hardware::LED_LFO, 0xffffff, _hold_clear.indicate() ? 1.f : 0.f);
        } else if (_touched.test(ENV_A)) {
            _hw.leds.Set(Hardware::LED_ENV_A, 0xffffff, _hold_clear.indicate() ? 1.f : 0.f);
        } else if (_touched.test(ENV_B)) {
            _hw.leds.Set(Hardware::LED_ENV_B, 0xffffff, _hold_clear.indicate() ? 1.f : 0.f);
        } else if (_touched.test(INPUT)) {
            _hw.leds.Set(Hardware::LED_INPUT, 0xffffff, _hold_clear.indicate() ? 1.f : 0.f);
        } else if (_touched.test(PAD0)) {
            _hw.leds.Set(stepper_leds[0], 0xffffff, _hold_clear.indicate() ? 1.f : 0.f);
        } else if (_touched.test(PAD1)) {
            _hw.leds.Set(stepper_leds[1], 0xffffff, _hold_clear.indicate() ? 1.f : 0.f);
        } else if (_touched.test(PAD2)) {
            _hw.leds.Set(stepper_leds[2], 0xffffff, _hold_clear.indicate() ? 1.f : 0.f);
        } else if (_touched.test(PAD3)) {
            _hw.leds.Set(stepper_leds[3], 0xffffff, _hold_clear.indicate() ? 1.f : 0.f);
        }
    }

    // RINGS ////////////////////////////////////////////////

    _ring.clear();
    _ring.set_hex_color(0xffffff);
    _ring.set_brightness(.5f);

    if( last_pot_moved > Hardware::CTRL_LAST) {
        _draw_audrey_ledring(t);
    }

    // Show the modulators itself;
    if(_touched.test(LFO)) {
        _ring.clear();
        _ring.set_hex_color(kLFOColor);

        _ring.set_brightness(_core.mod().lfo_value()); 
        _ring.set_segment(0.0f, 0.999f);
    }

    if(_touched.test(INPUT)) {

        _ring.clear();
        _ring.set_hex_color(kFollowerColor);

        _ring.set_brightness(_core.mod().follower_value()); 
        _ring.set_segment(0.0f, 0.999f);
    }

    if(_touched.test(ENV_A)) {

        _ring.clear();
        _ring.set_hex_color(kEnvAColor);

        _ring.set_brightness(_core.mod().env_value(Modulator::Ref::A)); 
        _ring.set_segment(0.0f, 0.999f);
    }

    if(_touched.test(ENV_B)) {

        _ring.clear();
        _ring.set_hex_color(kEnvBColor);

        _ring.set_brightness(daisysp::fmap(0.3f, 1.0f, _core.mod().env_value(Modulator::Ref::B))); 
        _ring.set_segment(0.0f, 0.999f);
    }

    _ring.set_brightness(1.0f);

    // Show the modulated parameter values
    _draw_value_to_ring(_core.params.structure, Hardware::CTRL_BODY);
    _draw_value_to_ring(_core.params.brightness, Hardware::CTRL_FREQ);
    _draw_value_to_ring(_core.params.lpf, Hardware::CTRL_LOW_PASS);
    _draw_value_to_ring(_core.params.hpf, Hardware::CTRL_HIGH_PASS);
    _draw_value_to_ring(_core.params.mult, Hardware::CTRL_VERB_MIX);
    _draw_value_to_ring(_core.params.reverb_decay, Hardware::CTRL_VERB_DECAY);
    _draw_value_to_ring(_core.params.damping, Hardware::CTRL_FDBACK);
    _draw_value_to_ring(_core.params.lfo_rate, Hardware::CTRL_LFO_RATE);
    _draw_value_to_ring(_core.params.input_level, Hardware::CTRL_ENV_LEN_A); // test input level
    _draw_value_to_ring(_core.params.dj, Hardware::CTRL_ENV_SHAPE_A); // test dj filter
    _draw_value_to_ring(_core.params.follower_speed, Hardware::CTRL_VERB_SEND); // test follower decay
    _draw_value_to_ring(_core.params.env_b_length, Hardware::CTRL_ENV_LEN_B);
    _draw_value_to_ring(_core.params.env_b_shape, Hardware::CTRL_ENV_SHAPE_B);

    
    // lastly overwrite LED's for stepper;
    int st = _core.params.get_step();
    _hw.leds.Set(stepper_leds[st], 0x0000ff, 1.0f);
    
    int touched_step = get_pad_int();
    
    if(touched_step != -1) {
        _hw.leds.Set(stepper_leds[touched_step], 0x0000ff, 1.0f);
    }
    
    _ring.apply(_hw, Hardware::LED_RING_A);
    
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

void CoreUI::_draw_value_to_ring(spotykach::ParameterManager::Parameter& param, uint16_t ctrl)
{

    if(last_pot_moved == ctrl) {
        int touched_step = get_pad_int();
        if(touched_step > -1) {
            // draw step values

            MValue& step_val = _core.params.get_step_value(touched_step, param);

            _ring.clear();

            _draw_mvalue(_core.params.get_step_value(touched_step, param), 0x00ff00, 0.0f); // draw the main value

            _ring.set_point_hex_color(0x0000ff);
            _ring.add_point(step_val.value(), 1.0f); 

            if (!step_val.is_tracking()) {
                _ring.set_point_hex_color(0xff0000);
                _ring.add_point(step_val.in_value(), 1.0f); 
            }

            // _ring.set_point_hex_color(0x00ff00); 
            // _ring.add_point(_core.params.get_step_value(touched_step, param).value(), 0.8f); // draw the step value
        }

        else {

        float val = _core.params.get_modulation(param);
        
        _ring.clear();

        if(_touched.test(ENV_A) && last_pot_moved != Hardware::CTRL_ENV_LEN_A && last_pot_moved != Hardware::CTRL_ENV_SHAPE_A) {
            _draw_mvalue(param.env_a_amount, kEnvAColor, param.value.value()); // draw the lfo amount and show a red dot if it is not tracking
            _ring.set_point_hex_color(0xffffff); 
            _ring.add_point(param.value.value(), 0.8f);
            _ring.add_point(param.value.value() + val, 0.4f);
        } else if(_touched.test(ENV_B) && last_pot_moved != Hardware::CTRL_ENV_LEN_B && last_pot_moved != Hardware::CTRL_ENV_SHAPE_B) {
            _draw_mvalue(param.env_b_amount, kEnvBColor, param.value.value()); // draw the lfo amount and show a red dot if it is not tracking
            _ring.set_point_hex_color(0xffffff); 
            _ring.add_point(param.value.value(), 0.8f);
            _ring.add_point(param.value.value() + val, 0.4f);
        } else if (_touched.test(LFO) && last_pot_moved != Hardware::CTRL_LFO_RATE) {
            _draw_mvalue(param.lfo_amount, kLFOColor, param.value.value()); // draw the lfo amount and show a red dot if it is not tracking
            _ring.set_point_hex_color(0xffffff); 
            _ring.add_point(param.value.value(), 0.8f);
            _ring.add_point(param.value.value() + val, 0.4f);
        } else if (_touched.test(INPUT)) {
            _draw_mvalue(param.follower_amount, kFollowerColor, param.value.value()); // draw the lfo amount and show a red dot if it is not tracking
            _ring.set_point_hex_color(0xffffff); 
            _ring.add_point(param.value.value(), 0.8f);
            _ring.add_point(param.value.value() + val, 0.4f);
        } else {

            if(val != 0.00f) {
                _ring.set_point_hex_color(kLFOColor); // TODO mix colors based on modulators
                _ring.add_point(param.value.value() + val, 0.8f);
            }
            _draw_mvalue(param.value, 0xffffff, 0.0f);
        }
    }
    }
}

