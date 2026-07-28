#include "core.ui.h"
#include "Utility/dsp.h"
#include "config.h"

using namespace daisy;
using namespace infrasonic;
using namespace synthux::audrey;

CoreUI::CoreUI(Hardware& hw, Core& core, Settings& settings):
_hw            { hw },
_core          { core },
_settings      { settings },
_leds_loaded   { false }
{};

void CoreUI::init(const float audio_cb_rate) {
    _hw.StartAdcs();
    using namespace std::placeholders;
    using H = Hardware;
    auto sr = audio_cb_rate;
    _values[H::CTRL_FREQ].init(sr, std::bind(&Core::set_frequency_norm, &_core, _1), .2f);
    _values[H::CTRL_BODY].init(sr, std::bind(&Core::set_body_norm, &_core, _1), 1.f);
    _values[H::CTRL_HIGH_PASS].init(sr, std::bind(&Core::set_hpf_norm, &_core, _1));
    _values[H::CTRL_LOW_PASS].init(sr, std::bind(&Core::set_lpf_norm, &_core, _1));
    _values[H::CTRL_FDBACK].init(sr, std::bind(&Core::set_feedback_norm, &_core, _1));
    _values[H::CTRL_VERB_SEND].init(sr, std::bind(&Core::set_reverb_send_norm, &_core, _1));
    _values[H::CTRL_VERB_DECAY].init(sr, std::bind(&Core::set_reverb_decay_norm, &_core, _1));
    _values[H::CTRL_DLY_REPS].init(sr, std::bind(&Core::set_echo_fb_norm, &_core, _1));
    _values[H::CTRL_DLY_SEND].init(sr, std::bind(&Core::set_echo_send_norm, &_core, _1));
    _values[H::CTRL_DLY_SPEED].init(sr, std::bind(&Core::set_echo_speed_norm, &_core, _1), .1f);
    _values[H::CTRL_ANIMATE].init(sr, std::bind(&Core::set_engine2_amount_norm, &_core, _1));
    _values[H::CTRL_PUMP].init(sr, std::bind(&Core::set_engine2_shift_norm, &_core, _1));
    _values[H::CTRL_INPUT].init(sr, std::bind(&Core::set_input_level_norm, &_core, _1));
    _values[H::CTRL_OUTPUT].init(sr, std::bind(&Core::set_output_level_norm, &_core, _1));

    _led_timer.Init();
    _startup_timer.Init();

    _pot_monitor.Init(_ui_queue, _hw, 500, 0.01f, 0.005f);
};

void CoreUI::process_loop_rate() 
{
    _hw.ProcessDigitalControls();
    _pot_monitor.Process();;
    _process_ui_queue();
    _process_midi();
    _process_switches();

    _hw.midi_uart.TransmitEnqueuedMessages();

    if (!_is_init) {
        _is_init = _startup_timer.HasPassedMs(1000);
    }

    if(_led_timer.HasPassedMs(2))
    {
        _led_timer.Restart();
        _hw.leds.Clear();
        _draw_leds();
        _hw.leds.Show();
    }
};

void CoreUI::process_audio_cb_rate()
{
    for (auto& v: _values) v.process();
}

// Knobs ////////////////////////////////////
void CoreUI::_process_ui_queue()
{
    if (!_startup_timer.HasPassedMs(500)) return;

    while (!_ui_queue.IsQueueEmpty()) {
        auto event = _ui_queue.GetAndRemoveNextEvent();
        if (event.type == UiEventQueue::Event::EventType::potMoved) {
            auto val = event.asPotMoved.newPosition;
            auto id = event.asPotMoved.id;
            switch (id) {
                default: _values[id].set(val, !_is_init);
            }
        }
    }
    _is_init = true;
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
        _core.tap();
    }
    _is_tap_pushed = is_pushed;

    // Tripple switch
    auto on_a = _hw.GetSwitchA();
    auto on_b = _hw.GetSwitchB();
    _core.set_verb_in_loop(on_a);
    _core.set_stereo_bias(on_b);
}
