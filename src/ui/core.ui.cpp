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
_calibrator    { Calibrator(hw, settings) },
_led_on        { false },
_was_tapped    { false },
_leds_loaded   { false }
{};

void CoreUI::init() {
    _hw.StartAdcs();

    _led_timer.Init();
    _startup_timer.Init();

    _click_mix.set(0.f);


    _pot_monitor.Init(_ui_queue, _hw, 500, 0.005f, 0.002f);

    using namespace std::placeholders;
    auto on_touch = std::bind(&CoreUI::_on_pad_touch, this, _1);
    auto on_release = std::bind(&CoreUI::_on_pad_release, this, _1);
    _hw.SetOnTouch(on_touch);
    _hw.SetOnRelease(on_release);

    // auto on_tick = std::bind(&CoreUI::_on_tick, this);
    // _core.driver().set_on_tick(on_tick);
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

    _core._engine.set_frequency(_core.params.frequency.value.value());
    _core._engine.set_feedback(_core.params.feedback.value.value());
    _core._engine.set_body(_core.params.body.value.value());
    _core._engine.set_lpf(_core.params.lpf.value.value());
    _core._engine.set_hpf(_core.params.hpf.value.value());
    _core._engine.set_reverb_mix(_core.params.reverb_mix.value.value());
    _core._engine.set_reverb_decay(_core.params.reverb_decay.value.value());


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
   
}
void CoreUI::_process_gate_in()
{ 
    
}

void CoreUI::_process_modulator_pads(auto& param, float val) {
    bool touched_modulator = (_touched.test(SeqA) || _touched.test(SeqB));
    param.value.process(val, !touched_modulator); // process the value if no modulator pad is touched
    param.lfo1_amount.process(val, _touched.test(SeqA));
    param.lfo2_amount.process(val, _touched.test(SeqB));

    // TODO PROCESS THE ENVELOPES
}

// Knobs ////////////////////////////////////
void CoreUI::_process_ui_queue()
{

    while(!_ui_queue.IsQueueEmpty())
    {
        auto event = _ui_queue.GetAndRemoveNextEvent();
        if (event.type == UiEventQueue::Event::EventType::potMoved) {
            auto val = event.asPotMoved.newPosition;
            _moved.set(event.asPotMoved.id);
            switch (event.asPotMoved.id) {
                // DECK A //////////////////////////////////////
                case Hardware::CTRL_SOS_A: break;

                case Hardware::CTRL_SIZE_A: {
                    _process_modulator_pads(_core.params.reverb_decay, val);
                } break;

                case Hardware::CTRL_POS_A:  {
                    _process_modulator_pads(_core.params.reverb_mix, val);
                } break;

                case Hardware::CTRL_ENV_A:  {
                    _process_modulator_pads(_core.params.frequency, val);
                } break;
                case Hardware::CTRL_PITCH_A: {
                    _process_modulator_pads(_core.params.body, val);
                 } break;

                case Hardware::CTRL_MODFREQ_A:  _core.mod(Modulator::A).set_speed_norm(val); break;

                case Hardware::CTRL_MOD_AMT_A:  _core.mod(Modulator::A).set_amp_norm(val); break;

                // DECK B //////////////////////////////////////
                case Hardware::CTRL_SOS_B: break;

                case Hardware::CTRL_SIZE_B: {
                    _process_modulator_pads(_core.params.hpf, val);
                } break;

                case Hardware::CTRL_POS_B:  {
                    _process_modulator_pads(_core.params.lpf, val);
                } break;

                case Hardware::CTRL_ENV_B:  _core._env.set_shape(val); break;
                
                case Hardware::CTRL_PITCH_B: {
                    _process_modulator_pads(_core.params.feedback, val);
                } break;

                case Hardware::CTRL_MODFREQ_B:  _core.mod(Modulator::B).set_speed_norm(val); break;

                case Hardware::CTRL_MOD_AMT_B:  _core.mod(Modulator::B).set_amp_norm(val);  break;


                case Hardware::CTRL_CROSSFADE: _core._env.set_length(val); break;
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

    // construct into 8-bit set from inverted bitmask state
    // (all inputs are inverted due to pullups)
    std::bitset<8> sr1 = ~_hw.GetShiftRegState(0);
    std::bitset<8> sr2 = ~_hw.GetShiftRegState(1);

    // Mode A/B/C switch (mutex)
    if(sr1.test(2)) _core.set_route(Route::GenerativeStereo);
    else if(sr1.test(3)) _core.set_route(Route::DoubleMono);
    else _core.set_route(Route::Stereo);

    // Mod A Type switch
    auto& mod_a = _core.mod(Modulator::A);
    if(sr1.test(1)) {
        mod_a.set_type(Modulator::Type::Follow);
    }
    else {
        mod_a.set_type(Modulator::Type::LFO);
        if(sr1.test(0)) mod_a.set_lfo_type(LFO::Type::square);
        else mod_a.set_lfo_type(LFO::Type::random);
    }

    // Mode A switch
    if(sr1.test(6))         _core._engine.SetDroneMode(true);
    else if(sr1.test(7))    _core._engine.SetDroneMode(false);
    else                    _core._engine.SetDroneMode(true);


    // Mod B Type switch
    auto& mod_b = _core.mod(Modulator::B);
    if(sr2.test(5)) {
        mod_b.set_type(Modulator::Type::Follow);
    }
    else {
        mod_b.set_type(Modulator::Type::LFO);
        if(sr2.test(4)) mod_b.set_lfo_type(LFO::Type::saw);
        else mod_b.set_lfo_type(LFO::Type::sine);
    }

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
            // _core.driver().toggle_external_sync();
        } 
        else {
            // _core.driver().tap();
            if (!_hold_click_mix.is_holding()) {
                _hold_click_mix.begin();
            }
        }
    }
    else {
        if(_was_tapped) {
            last_pot_moved = 99;
        }
        _was_tapped = false;
        _hold_click_mix.end();   
    }
}

// LEDs /////////////////////////////////////

void CoreUI::_on_tick() 
{
    _led_on = true;
}

// PADs /////////////////////////////////////
void CoreUI::_on_pad_touch(Hardware::Pad pad) 
{
    last_pot_moved = 99;

    using P = Hardware::Pad;
    switch (pad) {
        case P::PlayA: break;
            
        case P::RevA: break;

        case P::FluxA: break;

        case P::GritA: break;
            
        case P::PlayB: break;

        case P::RevB: _core._env.trigger(); break;
        
        case P::FluxB: _core._engine.DroneMode(); break;

        case P::GritB: break;

        case P::SeqA: {
            _touched.set(SeqA);
            if (_calibrator.phase() == Calibrator::Phase::calibrating) {
                _calibrator.previous();
                return;
            }
           
            break;
        }
        case P::SeqB: {
            _touched.set(SeqB);
            if (_calibrator.phase() == Calibrator::Phase::calibrating) {
                _calibrator.next();
                return;
            }
           
            break;
        }
        case P::Alt: 
            _touched.set(Alt);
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
        case P::SeqA: _touched.reset(SeqA); break;
        case P::SeqB: _touched.reset(SeqB); break;
        case P::FluxA: _touched.reset(FluxA); break;
        case P::GritA: _touched.reset(GritA); break;
        case P::FluxB: _touched.reset(FluxB); break;
        case P::GritB: _touched.reset(GritB); break;
        case P::Alt: _touched.reset(Alt); break;
        case P::RevB: _core._env.release(); break;
        default: break;
    }
};

// Calibration //////////////////////////////
void CoreUI::calibrate(const bool recalibrate) {
    _calibrator.init(recalibrate);
}
