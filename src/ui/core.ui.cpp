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
_clock_on      { false },
_was_tapped    { false },
_leds_loaded   { false }
{};

void CoreUI::init() {
    _hw.StartAdcs();

    _midi_timer.Init();

    for (int i = 0; i < Hardware::kNumAnalogControls; i++)
    {
        float val = _hw.GetPotValue(i);

        switch (i)
        {
            // FEEDBACK
            case Hardware::CTRL_FREQ:
                _core._engine.set_frequency(val);
                break;

            case Hardware::CTRL_BODY:
                _core._engine.set_body(val);
                break;

            case Hardware::CTRL_HIGH_PASS:
                _core._engine.set_hpf(val);
                break;

            case Hardware::CTRL_LOW_PASS:
                _core._engine.set_lpf(val);
                break;

            case Hardware::CTRL_FDBACK:
                _core._engine.set_feedback(val);
                break;

            // REVERB
            case Hardware::CTRL_VERB_SEND:
                _core._engine.set_reverb_send(val);
                break;

            case Hardware::CTRL_VERB_DECAY:
                _core._engine.set_reverb_decay(val);
                break;

            // DELAY
            case Hardware::CTRL_DELATY_REPS:
                _core._engine.set_delay_reps(val);
                break;

            case Hardware::CTRL_DELAY_SEND:
                _core._engine.set_delay_send(val);
                break;

            case Hardware::CTRL_DELAY_SPEED:
                _core._engine.set_delay_speed(val);
                break;

            // MOD (parametri core)
            case Hardware::CTRL_ANIMATE:
                _core.params.animate.process(val,true);
                break;

            case Hardware::CTRL_PUMP:
                _core.params.pump_depth.process(val,true);
                break;

            // I/O
            case Hardware::CTRL_INPUT:
                _core.params.input_level.process(val,true);
                break;

            case Hardware::CTRL_OUTPUT:
                _core._engine.set_output_level(val);
                break;
        }
    }

    _led_timer.Init();
    _startup_timer.Init();

    _click_mix.set(0.f);

    _hold_clear.init();
    _pot_monitor.Init(_ui_queue, _hw, 500, 0.01f, 0.005f);

    using namespace std::placeholders;

    auto on_tick = std::bind(&CoreUI::_on_tick, this);
    _core.set_on_tick(on_tick);
    
};

void CoreUI::process() 
{
    _hw.ProcessDigitalControls();
    _pot_monitor.Process();;
    _process_ui_queue();
    _process_midi();
    _process_switches();
    _process_gate_in();

    //FEEDBACK//
    // _core._engine.set_frequency(_core.params.frequency.value());
    // _core._engine.set_feedback(_core.params.feedback.value());
    // _core._engine.set_body(_core.params.body.value());
    // _core._engine.set_lpf(_core.params.lpf.value());
    // _core._engine.set_hpf(_core.params.hpf.value());
    //REVERB//
    // _core._engine.set_reverb_send(_core.params.reverb_send.value());
    // _core._engine.set_reverb_decay(_core.params.reverb_decay.value());
    //DELAY//
    // _core._engine.set_delay_speed(_core.params.delay_speed.value());
    // _core._engine.set_delay_reps(_core.params.delay_reps.value());
    // _core._engine.set_delay_send(_core.params.delay_send.value());
    //MOD//

    _core._engine.set_pump_depth(_core.params.pump_depth.value());
    _core._engine.set_pump_decay(_core.params.pump_decay.value());

    //I/O//
    _core._engine.set_input_level(_core.params.input_level.value());
    _core._engine.set_dj_filter(_core.params.dj.value());
    // _core._engine.set_output_level(_core.params.output_level.value());
    
    // Modified libDaisy MIDI handlers require explicit call to transmit
    // enqueued messages instead of blocking every time a message is sent

    if (_midi_timer.HasPassedMs(500)) {
        if (_midi_sent_note_on) {
            _hw.midi_uart.EnqueueMessage(MidiTxMessage::NoteOff(1, 60, 127));
        }
        else {
            _hw.midi_uart.EnqueueMessage(MidiTxMessage::NoteOn(1, 60, 127));
        }
        _midi_sent_note_on = !_midi_sent_note_on;
        _midi_timer.Restart();
    }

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

// Gate /////////////////////////////////////
void CoreUI::_process_gate_in()
{ 
    trigIn = _hw.GetClockInputState();

    if(trigIn) {
        if (_was_triggered) return;
        _core._engine.trigger_envelope();
        _was_triggered = true;
        if (_first_trigger){
        _core._engine.set_trigger_source(true);
        _first_trigger = false;
        }
    }
    else {
        _was_triggered = false;
    }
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

                //FEEDBACK//
                case Hardware::CTRL_FREQ:  {
                    _core._engine.set_frequency(val);
                    _core.params.frequency.process(val, true);
                } break;
                case Hardware::CTRL_BODY: {
                    _core._engine.set_body(val);
                 } break;
                case Hardware::CTRL_HIGH_PASS: {
                    _core._engine.set_hpf(val);
                    _core.params.hpf.process(val, true);
                } break;
                case Hardware::CTRL_LOW_PASS:  {
                   _core._engine.set_lpf(val);
                } break;
                case Hardware::CTRL_FDBACK: {
                   _core._engine.set_feedback(val);
                } break;

                //REVERB//
                case Hardware::CTRL_VERB_SEND: {
                    _core._engine.set_reverb_send(val);
                } break;
                case Hardware::CTRL_VERB_DECAY: {
                    _core._engine.set_reverb_decay(val);
                } break;

                //DELAY//
                case Hardware::CTRL_DELATY_REPS: {
                    _core._engine.set_delay_reps(val);
                    break;
                }
                case Hardware::CTRL_DELAY_SEND: {
                    _core._engine.set_delay_send(val);
                    break;
                }
                case Hardware::CTRL_DELAY_SPEED: {
                    _core._engine.set_delay_speed(val);
                    break;
                }

                //MOD//
                case Hardware::CTRL_ANIMATE: {
                    _core._engine.set_animate(val);
                    break;
                }
                case Hardware::CTRL_PUMP: {
                    _core.params.pump_depth.process(val, !swPush);
                    _core.params.pump_decay.process(val, swPush);
                    break;
                }

                //I/O//
                case Hardware::CTRL_INPUT: {
                    _core.params.input_level.process(val, !swPush);
                    _core.params.dj.process(val, swPush);
                    break;
                }
                case Hardware::CTRL_OUTPUT: {
                    _core._engine.set_output_level(val);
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
        auto event = _hw.midi_uart.PopEvent();
        switch(event.type)
        {
            case MidiMessageType::NoteOn:
                _midi_in_note_on = true;
                break;

            case MidiMessageType::NoteOff:
                _midi_in_note_on = false;
                break;

            default: break;
        }
    }
}

// Button ////////////////////////////////
void CoreUI::_process_switches() 
{
    swPush = _hw.GetSwPushState();

     if(swPush) {
        if (_was_tapped) return;
        _was_tapped = true;
        
        // if (_touched.test(ALT)) {
        //     _core.toggle_external_sync();
        // } 
        // else {
            _core.tap();
        //}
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

// // Calibration //////////////////////////////
// void CoreUI::calibrate(const bool recalibrate) {
//     _calibrator.init(recalibrate);
// }
