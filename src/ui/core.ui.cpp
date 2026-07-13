#include "core.ui.h"
#include "Utility/dsp.h"
#include "config.h"
#include "expose.h"

using namespace daisy;
using namespace infrasonic;
using namespace synthux::audrey;

CoreUI::CoreUI(Hardware& hw, Core& core, Settings& settings):
_hw            { hw },
_core          { core },
_settings      { settings },
_leds_loaded   { false }
{};

void CoreUI::init() {
    _hw.StartAdcs();

    for (uint8_t ctrl = 0; ctrl < Hardware::kNumAnalogControls; ctrl++) {
        float val = _hw.GetPotValue(ctrl);
        switch (ctrl) {
            case Hardware::CTRL_FREQ:        _core.fb_engine().set_frequency_norm(val); break;
            case Hardware::CTRL_BODY:        _core.fb_engine().set_body_norm(val); _core.fx_engine().set_chorus_norm(val); break;
            case Hardware::CTRL_HIGH_PASS:   _core.fb_engine().set_hpf_norm(val); break;
            case Hardware::CTRL_LOW_PASS:    _core.fb_engine().set_lpf_norm(val); break;
            case Hardware::CTRL_FDBACK:      _core.fb_engine().set_feedback_norm(val); break;
            case Hardware::CTRL_VERB_SEND:   _core.set_reverb_send_norm(val); break;
            case Hardware::CTRL_VERB_DECAY:  _core.set_reverb_decay_norm(val); break;
            case Hardware::CTRL_DELATY_REPS: _core.set_echo_fb_norm(val); break;
            case Hardware::CTRL_DELAY_SEND:  _core.set_echo_send_norm(val); break;
            case Hardware::CTRL_DELAY_SPEED: _core.set_echo_speed_norm(val); break;
            case Hardware::CTRL_FADER:     _core.params().animate.process(val,true); break;
            case Hardware::CTRL_PUMP:        _core.params().pump_depth.process(val,true); break;
            case Hardware::CTRL_INPUT:       _core.params().input_level.process(val,true); _core.set_mix_norm(val); break;
            case Hardware::CTRL_OUTPUT:      _core.set_output_level_norm(val); break;
        }
    }

    _led_timer.Init();
    _startup_timer.Init();

    _touch.init(&_hw, &_core);

    _pot_monitor.Init(_ui_queue, _hw, 500, 0.01f, 0.005f);
};

void CoreUI::process() 
{
    _hw.ProcessDigitalControls();
    _pot_monitor.Process();
    _touch.process();
    _process_ui_queue();
    _process_midi();
    _process_switches();

    _hw.midi_uart.TransmitEnqueuedMessages();

    if (!_is_init) {
        _is_init = _startup_timer.HasPassedMs(1000);
    }

    auto& fx = _core.fx_engine();
    if (_touch.has_touch()) {
        fx.set_resonator_on(true);
        auto idx = _touch.fx_touch_idx(_fx_reso_freq.size());
        auto freq_norm = _fx_reso_freq[idx].value();
        auto freq_mult = infrasonic::map(freq_norm, 0.f, 1.f, .5f, 2.f);
        fx.set_resonator_freq_mult(freq_mult);
    }
    else {
        fx.set_resonator_on(false);
    }

    if (_pot_latency.is_passed()) {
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

// Knobs ////////////////////////////////////
void CoreUI::_process_ui_queue()
{
    while (!_ui_queue.IsQueueEmpty()) {
        auto event = _ui_queue.GetAndRemoveNextEvent();
        if (event.type == UiEventQueue::Event::EventType::potMoved) {
            auto val = event.asPotMoved.newPosition;
            switch (event.asPotMoved.id) {
                case Hardware::CTRL_FREQ: {
                    _core.fb_engine().set_frequency_norm(val);
                    _core.fx_engine().set_resonator_freq_norm(val);
                    _core.params().frequency.process(val, true);
                    break;
                }
                case Hardware::CTRL_BODY: {
                    _core.fb_engine().set_body_norm(val);
                    _core.fx_engine().set_chorus_norm(val);
                    break;
                }
                case Hardware::CTRL_HIGH_PASS: {
                    _core.fb_engine().set_hpf_norm(val);
                    _core.fx_engine().set_hpf_norm(val);
                    break;
                } 
                case Hardware::CTRL_LOW_PASS: {
                   _core.fb_engine().set_lpf_norm(val);
                   _core.fx_engine().set_lpf_norm(val);
                   break;
                }
                case Hardware::CTRL_FDBACK: {
                   _core.fb_engine().set_feedback_norm(val);
                   _core.fx_engine().set_drive_norm(val);
                   break;
                }
                case Hardware::CTRL_VERB_SEND: {
                    _core.set_reverb_send_norm(val);
                    break;
                }
                case Hardware::CTRL_VERB_DECAY: {
                    _core.set_reverb_decay_norm(val);
                    break;
                }
                case Hardware::CTRL_DELATY_REPS: {
                    _core.set_echo_fb_norm(val);
                    break;
                }
                case Hardware::CTRL_DELAY_SEND: {
                    _core.set_echo_send_norm(val);
                    break;
                }
                case Hardware::CTRL_DELAY_SPEED: {
                    _core.set_echo_speed_norm(val);
                    break;
                }
                case Hardware::CTRL_FADER: {
                    _core.set_mix_norm(val);
                    break;
                }
                case Hardware::CTRL_PUMP: {
                    _core.params().pump_depth.process(val, !_is_tap_pushed);
                    _core.params().pump_decay.process(val, _is_tap_pushed);
                    break;
                }
                case Hardware::CTRL_INPUT: {
                    if (_touch.has_touch()) {
                        auto touch_idx = _touch.fx_touch_idx(_fx_reso_freq.size());
                        for (size_t i = 0; i < _fx_reso_freq.size(); i++) {
                            _fx_reso_freq[i].process(val, i == touch_idx);
                        }
                    }
                    break;
                }
                case Hardware::CTRL_OUTPUT: {
                    _core.set_output_level_norm(val);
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
            case MidiMessageType::NoteOn: break;
            case MidiMessageType::NoteOff: break;
            default: break;
        }
    }
}

// Button ....................................
void CoreUI::_process_switches() 
{
    // Tap button ............................
    auto is_pushed = _hw.GetSwPushState();
    if (is_pushed && !_is_tap_pushed) {
        _core.driver().tap_tempo();
    }
    _is_tap_pushed = is_pushed;

    // Tripple switch: switch-A-only position keeps the current touch-controlled
    // behavior; the center and switch-B positions both engage drone mode.
    auto sw_a = _hw.GetSwitchA();
    auto sw_b = _hw.GetSwitchB();
    _core.fx_engine().set_drone(!(sw_a && !sw_b));
}
