#include "core.ui.h"
#include "Utility/dsp.h"
#include "config.h"

using namespace spotykach;
using namespace infrasonic;
using namespace daisy;

CoreUI::CoreUI(Hardware& hw, Core& core, Settings& settings):
_hw     { hw },
_core   { core },
_settings { settings },
_calibrator { Calibrator(hw, settings) }
{};

void CoreUI::init() {
    _hw.StartAdcs();

    _led_timer.Init();
    _blink_timer.Init();
    _rotate_play_timer.Init();
    _play_inc_a = 15;
    _play_inc_b = 15;

    _hold_clear_a.init();
    _hold_clear_b.init();

    _deck_a_mix.set(.5f);
    _deck_b_mix.set(.5f);

    _deck_a_feedback.set(kDefaultFeedback);
    _deck_b_feedback.set(kDefaultFeedback);
    
    _deck_a_speed.set(.5f);
    _deck_b_speed.set(.5f);

    _click_mix.set(0.f);

    _flux_a_mix.set(0.0f);
    _grit_a_mix.set(0.0f);
    _grit_a_intens.set(0.0f);
    _flux_a_intens.set(0.0f);
    _flux_a_fb.set(0.0f);

    _flux_b_mix.set(0.0f);
    _grit_b_mix.set(0.0f);
    _flux_b_intens.set(0.0f);
    _grit_b_intens.set(0.0f);

    _pot_monitor.Init(_ui_queue, _hw, 500, 0.005f, 0.002f);

    using namespace std::placeholders;
    auto on_touch = std::bind(&CoreUI::_on_pad_touch, this, _1);
    auto on_release = std::bind(&CoreUI::_on_pad_release, this, _1);
    _hw.SetOnTouch(on_touch);
    _hw.SetOnRelease(on_release);

    auto on_tick = std::bind(&CoreUI::_on_tick, this);
    _core.driver().set_on_tick(on_tick);

    _speed_map.init();
};

void CoreUI::process() 
{
    _hw.ProcessDigitalControls();
    _pot_monitor.Process();
    _hw.ProcessPads();
    _process_ui_queue();
    _process_midi();
    _process_switches();
    _process_gate_in();

    auto& deck_a = _core.deck(Deck::A);
    auto& deck_b = _core.deck(Deck::B);

    // Modified libDaisy MIDI handlers require explicit call to transmit
    // enqueued messages instead of blocking every time a message is sent
    _hw.midi_uart.TransmitEnqueuedMessages();

    if (_hold_clear_a.process()) {
        _hold_clear_a.end();
        deck_a.clear_sequence();
    }

    if (_hold_clear_b.process()) {
        _hold_clear_b.end();
        deck_b.clear_sequence();
    }

    _hold_click_mix.process();
    _core.set_click_mix(_click_mix.value());
    deck_a.set_inout_mix(_deck_a_mix.value()); 
    deck_a.set_feedback(_deck_a_feedback.value());

    deck_b.set_inout_mix(_deck_b_mix.value());
    deck_b.set_feedback(_deck_b_feedback.value());

    deck_a.fx().set_flux_mix(_flux_a_mix.value());
    deck_a.fx().set_grit_intensity(_grit_a_intens.value());
    deck_a.fx().set_grit_mix(_grit_a_mix.value());

    deck_b.fx().set_flux_mix(_flux_b_mix.value());
    deck_b.fx().set_grit_intensity(_grit_b_intens.value());
    deck_b.fx().set_grit_mix(_grit_b_mix.value());

    deck_a.fx().set_flux_intensity(_flux_a_intens.value());
    deck_b.fx().set_flux_intensity(_flux_b_intens.value());
    deck_a.fx().set_flux_fb(_flux_a_fb.value());
    deck_b.fx().set_flux_fb(_flux_b_fb.value());
    

    auto speed_a = _deck_a_speed.value();
    auto speed_b = _deck_b_speed.value();
    // if (_touched.test(Alt)) {
    //     speed_a = _speed_map.norm2speed(speed_a);
    //     speed_b = _speed_map.norm2speed(speed_b);
    // }
    if (deck_a.mode() == Mode::Poly) deck_a.voxs().set_pitch(speed_a);
    else _middle_pitch_a = deck_a.voxs().set_speed(speed_a);

    if (deck_b.mode() == Mode::Poly) deck_b.voxs().set_pitch(speed_b);
    else _middle_pitch_b = deck_b.voxs().set_speed(speed_b);

    if(_pot_latency.is_passed()) {
        last_pot_moved_a = 99;
        last_pot_moved_b = 99;
    }

    // The LED refresh should run at least 200Hz for temporal dithering,
    // but faster is better
    if(_led_timer.HasPassedMs(2))
    {
        _led_timer.Restart();
        _hw.leds.Clear();
        _draw_leds();
        _hw.leds.Show();
    }
};

// Inputs ///////////////////////////////////
void CoreUI::read_cv() {
    auto& deck_a = _core.deck(Deck::A);

    auto& val = Expose::values();

    auto mix_mod_a = _hw.GetControlVoltageValue(Hardware::CV_MIX_A);
    auto cor_mix_mod_a = _calibrator.correct(Hardware::CV_MIX_A, mix_mod_a);
    val.miom_a = cor_mix_mod_a;
    deck_a.inout_mix_mod_in(cor_mix_mod_a);

    auto pos_size_mod_a = _hw.GetControlVoltageValue(Hardware::CV_SIZE_POS_A);
    auto cor_pos_size_mod_a = _calibrator.correct(Hardware::CV_SIZE_POS_A, pos_size_mod_a);
    val.pm_a = cor_pos_size_mod_a;
    deck_a.size_mod_in(cor_pos_size_mod_a);
    deck_a.start_mod_in(cor_pos_size_mod_a);
    
    volatile auto raw_cv_a = _hw.GetControlVoltageValue(Hardware::CV_V_OCT_A);
    volatile auto voct_a = _calibrator.correctVOctA(raw_cv_a);
    val.so_a = voct_a;
    auto speed_delta_a = _speed_map.bipolar_pitch2delta(voct_a);
    deck_a.voxs().pitch_speed_mod_in(speed_delta_a);

    auto& deck_b = _core.deck(Deck::B);

    auto mix_mod_b = _hw.GetControlVoltageValue(Hardware::CV_MIX_B);
    auto cor_mix_mod_b = _calibrator.correct(Hardware::CV_MIX_B, mix_mod_b);
    val.miom_b = cor_mix_mod_b;
    deck_b.inout_mix_mod_in(cor_mix_mod_b);

    auto pos_size_mod_b = _hw.GetControlVoltageValue(Hardware::CV_SIZE_POS_B);
    auto cor_pos_size_mod_b = _calibrator.correct(Hardware::CV_SIZE_POS_B, pos_size_mod_b);
    val.pm_b = cor_pos_size_mod_b;
    deck_b.size_mod_in(cor_pos_size_mod_b);
    deck_b.start_mod_in(cor_pos_size_mod_b);

    auto raw_cv_b = _hw.GetControlVoltageValue(Hardware::CV_V_OCT_B);
    auto voct_b = _calibrator.correctVOctB(raw_cv_b);
    val.so_b = voct_b;
    auto speed_delta_b = _speed_map.bipolar_pitch2delta(voct_b);
    deck_b.voxs().pitch_speed_mod_in(speed_delta_b);

    auto mix_mod = _hw.GetControlVoltageValue(Hardware::CV_CROSSFADE);
    auto cor_mix_mod = _calibrator.correct(Hardware::CV_CROSSFADE, mix_mod);
    val.cf = cor_mix_mod;
    _core.mix_mod_in(cor_mix_mod);
}
void CoreUI::_process_gate_in()
{ 
    auto a_high = _hw.GetGateInputAState();
    if (a_high && !_gate_in.test(0)) {
        _gate_a_latency.start();
    }
    _gate_in.set(0, a_high);
    if (_gate_a_latency.is_passed() && _gate_in.test(0)) {
        auto e = make_event();
        _core.deck(Deck::A).trigger(&e);
    }
    
    auto b_high = _hw.GetGateInputBState();
    if (b_high && !_gate_in.test(1)) {
        _gate_b_latency.start();
    }
    _gate_in.set(1, b_high);
    if (_gate_b_latency.is_passed() && _gate_in.test(1)) {
        auto e = make_event();
        _core.deck(Deck::B).trigger(&e);
    } 
}

// Knobs ////////////////////////////////////
void CoreUI::_process_ui_queue()
{
    auto& deck_a = _core.deck(Deck::A); 
    auto& deck_b = _core.deck(Deck::B);

    while(!_ui_queue.IsQueueEmpty())
    {
        auto is_alt_touched = _touched.test(Alt);
        auto event = _ui_queue.GetAndRemoveNextEvent();
        
        if (event.type == UiEventQueue::Event::EventType::potMoved) {
            auto val = event.asPotMoved.newPosition;
            switch (event.asPotMoved.id) {
                // DECK A //////////////////////////////////////
                case Hardware::CTRL_SOS_A: {
                    _flux_a_mix.process(val, _touched.test(FluxA));
                    _grit_a_mix.process(val, _touched.test(GritA));
                    auto fx_touched = _touched.test(FluxA) || _touched.test(GritA);
                    _click_mix.process(val, _hold_click_mix.passed() && !fx_touched);
                    _deck_a_mix.process(val, !_hold_click_mix.passed() && !is_alt_touched && !fx_touched);
                    _deck_a_feedback.process(val, is_alt_touched && !fx_touched);
                    break;
                }

                case Hardware::CTRL_SIZE_A:
                    deck_a.set_size(val);
                    break;

                case Hardware::CTRL_POS_A:
                    if(!_touched.test(FluxA)) {
                        deck_a.set_start(val);
                    };
                    _flux_a_fb.process(val, _touched.test(FluxA));
                    break;

                case Hardware::CTRL_ENV_A: 
                    deck_a.voxs().set_shape(val);
                    break;

                case Hardware::CTRL_PITCH_A: {
                    _flux_a_intens.process(val, _touched.test(FluxA));
                    _grit_a_intens.process(val, _touched.test(GritA));
                    _deck_a_speed.process(val, !_touched.test(FluxA) && !_touched.test(GritA));
                    break;
                }

                case Hardware::CTRL_MODFREQ_A: 
                    _core.mod(Deck::A).set_speed_norm(val);
                    break;

                case Hardware::CTRL_MOD_AMT_A: 
                    _core.mod(Deck::A).set_amp_norm(val);
                    break;

                // DECK B //////////////////////////////////////
                case Hardware::CTRL_SOS_B: {
                    _flux_b_mix.process(val, _touched.test(FluxB));
                    _grit_b_mix.process(val, _touched.test(GritB));
                    auto fx_touched = _touched.test(FluxB) || _touched.test(GritB);
                    _deck_b_mix.process(val, !is_alt_touched && !fx_touched);
                    _deck_b_feedback.process(val, is_alt_touched && !fx_touched);
                    break;
                }

                case Hardware::CTRL_SIZE_B: 
                    deck_b.set_size(val);
                    break;

                case Hardware::CTRL_POS_B: 
                    if(!_touched.test(FluxB)) {
                        deck_b.set_start(val);
                    };
                    _flux_b_fb.process(val, _touched.test(FluxB));
                    break;

                case Hardware::CTRL_ENV_B: 
                    deck_b.voxs().set_shape(val);
                    break;
                
                case Hardware::CTRL_PITCH_B: {
                    auto fb = _touched.test(FluxB);
                    auto gb = _touched.test(GritB);
                    _flux_b_intens.process(val, fb);
                    _grit_b_intens.process(val, gb);
                    _deck_b_speed.process(val, !fb && !gb);
                    break;
                }

                case Hardware::CTRL_MODFREQ_B: 
                    _core.mod(Deck::B).set_speed_norm(val);
                    break;

                case Hardware::CTRL_MOD_AMT_B: 
                    _core.mod(Deck::B).set_amp_norm(val);
                    break;

                case Hardware::CTRL_CROSSFADE:
                    _core.set_mix(val);
                    break;
            }

            _pot_latency.start();
            if(event.asPotMoved.id <= Hardware::CTRL_ENV_A)
                last_pot_moved_a = event.asPotMoved.id;
            else if(event.asPotMoved.id <= Hardware::CTRL_ENV_B)
                last_pot_moved_b = event.asPotMoved.id;
        }
    }
}

// MIDI /////////////////////////////////////
void CoreUI::_process_midi()
{
    _hw.midi_uart.Listen();
    while(_hw.midi_uart.HasEvents())
    {
        // auto event = _hw.midi_uart.PopEvent();
        // switch(event.type)
        // {
        //     case MidiMessageType::NoteOn:
        //         _midi_in_note_on = true;
        //         _midi_in_nn      = event.AsNoteOn().note;
        //         break;

        //     case MidiMessageType::NoteOff:
        //         if(event.AsNoteOff().note == _midi_in_nn) {
        //             _midi_in_note_on = false;
        //         }
        //         break;

        //     default: break;
        // }
    }
}

// Switchess ////////////////////////////////
void CoreUI::_process_switches() 
{
    auto& deck_a = _core.deck(Deck::A);
    auto& deck_b = _core.deck(Deck::B);

    // construct into 8-bit set from inverted bitmask state
    // (all inputs are inverted due to pullups)
    std::bitset<8> sr1 = ~_hw.GetShiftRegState(0);
    std::bitset<8> sr2 = ~_hw.GetShiftRegState(1);

    // Mode A/B/C switch (mutex)
    if(sr1.test(2)) _core.set_route(Route::GenerativeStereo);
    else if(sr1.test(3)) _core.set_route(Route::DoubleMono);
    else _core.set_route(Route::Stereo);

    // Mod A Type switch
    auto& mod_a = _core.mod(Deck::A);
    if(sr1.test(1)) {
        mod_a.set_type(Modulator::Type::Follow);
    }
    else {
        mod_a.set_type(Modulator::Type::LFO);
        if(sr1.test(0)) mod_a.set_lfo_type(LFO::Type::square);
        else mod_a.set_lfo_type(LFO::Type::random);
    }

    // Mode A switch
    if(sr1.test(6))         deck_a.set_mode(Mode::Chord);
    else if(sr1.test(7))    deck_a.set_mode(Mode::Mono);
    else                    deck_a.set_mode(Mode::Poly);

    // Size/Pos A switch
    deck_a.set_start_mod_on(sr1.test(5) || !sr1.test(4));
    deck_a.set_size_mod_on(sr1.test(4) || !sr1.test(5));

    // Mod B Type switch
    auto& mod_b = _core.mod(Deck::B);
    if(sr2.test(5)) {
        mod_b.set_type(Modulator::Type::Follow);
    }
    else {
        mod_b.set_type(Modulator::Type::LFO);
        if(sr2.test(4)) mod_b.set_lfo_type(LFO::Type::saw);
        else mod_b.set_lfo_type(LFO::Type::sine);
    }

    // Mode B switch
    if(sr2.test(2))         deck_b.set_mode(Mode::Chord);
    else if(sr2.test(3))    deck_b.set_mode(Mode::Mono);
    else                    deck_b.set_mode(Mode::Poly);

    // Size/Pos B switch
    deck_b.set_start_mod_on(sr2.test(1) || !sr2.test(0));
    deck_b.set_size_mod_on(sr2.test(0) || !sr2.test(1));

    // Manual tempo tap switch
    if(sr2.test(6)) {
        if (_was_tapped) return;
        _was_tapped = true;
        if (_calibrator.phase() == Calibrator::Phase::calibrating) {
            if (!_touched.test(Alt) && _calibrator.is_done()) _settings.write();
            _calibrator.apply_and_exit();
            return;
        }
        
        if (_touched.test(Alt)) {
            _core.driver().toggle_external_sync();
        } 
        else if (_touched.test(GritA)) {
            deck_a.fx().switch_mode();
        } 
        else if (_touched.test(GritB)) {
            deck_b.fx().switch_mode();
        }
        else {
            _core.driver().tap();
            if (!_hold_click_mix.is_holding()) {
                _hold_click_mix.begin();
            }
        }
    }
    else {
        _was_tapped = false;
        _hold_click_mix.end();
    }
}

// LEDs /////////////////////////////////////
void CoreUI::show_rec() {
    static auto led_count = 0;
    if (_led_on) {
        led_count ++;
        if (led_count == 10) {
            _led_on = false;
            led_count = 0;
        }
    }
}
void CoreUI::_on_tick() 
{
    _led_on = true;
}

int CoreUI::_get_color_mode(int mode)
{
      switch (mode) {
        case Mode::Poly: return kSliceColor; break;
        case Mode::Chord: return kDriftColor; break;
        default: return kReelColor; break;
    }
}
void CoreUI::_draw_leds() 
{
    if (_calibrator.phase() != Calibrator::Phase::idle) {
        _guide_calibration();
        return;
    }

    int mode_color_a = _get_color_mode(_core.deck(Deck::A).mode());
    _hw.leds.Set(Hardware::LED_ORBIT_A, _get_color_mode(_core.deck(Deck::A).fx().mode()), (_touched.test(GritA) || _core.deck(Deck::A).fx().grit_lock) ? 0.7f : 0.5f);
    _hw.leds.Set(Hardware::LED_DRIFT_A, mode_color_a, (_touched.test(FluxA) || _core.deck(Deck::A).fx().flux_lock) ? 0.5f : 0.25f);
    _hw.leds.Set(Hardware::LED_GATE_OUT_A, mode_color_a, 0.25f);
    _hw.leds.Set(Hardware::LED_SPOTY_SLIDER_A, 0xffffff, 1.f - _core.mix());
    
    auto cycle_a_color = _core.mod(Deck::A).type() == Modulator::Type::Follow ? mode_color_a : 0xffffff;
    _hw.leds.Set(Hardware::LED_CYCLE_A, cycle_a_color, _lfo_a);

    int mode_color_b = _get_color_mode(_core.deck(Deck::B).mode());
    _hw.leds.Set(Hardware::LED_ORBIT_B, _get_color_mode(_core.deck(Deck::B).fx().mode()), (_touched.test(GritB) || _core.deck(Deck::B).fx().grit_lock) ? 0.7f : 0.5f);
    _hw.leds.Set(Hardware::LED_DRIFT_B, mode_color_b, (_touched.test(FluxB) || _core.deck(Deck::B).fx().flux_lock) ? 0.5f : 0.25f);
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

    // MIDI INPUT ///////////////////////////////////////////
    // if(_midi_in_note_on)
    //     _hw.leds.Set(Hardware::LED_SPOTY_PAD, 0xff0000);
    auto& deck_a = _core.deck(Deck::A);
    auto& deck_b = _core.deck(Deck::B);

    // for(uint16_t i = 0; i < Hardware::kNumLedsPerRing; i++)
    // {
    //     // start at bottom, wrap clockwise
    //     uint16_t ledidx_a = Hardware::LED_RING_A + _play_inc_a;
    //     uint16_t ledidx_b = Hardware::LED_RING_B + _play_inc_b;
    //     if(i <= 16)
    //     {
    //         ledidx_a += (Hardware::kNumLedsPerRing / 2) - i;
    //         ledidx_b += (Hardware::kNumLedsPerRing / 2) - i;
    //     }
    //     else
    //     {
    //         ledidx_a += Hardware::kNumLedsPerRing - 1;
    //         ledidx_a -= (i - (Hardware::kNumLedsPerRing / 2 + 1));

    //         ledidx_b += Hardware::kNumLedsPerRing - 1;
    //         ledidx_b -= (i - (Hardware::kNumLedsPerRing / 2 + 1));
    //     }
    //     if (_touched.test(GritA)) {
    //         const uint16_t off = (uint16_t)((Hardware::kNumLedsPerRing * 6 + 6) / 12); // ~7 o'clock, rounded
    //         const uint16_t mi = (uint16_t)((off + Hardware::kNumLedsPerRing - (i % Hardware::kNumLedsPerRing)) % Hardware::kNumLedsPerRing);
    //         if (i < (uint16_t)(deck_a.fx().get_grit_intencity() * Hardware::kNumLedsPerRing)) {
    //             _hw.leds.Set(Hardware::LED_RING_A + mi, mode_color_a, deck_a.fx().get_grit_mix());
    //         }
    //     }
    //     else if(deck_a.is_playing())
    //     {
    //         if (!(i % 16)) _hw.leds.Set(ledidx_a, color_a, 0.6f);
    //     }
    //     else {
    //         _hw.leds.Set(Hardware::LED_RING_A + i, mode_color_a, 0.25f);
    //     }
        
    //     if (_touched.test(GritB)) {
    //         const uint16_t off = (uint16_t)((Hardware::kNumLedsPerRing * 6 + 6) / 12); // ~7 o'clock, rounded
    //         const uint16_t mi = (uint16_t)((off + Hardware::kNumLedsPerRing  - (i % Hardware::kNumLedsPerRing)) % Hardware::kNumLedsPerRing);
    //         if (i < (uint16_t)(deck_b.fx().get_grit_intencity() * Hardware::kNumLedsPerRing)) {
    //             _hw.leds.Set(Hardware::LED_RING_B + mi, mode_color_b, deck_b.fx().get_grit_mix());
    //         }
    //     }
    //     else if(deck_b.is_playing())
    //     {
    //         if (!(i % 16)) _hw.leds.Set(ledidx_b, color_b, 1.f);
    //     }
    //     else {
    //         _hw.leds.Set(Hardware::LED_RING_B + i, mode_color_b, 0.25f);
    //     }
    // }

    // if (_rotate_play_timer.HasPassedMs(50)) {
    //     if (_core.deck(Deck::A).slices().is_reverse()) {
    //         if (_play_inc_a++ == 15) _play_inc_a = 0;    
    //     }
    //     else {
    //         if (_play_inc_a-- == 0) _play_inc_a = 15;
    //     }
    //     if (_core.deck(Deck::B).slices().is_reverse()) {
    //         if (_play_inc_b++ == 15) _play_inc_b = 0;
    //     }
    //     else {
    //         if (_play_inc_b-- == 0) _play_inc_b = 15;
    //     }
    //     _rotate_play_timer.Restart();
    // }

    // auto color_a = _middle_pitch_a ? mode_color_a : 0xffffff;
    // auto color_b = _middle_pitch_b ? mode_color_b : 0xffffff;

    // auto& deck_a = _core.deck(Deck::A);
    // auto& deck_b = _core.deck(Deck::B);

    // for(uint16_t i = 0; i < Hardware::kNumLedsPerRing; i++)
    // {
    //     // start at bottom, wrap clockwise
    //     uint16_t ledidx_a = Hardware::LED_RING_A + _play_inc_a;
    //     uint16_t ledidx_b = Hardware::LED_RING_B + _play_inc_b;
    //     if(i <= 16)
    //     {
    //         ledidx_a += (Hardware::kNumLedsPerRing / 2) - i;
    //         ledidx_b += (Hardware::kNumLedsPerRing / 2) - i;
    //     }
    //     else
    //     {
    //         ledidx_a += Hardware::kNumLedsPerRing - 1;
    //         ledidx_a -= (i - (Hardware::kNumLedsPerRing / 2 + 1));

    //         ledidx_b += Hardware::kNumLedsPerRing - 1;
    //         ledidx_b -= (i - (Hardware::kNumLedsPerRing / 2 + 1));
    //     }
    //     if (_touched.test(GritA)) {
    //         _draw_ring_param(Hardware::LED_RING_A , i, mode_color_a, deck_a.fx().get_grit_intensity(), deck_a.fx().get_grit_mix());
    //     } 
    //     else if (_touched.test(FluxA)) {
    //         _draw_ring_param(Hardware::LED_RING_A, i, mode_color_a, deck_a.fx().get_flux_intensity(), deck_a.fx().get_flux_mix());
    //     }
    //     else if(deck_a.is_playing())
    //     {
    //         if (!(i % 16)) _hw.leds.Set(ledidx_a, color_a, 0.6f);
    //     }
    //     else {
    //         _hw.leds.Set(Hardware::LED_RING_A + i, mode_color_a, 0.25f);
    //     }
        
    //     if (_touched.test(GritB)) {
    //         _draw_ring_param(Hardware::LED_RING_B, i, mode_color_b, deck_b.fx().get_grit_intensity(), deck_b.fx().get_grit_mix());
    //      } 
    //      else if (_touched.test(FluxB)) {
    //         _draw_ring_param(Hardware::LED_RING_B, i, mode_color_b, deck_b.fx().get_flux_intensity(), deck_b.fx().get_flux_mix());
    //     }
    //     else if(deck_b.is_playing())
    //     {
    //         if (!(i % 16)) _hw.leds.Set(ledidx_b, color_b, 1.f);
    //     }
    //     else {
    //         _hw.leds.Set(Hardware::LED_RING_B + i, mode_color_b, 0.25f);
    //     }
    // }

    // --- MIDI INPUT ---
    // if(_midi_in_note_on)
    //     _hw.leds.Set(Hardware::LED_SPOTY_PAD, 0xff0000);
    
    if (_blink_timer.HasPassedMs(200)) {
        _show_rec_a = !_show_rec_a;
        _show_rec_b = !_show_rec_b;
        _blink_timer.Restart();
    }

    if (_hold_clear_a.is_holding()) {
        _hw.leds.Set(Hardware::LED_PLAY_A, 0xffffff, _hold_clear_a.inidcate() ? 1.f : 0.f);
    }
    else if (deck_a.is_armed()) {
        if (_core.deck(Deck::A).is_recording()) {
            _show_rec_a = true;
        }

        if (_show_rec_a) {
            _hw.leds.Set(Hardware::LED_PLAY_A, 0xff0000);
        }
    }
    else if (deck_a.is_playing()) {
        if (deck_a.voxs().is_reverse()) {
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

        if (_show_rec_b) {
            _hw.leds.Set(Hardware::LED_PLAY_B, 0xff0000);
        }
    }
    else if (deck_b.is_playing()) {
        if (deck_b.voxs().is_reverse()) {
            _hw.leds.Set(Hardware::LED_REV_B, mode_color_b);
        }
        else {
            _hw.leds.Set(Hardware::LED_PLAY_B, mode_color_b);
        }
    }

    if (_touched.test(Alt)) {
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

    _ring.clear();
    _ring.set_hex_color(color);
    _ring.set_brightness(.5f);

    // Pulse brightness between 0.5 and 0.8
    static float t = 0.0f;
    static float tt = 0.0f;
    t += 0.001f;
    tt += 0.0008f;
    if(tt > 1.0f) tt = 0.0f;
    float pulse_brightness = 0.5f + 0.2f * sinf(t * 2.0f * M_PI); 
    

    auto show_value_point = [&](MValue& m_value, uint16_t ctrl, uint16_t last_pot_moved) {
        if (!m_value._is_tracking && last_pot_moved == ctrl) {
            _ring.add_point(m_value._p_value, pulse_brightness);
        }
    };

    auto fluxPad = (ref == Deck::A) ? FluxA : FluxB;
    auto gritPad = (ref == Deck::A) ? GritA : GritB;
    uint16_t last_pot = (ref == Deck::A) ? last_pot_moved_a : last_pot_moved_b;

    // Draw Grit FX LED
    if(_touched.test(gritPad)) {
        _ring.set_brightness( daisysp::fclamp(deck.fx().get_grit_mix(), 0.2f, 1.0f));
        _ring.set_hex_color(_get_color_mode(deck.fx().mode()));
        _ring.set_segment(0.f, daisysp::fclamp(deck.fx().get_grit_intensity(), 0.1f, 1.0f)); 
        _ring.set_hex_color(0xff0000);
        _ring.set_point_hex_color(0xff0000);
        _ring.set_brightness(pulse_brightness);

         if (ref == Deck::A) {
            show_value_point(_grit_a_intens, Hardware::CTRL_PITCH_A, last_pot_moved_a);
            show_value_point(_grit_a_mix, Hardware::CTRL_SOS_A, last_pot_moved_a);
        } else if (ref == Deck::B) {
            show_value_point(_grit_b_intens, Hardware::CTRL_PITCH_B, last_pot_moved_b);
            show_value_point(_grit_b_mix, Hardware::CTRL_SOS_B, last_pot_moved_b);
        }
        
    }
    else if(_touched.test(fluxPad)) {
        float b = daisysp::fclamp(deck.fx().flux_mix, 0.25f, 0.75f);
        _ring.set_brightness( b);
        float size = daisysp::fmap(deck.fx().flux_fb, 0.05f, 0.4f);
        float intens =  deck.fx().flux_intensity;

        _ring.set_segment(intens - (size/2), intens + (size/2));
        _ring.set_point_hex_color(color);
        _ring.set_brightness(b + 0.1);
        _ring.add_point(intens, .1f);
        _ring.set_point_hex_color(0xff0000);
        _ring.set_brightness(pulse_brightness);

        if (ref == Deck::A) {
            show_value_point(_flux_a_intens, Hardware::CTRL_PITCH_A, last_pot_moved_a);
            show_value_point(_flux_a_mix, Hardware::CTRL_SOS_A, last_pot_moved_a);
            show_value_point(_flux_a_fb, Hardware::CTRL_POS_A, last_pot_moved_a);
        } else if (ref == Deck::B) {
            show_value_point(_flux_b_intens, Hardware::CTRL_PITCH_B, last_pot_moved_b);
            show_value_point(_flux_b_mix, Hardware::CTRL_SOS_B, last_pot_moved_b);
            show_value_point(_flux_b_fb, Hardware::CTRL_POS_B, last_pot_moved_b);
        }
    } 
    else if(last_pot == Hardware::CTRL_SOS_A || last_pot == Hardware::CTRL_SOS_B) {
        
        if (!(_touched.test(fluxPad) || _touched.test(gritPad))) {
            uint16_t ctrl = (ref == Deck::A) ? Hardware::CTRL_SOS_A : Hardware::CTRL_SOS_B;
            auto &feedback = (ref == Deck::A) ? _deck_a_feedback : _deck_b_feedback;
            auto &mix = (ref == Deck::A) ? _deck_a_mix : _deck_b_mix;
            auto &val = _touched.test(Alt) ? feedback : mix;

            _ring.set_hex_color(0xffffff);
            _ring.set_point_hex_color(0xff0000);
            float v = daisysp::fclamp(val.value(), 0.0f, 1.0f);
            show_value_point(val, ctrl, last_pot);   
            _ring.set_segment(v > 0.5f ? 0.5f : v, v > 0.5f ? v : 0.5f);
        }
    }
    else if (deck.is_recording() && !deck.is_overdubbing()) {
        _ring.set_segment(0.f, offset + size);
    }  
    else if (!deck.is_empty()) {
        _ring.set_segment(deck.norm_start(), deck.norm_start() + deck.norm_size());
        if (deck.is_playing()) {
            for (auto i = 0; i < Generator::kVoxCount; i++) {
                if (deck.envelope_at(i) > 0) {
                    auto ph = deck.norm_playhead_at(i);
                    _ring.add_point(ph, deck.envelope_at(i));
                }
            }
        }
    } else if (_core.deck(Deck::A).is_empty() &&  _core.deck(Deck::B).is_empty()) {
        _ring.set_brightness(pulse_brightness);
        _ring.set_hex_color(0x750000);
        _ring.set_segment(tt, tt + 0.2f);
    }
    auto led_ref = ref == Deck::A ? Hardware::LED_RING_A : Hardware::LED_RING_B;
    _ring.apply(_hw, led_ref);
}

// PADs /////////////////////////////////////
void CoreUI::_on_pad_touch(Hardware::Pad pad) 
{
    auto& driver = _core.driver();
    auto& deck_a = _core.deck(Deck::A);
    auto& deck_b = _core.deck(Deck::B);
    auto is_alt_touched = _touched.test(Alt);
    last_pot_moved_a = 99;
    last_pot_moved_b = 99;

    using P = Hardware::Pad;
    switch (pad) {
        case P::PlayA: _on_play_touch(Deck::A, false); break;
            
        case P::RevA: _on_play_touch(Deck::A, true); break;

        case P::FluxA: 
            _touched.set(FluxA);
            if (is_alt_touched) {
                deck_a.fx().toggle_flux_lock();
            } else {
                deck_a.fx().set_flux_on(true);
            }
            break;

        case P::GritA: 
            _touched.set(GritA);
            if (is_alt_touched) {
                deck_a.fx().toggle_grit_lock();
            }  else {
                deck_a.fx().set_grit_on(true);
            }
            break;
            
        case P::PlayB: _on_play_touch(Deck::B, false); break;

        case P::RevB: _on_play_touch(Deck::B, true); break;
        
        case P::FluxB: 
            _touched.set(FluxB);
             if (is_alt_touched) {
                deck_b.fx().toggle_flux_lock();
            } else {
                deck_b.fx().set_flux_on(true);
            }
            break;

        case P::GritB:
            _touched.set(GritB);
            if (is_alt_touched) {
                deck_b.fx().toggle_grit_lock();
            } 
            else {
                deck_b.fx().set_grit_on(true);
            }
            break;

        case P::SeqA: {
            if (_calibrator.phase() == Calibrator::Phase::calibrating) {
                _calibrator.previous();
                return;
            }
            if (is_alt_touched) {
                driver.toggle_sequence_armed(Deck::A);
                _hold_clear_a.begin();
            }
            else {
                auto e = make_event();
                deck_a.trigger(&e);
            }
            break;
        }
        case P::SeqB: {
            if (_calibrator.phase() == Calibrator::Phase::calibrating) {
                _calibrator.next();
                return;
            }
            if (is_alt_touched) {
                driver.toggle_sequence_armed(Deck::B);
                _hold_clear_b.begin();
            }
            else {
                auto e = make_event();
                deck_b.trigger(&e);    
            }
            break;
        }
        case P::Alt: 
            _touched.set(Alt);
            if (deck_a.track().is_recording()) {
                driver.set_sequence_armed(false, Deck::A);
            }
            if (deck_b.track().is_recording()) {
                driver.set_sequence_armed(false, Deck::B);
            }
            break;

        case P::Spot:
            if (_calibrator.phase() == Calibrator::Phase::calibrating) {
                _calibrator.collect();
            }
            break;

        default: break;
    }
};
void CoreUI::_on_pad_release(Hardware::Pad pad) 
{   
    using P = Hardware::Pad;
    switch (pad) {
        case P::SeqA: 
            _hold_clear_a.end();
            break;

        case P::SeqB:
            _hold_clear_b.end();
            break;

        case P::FluxA:
            _touched.reset(FluxA);
            _core.deck(Deck::A).fx().set_flux_on(false);
            break;

        case P::GritA:
            _touched.reset(GritA);
            _core.deck(Deck::A).fx().set_grit_on(false);
            break;

        case P::FluxB:
            _touched.reset(FluxB);
            _core.deck(Deck::B).fx().set_flux_on(false);
            break;

        case P::GritB:
            _touched.reset(GritB);
            _core.deck(Deck::B).fx().set_grit_on(false);
            break;

        case P::Alt: 
            _touched.reset(Alt);
            break;
        
        default: break;
    }
};
void CoreUI::_on_play_touch(const Deck::Ref ref, const bool reverse)
{
    auto& deck = _core.deck(ref);
    if (_touched.test(Alt)) {
        auto src = reverse ? Deck::Source::internal : Deck::Source::external;
        _core.set_source(src, ref);
        deck.toggle_recording();
    }
    else {
        deck.disarm();
        if (!deck.is_playing() || deck.voxs().is_reverse() == reverse) {
            _core.driver().toggle_play(ref);
        }
        deck.voxs().set_reverse(reverse);
    }
}


// Calibration //////////////////////////////
void CoreUI::calibrate(const bool recalibrate) {
    _calibrator.init(recalibrate);
}
uint32_t color_from_state(Calibrator::State state) {
    switch (state) {
        case Calibrator::State::collecting: return 0x0000ff; //blue
        case Calibrator::State::deviation:  return 0xff0000; //red
        case Calibrator::State::ok:         return 0x00ff00; //green
        default: /* waiting */              return 0xffffff; //white
    };
};
void CoreUI::_guide_calibration() {
    auto phase = _calibrator.phase();
    if (phase == Calibrator::Phase::storing) {
        return;
    }
    
    if (phase == Calibrator::Phase::error_storing) {
        return;
    }

    auto brightness = 0.8;
    auto step_led_id = Hardware::LED_LAST;
    switch (_calibrator.step()) {
        case Calibrator::Step::neg3v: step_led_id = Hardware::LED_REV_A; break;
        case Calibrator::Step::neg1v: step_led_id = Hardware::LED_PLAY_A; break;
        case Calibrator::Step::pos1v: step_led_id = Hardware::LED_PLAY_B; break;
        case Calibrator::Step::pos3v: step_led_id = Hardware::LED_REV_B; break;
    }
    if (step_led_id != Hardware::LED_LAST) {
        _hw.leds.Set(step_led_id, 0xffffff, brightness);
    }

    _hw.leds.Set(Hardware::LED_CYCLE_A, color_from_state(_calibrator.state_a()), brightness);
    _hw.leds.Set(Hardware::LED_CYCLE_B, color_from_state(_calibrator.state_b()), brightness);    
};
