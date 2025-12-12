#include "core.ui.h"
#include "Utility/dsp.h"
#include "config.h"

using namespace spotykach;
using namespace infrasonic;
using namespace daisy;

CoreUI::CoreUI(Hardware& hw, Core& core, Settings& settings):
_hw            { hw },
_core          { core },
_settings      { settings },
_clock_on        { false },
_was_tapped    { false },
_leds_loaded   { false }
{};

void CoreUI::init() {
    _hw.StartAdcs();

    _led_timer.Init();
    _startup_timer.Init();

    _click_mix.set(0.f);

    _hold_clear.init();
    _pot_monitor.Init(_ui_queue, _hw, 500, 0.01f, 0.005f);

    using namespace std::placeholders;
    auto on_touch = std::bind(&CoreUI::_on_pad_touch, this, _1);
    auto on_release = std::bind(&CoreUI::_on_pad_release, this, _1);
    _hw.SetOnTouch(on_touch);
    _hw.SetOnRelease(on_release);

    auto on_tick = std::bind(&CoreUI::_on_tick, this);
    _core.set_on_tick(on_tick);
};

void CoreUI::process() 
{
    _hw.ProcessDigitalControls();
    _pot_monitor.Process();
    _hw.ProcessPads();
    _process_ui_queue();
    _process_midi();
    _process_switches();

    _core._engine.set_frequency(_core.params.frequency.value.value());
    _core._engine.set_divider(_core.params.divider.value.value());
    _core._engine.set_feedback(_core.params.feedback.value.value());
    _core._engine.set_body(_core.params.body.value.value());
    _core._engine.set_lpf(_core.params.lpf.value.value());
    _core._engine.set_hpf(_core.params.hpf.value.value());
    _core._engine.set_dj_filter(_core.params.dj.value.value());
    _core._engine.set_reverb_mix(_core.params.reverb_send.value.value());
    _core._engine.set_reverb_decay(_core.params.reverb_decay.value.value());
    _core._engine.Set_Input_Level(_core.params.input_level.value.value());
    _core._engine.set_reverb_send(_core.params.reverb_send.value.value());
    _core._engine.set_brightness(_core.params.brightness.value.value());
    _core._engine.set_structure(_core.params.structure.value.value());
    _core._engine.set_damping(_core.params.damping.value.value());
    _core._engine.set_mult(_core.params.mult.value.value());

    _core.mod().set_envelope_shape(Modulator::Ref::A, _core.params.env_a_shape.value.value());
    _core.mod().set_envelope_shape(Modulator::Ref::B, _core.params.env_b_shape.value.value());
    _core.mod().set_envelope_length(Modulator::Ref::A, _core.params.env_a_length.value.value());
    _core.mod().set_envelope_length(Modulator::Ref::B, _core.params.env_b_length.value.value());
    
    _core.mod().set_speed_norm(_core.params.lfo_rate.value.value());
    _core.mod().set_follower_speed_norm(_core.params.follower_speed.value.value());

    // Modified libDaisy MIDI handlers require explicit call to transmit
    // enqueued messages instead of blocking every time a message is sent
    _hw.midi_uart.TransmitEnqueuedMessages();

    if (!_is_init) {
        _is_init = _startup_timer.HasPassedMs(1000);
    }

    _hold_click_mix.process();
    _core.set_click_mix(_click_mix.value());
    
    if(_pot_latency.is_passed()) {
        last_pot_moved = 99;
    }

    if (_hold_clear.process()) {
        _hold_clear.end();
        if(_touched.test(LFO)) {
            _core.params.clear_modulator(ParameterManager::Type::LFO);
        } else if(_touched.test(ENV_A)) {
            _core.params.clear_modulator(ParameterManager::Type::ENV_A);
        } else if(_touched.test(ENV_B)) {
            _core.params.clear_modulator(ParameterManager::Type::ENV_B);
        } else if(_touched.test(INPUT)) {
            _core.params.clear_modulator(ParameterManager::Type::FOLLOWER);
        } else if (_touched.test(PAD0)) {
            _core.params.clear_step(0);
        } else if (_touched.test(PAD1)) {
            _core.params.clear_step(1);
        } else if (_touched.test(PAD2)) {
            _core.params.clear_step(2);
        } else if (_touched.test(PAD3)) {
            _core.params.clear_step(3);
        }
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

int CoreUI::get_step_pad() { 
    if(_touched.test(PAD0)) return 0;
    else if(_touched.test(PAD1)) return 1;
    else if(_touched.test(PAD2)) return 2;
    else if(_touched.test(PAD3)) return 3;
    else return -1;
}


void CoreUI::_process_modulator_pads(auto& param, float val) {

    bool mod_LFO     = _touched.test(LFO);
    bool mod_ENV_A   = _touched.test(ENV_A);
    bool mod_ENV_B   = _touched.test(ENV_B);
    bool mod_FOLLOW  = _touched.test(INPUT);

    if (&param == &_core.params.env_a_length ||
        &param == &_core.params.env_a_shape)
    {
        mod_ENV_A = false;
    }
    if (&param == &_core.params.env_b_length ||
        &param == &_core.params.env_b_shape)
    {
        mod_ENV_B = false;
    }
    if (&param == &_core.params.lfo_rate)
    {
        mod_LFO = false;
    }
    if (&param == &_core.params.follower_speed)
    {
        mod_FOLLOW = false;
    }
    
    // if a step pad is touched, store the value in the step instead of processing normally
    if(get_step_pad() != -1) {
        _core.params.store_step(get_step_pad(), param, val);
    } else {
        param.value.process(val, !(mod_LFO || mod_ENV_A || mod_ENV_B || mod_FOLLOW)); // only process normally if no modulator is touched
    }

    volatile float offset = val - param.value.value();

    if(abs(offset) < 0.001f) {
        offset = 0.f;
    }

    // process the attenuator values
    param.lfo_amount.process(offset, mod_LFO);
    param.env_a_amount.process(offset, mod_ENV_A);
    param.env_b_amount.process(offset, mod_ENV_B);
    param.follower_amount.process(offset, mod_FOLLOW);
    
}

// Knobs ////////////////////////////////////
void CoreUI::_process_ui_queue()
{

    while(!_ui_queue.IsQueueEmpty())
    {
        auto event = _ui_queue.GetAndRemoveNextEvent();
        if (event.type == UiEventQueue::Event::EventType::potMoved) {
            auto val = event.asPotMoved.newPosition;
            _moved.set(event.asPotMoved.id); // use this instead of last pot moved
            switch (event.asPotMoved.id) {

                //REVERB//
                case Hardware::CTRL_VERB_SEND: {
                    _process_modulator_pads(_core.params.reverb_send, val);
                    _process_modulator_pads(_core.params.follower_speed, val);
                    _process_modulator_pads(_core.params.divider, val);
                } break;
                case Hardware::CTRL_VERB_DECAY: {
                    _process_modulator_pads(_core.params.reverb_decay, val);
                } break;
                case Hardware::CTRL_VERB_MIX:  {
                    _process_modulator_pads(_core.params.reverb_mix, val);
                    _process_modulator_pads(_core.params.mult, val);
                } break;

                //FEEDBACK//
                case Hardware::CTRL_FREQ:  {
                    _process_modulator_pads(_core.params.frequency, val);
                    _process_modulator_pads(_core.params.brightness, val);
                } break;
                case Hardware::CTRL_BODY: {
                    _process_modulator_pads(_core.params.body, val);
                    _process_modulator_pads(_core.params.structure, val);
                 } break;
                case Hardware::CTRL_HIGH_PASS: {
                    _process_modulator_pads(_core.params.hpf, val);
                } break;
                case Hardware::CTRL_LOW_PASS:  {
                    _process_modulator_pads(_core.params.lpf, val);
                } break;
                case Hardware::CTRL_FDBACK: {
                    _process_modulator_pads(_core.params.feedback, val);
                    _process_modulator_pads(_core.params.damping, val);
                } break;

                //LFO//
                case Hardware::CTRL_LFO_RATE: {
                    _process_modulator_pads(_core.params.lfo_rate, val); 
                    break;
                }

                //ENVELOPES//
                case Hardware::CTRL_ENV_SHAPE_A: {
                    _process_modulator_pads(_core.params.dj, val); 
                    _process_modulator_pads(_core.params.env_a_shape, val);
                    break;
                }
                case Hardware::CTRL_ENV_SHAPE_B: {
                    _process_modulator_pads(_core.params.env_b_shape, val); 
                    break;
                }
                case Hardware::CTRL_ENV_LEN_A: {
                    _process_modulator_pads(_core.params.input_level, val); 
                    _process_modulator_pads(_core.params.env_a_length, val);
                    break;
                }
                case Hardware::CTRL_ENV_LEN_B: {
                    _process_modulator_pads(_core.params.env_b_length, val); 
                    break;
                }
            }

            _pot_latency.start();

            last_pot_moved = event.asPotMoved.id;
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
    bool swA = _hw.GetSw1AState();
    bool swB = _hw.GetSw1BState();
    bool swPush = _hw.GetSwPushState();


    if (!swA && !swB) { // centered
        _core.mod().set_lfo_type(LFO::Type::square);
    } else if (!swA && swB) { // up
        _core.mod().set_lfo_type(LFO::Type::saw);
    } else { // down

        _core.mod().set_lfo_type(LFO::Type::sine);
    }

     if(swPush) {
        if (_was_tapped) return;
        _was_tapped = true;
        
        if (_touched.test(ALT)) {
            _core.toggle_external_sync();
        } 
        else {
            _core.tap();
        }
    }
    else {
        _was_tapped = false;
    }
}

// LEDs /////////////////////////////////////
void CoreUI::clock_led() {
    static auto led_count = 0;
    if (_clock_on) {
        led_count ++;
        if (led_count == 10) {
            _clock_on = false;
            led_count = 0;
        }
    }
}

void CoreUI::_on_tick() 
{
    _clock_on = true;
}

// PADs /////////////////////////////////////
void CoreUI::_on_pad_touch(Hardware::Pad pad) 
{
    last_pot_moved = 99;
    bool is_alt_touched = _touched.test(ALT);

    using P = Hardware::Pad;
    switch (pad) {
        case P::ENV_A: {
            _touched.set(ENV_A);
            if(!_core.mod().envelope_get_loop(Modulator::Ref::A)) {
                _core.mod().envelope_trigger(Modulator::Ref::A);
            }

            if(is_alt_touched) {
                _core.mod().envelope_set_loop(Modulator::Ref::A, !_core.mod().envelope_get_loop(Modulator::Ref::A));
                _hold_clear.begin();
            }
            break;
        }
            
        case P::ENV_B: {
            _touched.set(ENV_B); 
            if(!_core.mod().envelope_get_loop(Modulator::Ref::B)) {
                _core.mod().envelope_trigger(Modulator::Ref::B);
            }
            
            if(is_alt_touched) {
                _core.mod().envelope_set_loop(Modulator::Ref::B, !_core.mod().envelope_get_loop(Modulator::Ref::B));
                _hold_clear.begin();
            }
            break;
        }

        case P::ALT: _touched.set(ALT); break;

        case P::LFO: { 
             _touched.set(LFO);
             if(is_alt_touched) {
                _hold_clear.begin();
             }
            break;
        }
            
        case P::INPUT: {
            _touched.set(INPUT);
            if(is_alt_touched) {
                _hold_clear.begin();
             }
            break;
        }
        
        case P::PAD0: if(is_alt_touched) { _hold_clear.begin(); } ; _touched.set(PAD0);  break;
        case P::PAD1: if(is_alt_touched) { _hold_clear.begin(); } ; _touched.set(PAD1);  break;
        case P::PAD2: if(is_alt_touched) { _hold_clear.begin(); } ; _touched.set(PAD2);  break;
        case P::PAD3: if(is_alt_touched) { _hold_clear.begin(); } ; _touched.set(PAD3);  break;
        
        default: break;
    }   
};

void CoreUI::_on_pad_release(Hardware::Pad pad) 
{   

    last_pot_moved = Hardware::CTRL_LAST;
    using P = Hardware::Pad;

    switch (pad) {
        case P::ENV_A: {
            _touched.reset(ENV_A);
            
            if(!_core.mod().envelope_get_loop(Modulator::Ref::A)) {
                _core.mod().envelope_release(Modulator::Ref::A);
            } 
            
            break;
        }
        case P::ENV_B: {
            _touched.reset(ENV_B);

            if(!_core.mod().envelope_get_loop(Modulator::Ref::B)){
                _core.mod().envelope_release(Modulator::Ref::B);
            } 
            
            break;
        }
        case P::ALT: _touched.reset(ALT); break;
        case P::LFO: _hold_clear.end(); _touched.reset(LFO); break;
        case P::INPUT: _hold_clear.end(); _touched.reset(INPUT); _touched.reset(INPUT); break;
        case P::PAD0: _hold_clear.end(); _touched.reset(PAD0); _core._engine.note_off(1);  break;
        case P::PAD1: _hold_clear.end(); _touched.reset(PAD1); _core._engine.note_off(2);  break;
        case P::PAD2:_hold_clear.end(); _touched.reset(PAD2); _core._engine.note_off(3); break;
        case P::PAD3: _hold_clear.end(); _touched.reset(PAD3); _core._engine.note_off(4); break;
        default: break;
    }
};

// // Calibration //////////////////////////////
// void CoreUI::calibrate(const bool recalibrate) {
//     _calibrator.init(recalibrate);
// }
