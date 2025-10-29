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

void CoreUI::_draw_pitch_ring(const Deck::Ref ref, const uint32_t color, float t)
{
    auto& val = (ref == Deck::A) ? _deck_a_speed : _deck_b_speed;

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
        _draw_ring(Deck::A, _mode_color(_core.deck(Deck::A).mode()));
        _draw_ring(Deck::B, _mode_color(_core.deck(Deck::B).mode()));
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

    int mode_color_a = _mode_color(_core.deck(Deck::A).mode());
    _hw.leds.Set(Hardware::LED_ORBIT_A, _fx_color(_core.deck(Deck::A).fx().mode()), (_touched.test(GritA) || _core.deck(Deck::A).fx().grit_lock) ? pulse_brightness(t, 0.7f, 0.8f) : 0.5f);
    _hw.leds.Set(Hardware::LED_DRIFT_A, kDelayColor, (_touched.test(FluxA) || _core.deck(Deck::A).fx().flux_lock) ? pulse_brightness(t, 0.7f, 0.8f) : 0.5f);
    _hw.leds.Set(Hardware::LED_GATE_OUT_A, mode_color_a, 0.25f);
    _hw.leds.Set(Hardware::LED_SPOTY_SLIDER_A, 0xffffff, 1.f - _core.mix());
    
    auto cycle_a_color = _core.mod(Deck::A).type() == Modulator::Type::Follow ? mode_color_a : 0xffffff;
    _hw.leds.Set(Hardware::LED_CYCLE_A, cycle_a_color, _lfo_a);

    int mode_color_b = _mode_color(_core.deck(Deck::B).mode());
    _hw.leds.Set(Hardware::LED_ORBIT_B, _fx_color(_core.deck(Deck::B).fx().mode()), (_touched.test(GritB) || _core.deck(Deck::B).fx().grit_lock) ? pulse_brightness(t, 0.7f, 0.8f) : 0.5f);
    _hw.leds.Set(Hardware::LED_DRIFT_B, kDelayColor, (_touched.test(FluxB) || _core.deck(Deck::B).fx().flux_lock) ? pulse_brightness(t, 0.7f, 0.8f) : 0.5f);
    _hw.leds.Set(Hardware::LED_GATE_OUT_B, mode_color_b, 0.25f);
    _hw.leds.Set(Hardware::LED_SPOTY_SLIDER_B, 0xffffff, _core.mix());

    auto cycle_b_color = _core.mod(Deck::B).type() == Modulator::Type::Follow ? mode_color_b : 0xffffff;
    _hw.leds.Set(Hardware::LED_CYCLE_B, cycle_b_color, _lfo_b);

    switch (_core.route()) {
        case Route::DoubleMono: _hw.leds.Set(Hardware::LED_MODE_LEFT, 0xffffff, 1.f); break;
        case Route::Stereo: _hw.leds.Set(Hardware::LED_MODE_CENTER, 0xffffff, 1.f); break;
        case Route::GenerativeStereo: _hw.leds.Set(Hardware::LED_MODE_RIGHT, 0xffffff, 1.f); break;
    }

    if(_led_on) {
        auto clock_color = _core.driver().is_external_sync() ? 0xff0000 : 0xffffff;
        _hw.leds.Set(Hardware::LED_CLOCK_IN, clock_color, 1.0f);
    }

    // RINGS ////////////////////////////////////////////////
    
    _draw_ring(Deck::A, mode_color_a);
    _draw_ring(Deck::B, mode_color_b);

    auto& deck_a = _core.deck(Deck::A);
    auto& deck_b = _core.deck(Deck::B);
    
    if (_blink_timer.HasPassedMs(200)) {
        _show_rec_a = !_show_rec_a;
        _show_rec_b = !_show_rec_b;
        _alt_blink_count_a = _alt_blink_count_a > 0 ? _alt_blink_count_a - 1 : 0;
        _alt_blink_count_b = _alt_blink_count_b > 0 ? _alt_blink_count_b - 1 : 0;

        _blink_timer.Restart();
    }

    if (_hold_clear_a.is_holding()) {
        _hw.leds.Set(Hardware::LED_PLAY_A, 0xffffff, _hold_clear_a.inidcate() ? 1.f : 0.f);
    }
    else if (deck_a.is_armed()) {
        if (_core.deck(Deck::A).is_recording()) {
            _show_rec_a = true;
        }

        if (deck_a.is_reverse()) {
            _hw.leds.Set(Hardware::LED_REV_A, mode_color_a);
        }

        if (_show_rec_a) {
            _hw.leds.Set(Hardware::LED_PLAY_A, 0xff0000, pulse_brightness(t, 0.5f, 0.8f));
        }
    }
    else if (deck_a.is_playing()) {
        if (deck_a.is_reverse()) {
            _hw.leds.Set(Hardware::LED_REV_A, mode_color_a);
        }
        else {
            _hw.leds.Set(Hardware::LED_PLAY_A, mode_color_a);
        }
    }

    if (_hold_clear_b.is_holding()) {
        _hw.leds.Set(Hardware::LED_PLAY_B, 0xffffff, _hold_clear_b.inidcate() ? 1.f : 0.f);
    }
    else if (deck_b.is_armed()) {
        if (deck_b.is_recording()) {
            _show_rec_b = true;
        }

        if (deck_b.is_reverse()) {
            _hw.leds.Set(Hardware::LED_REV_B, mode_color_b);
        }

        if (_show_rec_b) {
            _hw.leds.Set(Hardware::LED_PLAY_B, 0xff0000, pulse_brightness(t, 0.5f, 0.8f));
        }
    }
    else if (deck_b.is_playing()) {
        if (deck_b.is_reverse()) {
            _hw.leds.Set(Hardware::LED_REV_B, mode_color_b);
        }
        else {
            _hw.leds.Set(Hardware::LED_PLAY_B, mode_color_b);
        }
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
void CoreUI::_draw_ring(const Deck::Ref ref, const uint32_t color)
{
    auto& deck = _core.deck(ref);
    auto& buff = deck.buffer();
    auto offset = buff.norm_window_offset();
    auto size = buff.norm_window_size();

    auto fluxPad = (ref == Deck::A) ? FluxA : FluxB;
    auto gritPad = (ref == Deck::A) ? GritA : GritB;
    uint16_t last_pot = (ref == Deck::A) ? last_pot_moved_a : last_pot_moved_b;
    auto fx_touched = _touched.test(FluxA) || _touched.test(GritA);
    uint16_t CTRL_SOS =  (ref == Deck::A) ? Hardware::CTRL_SOS_A  : Hardware::CTRL_SOS_B;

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
    
    // Draw Grit FX LED
    if(!_leds_loaded) {
        _ring.set_hex_color(color);
        _ring.set_brightness(0.0f + sinf(t * 1.0f * M_PI) * 0.7f);
        _ring.set_segment(0.0f, 0.999f);
    } 
    else if (_touched.test(gritPad)) {
        _ring.set_brightness(0.6f);
        _ring.set_hex_color(_fx_color(deck.fx().mode()));

        if(last_pot == Hardware::CTRL_SOS_A || last_pot == Hardware::CTRL_SOS_B) {
            _ring.set_segment(0.f, daisysp::fclamp(deck.fx().grit_mix(), 0.1f, 0.999f));
        } else {
            _ring.set_segment(0.f, daisysp::fclamp(deck.fx().grit_intensity(), 0.1f,  0.999f));
        }

        if (ref == Deck::A) {
            show_value_point(_grit_a_intens, Hardware::CTRL_PITCH_A);
            show_value_point(_grit_a_mix, Hardware::CTRL_SOS_A);
        } 
        else if (ref == Deck::B) {
            show_value_point(_grit_b_intens, Hardware::CTRL_PITCH_B);
            show_value_point(_grit_b_mix, Hardware::CTRL_SOS_B);
        }
    }
    else if (_touched.test(fluxPad)) {
        _ring.set_brightness(0.6f);
        _ring.set_hex_color(kDelayColor);

        if(last_pot == Hardware::CTRL_SOS_A || last_pot == Hardware::CTRL_SOS_B) {
            _ring.set_segment(0.0f, deck.fx().flux_mix()); // TODO: this *2 cannot be here!± value should be ti 0,1 always;
        } else if (last_pot == Hardware::CTRL_POS_A || last_pot == Hardware::CTRL_POS_B) {
            _ring.set_segment(0.0f, deck.fx().flux_fb());
        } else {
            _ring.set_segment(0.0f, deck.fx().flux_intensity());
        }
  
        if (ref == Deck::A) {
            show_value_point(_flux_a_intens, Hardware::CTRL_PITCH_A);
            show_value_point(_flux_a_mix, Hardware::CTRL_SOS_A);
            show_value_point(_flux_a_fb, Hardware::CTRL_POS_A);
        } 
        else if (ref == Deck::B) {
            show_value_point(_flux_b_intens, Hardware::CTRL_PITCH_B);
            show_value_point(_flux_b_mix, Hardware::CTRL_SOS_B);
            show_value_point(_flux_b_fb, Hardware::CTRL_POS_B);
        }
    } 
    else if (last_pot == CTRL_SOS && !fx_touched && (!_hold_click_mix.is_holding() || _hold_click_mix.passed())) {
            auto& feedback = (ref == Deck::A) ? _deck_a_feedback : _deck_b_feedback;
            auto& mix = (ref == Deck::A) ? _deck_a_mix : _deck_b_mix;
            auto& val = _touched.test(Alt) ? feedback : _hold_click_mix.passed() ? _click_mix : mix;
            _ring.set_hex_color(0xffffff);
            _ring.set_brightness(0.6f);
            _ring.set_segment(0.0f, daisysp::fclamp(val.value(), 0.0f, 0.999f));            
            _ring.set_brightness(0.25f);
            _ring.set_segment(daisysp::fclamp(val.value(), 0.0f,  0.999f),  0.999f);
            show_value_point(val, last_pot);
    }
    else if (deck.is_recording() && !deck.is_overdubbing()) {
        _ring.set_segment(0.f, offset + size);
    }  
    else if (!deck.is_empty()) {
        _ring.set_point_hex_color(0xffffff);
        _ring.set_segment(deck.norm_start(), deck.norm_start() + deck.norm_size(true));
        if (deck.is_generating()) {
            for (auto i = 0; i < Generator::kVoxCount; i++) {
                if (deck.envelope_at(i) > 0) {
                    auto ph = deck.norm_playhead_at(i);
                    _ring.add_point(ph, deck.envelope_at(i));
                }
            }

            if(last_pot == Hardware::CTRL_PITCH_A || last_pot == Hardware::CTRL_PITCH_B) {
                _draw_pitch_ring(ref, 0xffffff, t);
            }

            if( ref == Deck::A) {
                show_value_point(_deck_a_speed, Hardware::CTRL_PITCH_A);
                show_value_point(_deck_a_pos, Hardware::CTRL_POS_A);
            } else {
                show_value_point(_deck_b_speed, Hardware::CTRL_PITCH_B);
                show_value_point(_deck_b_pos, Hardware::CTRL_POS_B);
            }
        }
    } 
    else if (deck.is_empty() && !deck.is_armed()) { 
        _ring.set_hex_color(color);
        _ring.set_brightness(pulse_brightness(t, 0.5f, 0.8f));
        _ring.set_segment(0.0f, 0.999f);
    }
    auto led_ref = ref == Deck::A ? Hardware::LED_RING_A : Hardware::LED_RING_B;
    _ring.apply(_hw, led_ref);
}

int CoreUI::_mode_color(Mode mode)
{
    switch (mode) {
        case Mode::Poly:    return kSliceColor;
        case Mode::Chord:   return kDriftColor;
        default:            return kReelColor;
    };
}

int CoreUI::_fx_color(Mode mode)
{
      switch (mode) {
        case Mode::Poly: return kHarshFxColor;
        default: return kSoftFxColor;
    }
}