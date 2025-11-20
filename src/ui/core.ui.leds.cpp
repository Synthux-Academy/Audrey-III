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

void CoreUI::_draw_pitch_ring(const Modulator::Ref ref, const uint32_t color, float t)
{
    auto& val = (ref == Modulator::A) ? _deck_a_speed : _deck_b_speed;

    _ring.fill_brightness(0.25f);

    if (_touched.test(Alt)) {
        _ring.set_brightness(0.5f);
        _ring.set_hex_color(color);
        
        auto steps = kSpeedSteps.size() - 1;
        auto norm_step = std::round(steps * val.value()) / steps;
        auto spread = 0.05f;
        if (norm_step == 0.f) _ring.set_segment(0.f, 2.f * spread, true);
        else if (norm_step == 1.f) _ring.set_segment(1.f - 2.f * spread, 1.f, true);
        else _ring.set_segment(norm_step - spread, norm_step + spread, true);
    }
    else {
        _ring.set_point_hex_color(color);
        _ring.add_point(val.value(), 1.0f, true );
    }
}

void CoreUI::_draw_loading_leds()
{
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

    auto cycle_a_color = _core.mod(Modulator::A).type() == Modulator::Type::Follow ? 0xff2255 : 0xffffff;
    _hw.leds.Set(Hardware::LED_CYCLE_A, cycle_a_color, _lfo_a);

    auto cycle_b_color = _core.mod(Modulator::B).type() == Modulator::Type::Follow ? 0xff2255 : 0xffffff;
    _hw.leds.Set(Hardware::LED_CYCLE_B, cycle_b_color, _lfo_b);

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
    uint16_t last_pot = (ref == Modulator::A) ? last_pot_moved_a : last_pot_moved_b;
    auto fx_touched = _touched.test(FluxA) || _touched.test(GritA);

    _ring.clear();
    _ring.set_hex_color(color);
    _ring.set_brightness(.5f);

    // Pulse brightness between 0.5 and 0.8
    static float t = 0.0f;
    t += 0.0005f; 

    auto show_value_point = [&](MValue& m_value, uint16_t ctrl) {
        if (!m_value.is_tracking() && last_pot == ctrl) {
            _ring.set_brightness(pulse_brightness(t, 0.5f, 0.8f)); 
            _ring.set_hex_color(0xff0000);
            if(m_value.in_value() > m_value.value()) {
                _ring.set_segment(m_value.value(), m_value.in_value());    
            } else {
                _ring.set_segment(m_value.in_value(), m_value.value());
            }
            _ring.set_brightness(1.0f); 
            _ring.set_segment(m_value.in_value(), m_value.in_value() + 0.01f); 
        }
    };
    
    if(!_leds_loaded) {
        _ring.set_hex_color(color);
        _ring.set_brightness(0.0f + sinf(t * 1.0f * M_PI) * 0.7f);
        _ring.set_segment(0.0f, 0.999f);
    }

    auto led_ref = ref == Modulator::A ? Hardware::LED_RING_A : Hardware::LED_RING_B;
    _ring.apply(_hw, led_ref);
}