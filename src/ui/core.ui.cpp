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
_midi          { hw, core },
_settings      { settings },
_clusters      { },
_leds_loaded   { false },
_drone_mode    { true }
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
    _values[H::CTRL_PUMP].init(sr, std::bind(&Core::set_pump_amnt_norm, &_core, _1));
    _values[H::CTRL_INPUT].init(sr, std::bind(&Core::set_input_level_norm, &_core, _1));
    _values[H::CTRL_OUTPUT].init(sr, std::bind(&Core::set_output_level_norm, &_core, _1));

    _led_timer.Init();

    _pot_monitor.Init(_ui_queue, _hw, 500, 0.01f, 0.005f);

    _midi.set_on_note_on(std::bind(&CoreUI::_on_midi_note_on, this, _1, _2));
    _midi.set_on_note_off(std::bind(&CoreUI::_on_midi_note_off, this, _1));
    _midi.set_on_cc(std::bind(&CoreUI::_on_midi_cc, this, _1, _2));
    _midi.set_on_start(std::bind(&CoreUI::_on_midi_start, this));
    _midi.set_on_stop(std::bind(&CoreUI::_on_midi_stop, this));
    _midi.set_on_clock(std::bind(&CoreUI::_on_midi_clock, this));

    _hw.SetOnPadTouch(std::bind(&CoreUI::_on_pad_touch, this, _1));
    _hw.SetOnPadRelease(std::bind(&CoreUI::_on_pad_release, this, _1));

    _core.set_on(_drone_mode);
};

void CoreUI::process_loop_rate() 
{
    _hw.ProcessDigitalControls();
    _hw.ProcessPads();
    _pot_monitor.Process();;
    _process_ui_queue();
    _midi.process();
    _process_switches();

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

// Knobs /////////////////////////////////////////////////////
void CoreUI::_process_ui_queue()
{
    while (!_ui_queue.IsQueueEmpty()) {
        auto event = _ui_queue.GetAndRemoveNextEvent();
        if (event.type == UiEventQueue::Event::EventType::potMoved) {
            auto val = event.asPotMoved.newPosition;
            auto id = event.asPotMoved.id;
            switch (id) {
                case Hardware::CTRL_VERB_DECAY: {
                    if (!_shared_decay_seeded) {
                        _verb_decay.set(val);
                        _on_decay.set(val);
                        _shared_decay_seeded = true;
                    }
                    _verb_decay.process(val, !_is_tap_pushed);
                    _on_decay.process(val, _is_tap_pushed);
                    _values[id].set(_verb_decay.value());
                    _core.set_on_decay_norm(_on_decay.value());
                    break;
                }
                default: _values[id].set(val);
            }
        }
    }
}

// MIDI ////////////////////////////////////////////////////////
// Placeholder handlers - not wired to internal logic yet //////
void CoreUI::_on_midi_note_on(const uint8_t note, const uint8_t velocity)
{
    if (_is_tap_pushed) {
        _drone_mode = !_drone_mode;
        _core.all_notes_off();
        _core.set_on(_drone_mode);
        _core.set_diverse_timbre(_drone_mode);
        return;
    }

    _trigger_note(note);
}

void CoreUI::_on_midi_note_off(const uint8_t note)
{
    _release_note(note);
}

void CoreUI::_on_midi_cc(const uint8_t control_number, const float value)
{
}

void CoreUI::_on_midi_start()
{
}

void CoreUI::_on_midi_stop()
{
}

void CoreUI::_on_midi_clock()
{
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
    // auto on_a = _hw.GetSwitchA();
    // auto on_b = _hw.GetSwitchB();
    
}

static constexpr uint8_t kScale[] = { 48, 50, 52, 55, 57, 60, 62, 64, 67, 69 };
void CoreUI::_on_pad_touch(const uint16_t pad)
{
    if (_is_tap_pushed) {
        _drone_mode = !_drone_mode;
        _core.all_notes_off();
        _core.set_on(_drone_mode);
        _core.set_diverse_timbre(_drone_mode);
        return;
    }
    _trigger_note(kScale[pad - 2]);
}
void CoreUI::_on_pad_release(const uint16_t pad)
{
    _release_note(kScale[pad - 2]);
}

void CoreUI::_trigger_note(const uint8_t note)
{
    if (_drone_mode) {
        using E = infrasonic::FeedbackSynth::Engine;
        _core.set_pitch_key(std::clamp(note, E::kMinPitch, E::kMaxPitch));
    }
    else {
        _core.note_on(note);
        _hw.SetGateOut(true);
    }
}
void CoreUI::_release_note(const uint8_t note)
{
    if (!_drone_mode) {
        _core.note_off(note);
        _hw.SetGateOut(false);
    }
}

void CoreUI::gate_in(const bool high)
{
   if (_drone_mode) return;
   static bool was_high = false;
   if (high && !was_high) {
        _core.note_on(30);
   }
   else if (was_high && !high) {
    _core.note_off(30);
   }
   was_high = high;
}
