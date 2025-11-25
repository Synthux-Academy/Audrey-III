#include "core.ui.h"
#include "Utility/dsp.h"
#include "config.h"

using namespace spotykach;
using namespace infrasonic;
using namespace daisy;

float pulse_brightness(float time, float min_val = 0.5f, float max_val = 1.0f) {
    float normalized = (sinf(time * 2.0f * M_PI) + 1.0f) / 2.0f; // 0–1
    return min_val + normalized * (max_val - min_val);
}


void CoreUI::_draw_loading_leds()
{
    _leds_loaded = true; // temp disable loading animation
    static float t = 0.0f;
    t += 0.001f;
    const size_t num = 14;
    const float totalFadeInTime = 0.05f * (num - 1) + 0.1f;

    const uint16_t leds[num] = {
        Hardware::LED_DRIFT_A, Hardware::LED_DRIFT_B,
        Hardware::LED_ORBIT_A, Hardware::LED_ORBIT_B,
        Hardware::LED_REV_A, Hardware::LED_REV_B,
        Hardware::LED_PLAY_A, Hardware::LED_PLAY_B,
        Hardware::LED_ALT_A, Hardware::LED_ALT_B,
        Hardware::LED_CYCLE_A, Hardware::LED_CYCLE_B,
        Hardware::LED_GATE_OUT_A, Hardware::LED_GATE_OUT_B,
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

    if(t > totalFadeInTime) {
        _draw_ring(Modulator::A, 0xffffff);
        _draw_ring(Modulator::B, 0xffffff);
    }
}

void CoreUI::_draw_leds() 
{
    if(!_leds_loaded) {
        _draw_loading_leds();
        return;
    }

    static float t = 0.0f;
    t += 0.002f;

    _hw.leds.Set(Hardware::LED_CYCLE_A, 0xffffff, _core.mod(Modulator::A).value());
    _hw.leds.Set(Hardware::LED_CYCLE_B, 0xffffff, _core.mod(Modulator::B).value());

    switch (_core.route()) {
        case Route::DoubleMono: _hw.leds.Set(Hardware::LED_MODE_LEFT, 0xffffff, 1.f); break;
        case Route::Stereo: _hw.leds.Set(Hardware::LED_MODE_CENTER, 0xffffff, 1.f); break;
        case Route::GenerativeStereo: _hw.leds.Set(Hardware::LED_MODE_RIGHT, 0xffffff, 1.f); break;
    }

    if(_led_on) {
        // auto clock_color = _core.driver().is_external_sync() ? 0xff0000 : 0xffffff;
        auto clock_color =  0xffffff;
        _hw.leds.Set(Hardware::LED_CLOCK_IN, clock_color, 1.0f);
    }

    // RINGS ////////////////////////////////////////////////
    
    _draw_ring(Modulator::A, 0xff2255);
    _draw_ring(Modulator::B, 0xff2255);
    
    if (_blink_timer.HasPassedMs(200)) {
        _show_rec_a = !_show_rec_a;
        _show_rec_b = !_show_rec_b;
        _alt_blink_count_a = _alt_blink_count_a > 0 ? _alt_blink_count_a - 1 : 0;
        _alt_blink_count_b = _alt_blink_count_b > 0 ? _alt_blink_count_b - 1 : 0;

        _blink_timer.Restart();
    }

    if(_touched.test(SeqA)) {
        // show all things we can patch to.
        // _hw.leds.Set(Hardware::LED_DRIFT_A, 0xffffff, _core._engine.body_mod());
        // _hw.leds.Set(Hardware::LED_ORBIT_A, 0xfffff, _core._engine.lpf_mod());
        // _hw.leds.Set(Hardware::LED_REV_A, 0xffffff, _core._engine.reverb_mod());
        // _hw.leds.Set(Hardware::LED_PLAY_A, 0xffffff, _core._engine.frequency_mod());
        // _hw.leds.Set(Hardware::LED_ALT_A, 0xffffff, _core._engine.reverb_mod());
    }

    if (_alt_blink_count_a > 0 && _alt_blink_count_a % 2) {
        _hw.leds.Set(Hardware::LED_ALT_A, 0xffffff);
    } else if (_alt_blink_count_b > 0 && _alt_blink_count_b % 2) {
        _hw.leds.Set(Hardware::LED_ALT_B, 0xffffff);
    } else if (_touched.test(Alt)) {
        _hw.leds.Set(Hardware::LED_ALT_A, 0xffffff);
        _hw.leds.Set(Hardware::LED_ALT_B, 0xffffff);
    }
}
void CoreUI::_draw_ring(const Modulator::Ref ref, const uint32_t color)
{

    _ring.clear();
    _ring.set_hex_color(color);
    _ring.set_brightness(.5f);

    // Pulse brightness between 0.5 and 0.8
    static float t = 0.0f;
    t += 0.0005f; 

    auto show_mvalue = [&](MValue& m_value) {
        _ring.set_point_hex_color(0xffffff);
        _ring.add_point(m_value.value(), 1.0f); 

        if (!m_value.is_tracking()) {
            _ring.set_point_hex_color(0xff0000);
            _ring.add_point(m_value.in_value(), 1.0f); 
        }
    };

    auto show_value_param = [&](auto& param, uint16_t ctrl) {
        if(last_pot_moved == ctrl) {
            // for each touch pad, show the modulation value. If no touch pad is touched, show the actual value
            // NEXT TODO: if no touch pad is touched, show the actual modulated value
            if(_touched.test(SeqA)) show_mvalue(param.lfo1_amount);
            else if(_touched.test(SeqB)) show_mvalue(param.lfo2_amount);
            else {
                
                // TODO put this function somewhere else so it's the same as in the engine
                float val = 0.0f;
                val += (_core.mod(spotykach::Modulator::A).value() * param.lfo1_amount.value());
                val += (_core.mod(spotykach::Modulator::B).value() * param.lfo2_amount.value());
                
                if(val > 0.01f) {
                    _ring.set_point_hex_color(0x0000ff);
                    _ring.add_point(param.value.value() + val, 0.8f);
                }
                
                _ring.set_point_hex_color(0xffffff);
                _ring.add_point(param.value.value(), 1.0f);

                 if (!param.value.is_tracking()) {
                    _ring.set_point_hex_color(0xff0000);
                    _ring.add_point(param.value.in_value(), 1.0f); 
                }

            }
            // TODO add the other touchpads
        }
    };

    if(!_leds_loaded) {
        _ring.set_hex_color(color);
        _ring.set_brightness(0.0f + sinf(t * 1.0f * M_PI) * 0.7f);
        _ring.set_segment(0.0f, 0.999f);
    } else {
        static float next_spawn_time = 0.0f;
        static std::default_random_engine ui_rng(std::random_device{}());
        static std::uniform_real_distribution<float> pos_dist(0.0f, 1.0f);
    
        for(auto& cluster : _clusters) {
            if(cluster.state == 0) continue;
            _ring.set_point_hex_color(0xFFD524); // TODO set the color based on HP/LP
            _ring.add_cluster(cluster.position, cluster.brightness, cluster.size);
    
            if(cluster.state == 1) { // growing
                cluster.brightness += 0.005f;
                if(cluster.brightness >= 0.99f) {
                    cluster.state = 2; 
                }
            } else if(cluster.state == 2) { // shrinking
                cluster.brightness -= 0.0008f; // TODO: make fade out exponential. Unless reverb is on, then it should "bloom" more. This bloom should be set in the led.ring.h, as it means that the fade out to the sides should happen exponentially.
                if(cluster.brightness <= 0.0f) {
                    cluster.state = 0; 
                    cluster.brightness = 0.0f;
                }
            }
        }
    
        // function to duplicate the brightness
        if(t > next_spawn_time) {
            for(auto& cluster : _clusters) {
                if(cluster.state == 0) {
                    cluster.position = pos_dist(ui_rng); // TODO: make sure the clusters do not overlap. Also TODO make the position based on magnet idea regarding pitch. Also TODO take the size of the surrounding clusters into acocunt
                    cluster.size = 3; // WHen reverb is active, make this bigger
                    cluster.brightness = 0.0f;
                    cluster.time = 1.0f;
                    cluster.state = 1;
                    break;
                }
            }
            next_spawn_time = t + .85f; // Make this next spwan time based on logic
        }
        show_value_param(_core.params.body, Hardware::CTRL_PITCH_A);
        show_value_param(_core.params.frequency, Hardware::CTRL_ENV_A);
        show_value_param(_core.params.lpf, Hardware::CTRL_POS_B);
        show_value_param(_core.params.hpf, Hardware::CTRL_SIZE_B);
        show_value_param(_core.params.reverb_mix, Hardware::CTRL_POS_A);
        show_value_param(_core.params.reverb_decay, Hardware::CTRL_SIZE_A);
        show_value_param(_core.params.feedback, Hardware::CTRL_PITCH_B);
    }

    auto led_ref = ref == Modulator::A ? Hardware::LED_RING_A : Hardware::LED_RING_B;
    _ring.apply(_hw, led_ref);
}