#include "core.ui.h"
#include "Utility/dsp.h"

using namespace daisy;
using namespace infrasonic;
using namespace synthux::audrey;

CoreUI::CoreUI(Hardware& hw, Core& core, Settings& settings):
_hw             { hw },
_core           { core },
_midi           { hw, core },
_settings       { settings },
_led_clusters   { },
_leds_loaded    { false },
_drone_mode     { true },
_pads_pressure  { 0.f }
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
    _values[H::CTRL_FADER].init(sr, std::bind(&Core::set_decay_norm, &_core, _1));
    // _values[H::CTRL_PUMP].init(sr, std::bind(&Core::set_pump_amnt_norm, &_core, _1));
    _values[H::CTRL_INPUT].init(sr, std::bind(&Core::set_input_level_norm, &_core, _1));
    _values[H::CTRL_OUTPUT].init(sr, std::bind(&Core::set_output_level_norm, &_core, _1));

    _led_timer.Init();

    _pot_monitor.Init(_ui_queue, _hw, 500, 0.01f, 0.005f);

    _midi.set_on_note_on(std::bind(&CoreUI::_on_midi_note_on, this, _1, _2));
    _midi.set_on_note_off(std::bind(&CoreUI::_on_midi_note_off, this, _1));
    _midi.set_on_cc(std::bind(&CoreUI::_on_midi_cc, this, _1, _2));

    _hw.SetOnPadTouch(std::bind(&CoreUI::_on_pad_touch, this, _1));
    _hw.SetOnPadRelease(std::bind(&CoreUI::_on_pad_release, this, _1));

    _pump_amnt.set(0.f);
    _pump_size.set(.5f);
    _val_init_timer.Init();
};

void CoreUI::process_loop_rate() 
{
    if (!_val_init && _val_init_timer.HasPassedMs(100)) {
        _pump_amnt.set(_hw.GetAnalogControlValue(Hardware::CTRL_PUMP));
        _val_init = true;
    }

    _hw.ProcessDigitalControls();
    _hw.ProcessPads();
    _process_pads_pressure();
    _pot_monitor.Process();
    _process_ui_queue();
    _process_switches();

    if (_pump_amnt.apply()) _core.set_pump_amnt_norm(_pump_amnt.value());
    if (_pump_size.apply()) _core.set_pump_duration_norm(_pump_size.value());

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
            if (id == Hardware::CTRL_PUMP) {
                _pump_amnt.process(val, !_is_tap_pushed);
                _pump_size.process(val, _is_tap_pushed);
            }
            else {
                _values[id].set(val);
            }
        }
    }
}

// MIDI ////////////////////////////////////////////////////////
// Placeholder handlers - not wired to internal logic yet //////
void CoreUI::_on_midi_note_on(const uint8_t note, const uint8_t velocity)
{
    _trigger_note(note);
}

void CoreUI::_on_midi_note_off(const uint8_t note)
{
    _release_note(note);
}

void CoreUI::_on_midi_cc(const uint8_t control_number, const float value)
{
    switch (control_number) {
        case CoreMIDI::FakeAftertouch: {
            _core.set_feedback_mod_norm(value * value);
        } break;
        case CoreMIDI::Pump: {
            _core.pump();
        } break;
        default: break;
    }
}

// Button ....................................
enum SwitchState: uint8_t {
    middle,
    up,
    down,
    undefined
};
void CoreUI::_process_switches() 
{
    // Tap button ............................
    auto is_pushed = _hw.GetSwPushState();
    if (is_pushed && !_is_tap_pushed) {
        _core.tap();
    }
    _is_tap_pushed = is_pushed;

    // Tripple switch
    std::bitset<2> bits;
    bits.set(0, _hw.GetSwitchA());
    bits.set(1, _hw.GetSwitchB());
    auto is_state = static_cast<SwitchState>(bits.to_ulong());
    static SwitchState was_state = SwitchState::undefined;
    if (is_state != was_state) {
        _drone_mode = is_state == SwitchState::up;
        _core.reset();
        _core.set_droning(_drone_mode);
        _core.set_diverse_timbre(_drone_mode);
        if (_drone_mode) {
            _core.note_on(kScale[0]);
            _core.note_off(kScale[0]);
        }
    }
    was_state = is_state;
}

int8_t CoreUI::_pad_note_index(const uint16_t pad) const
{
    auto offset_pad = 10 - static_cast<int>(pad);
    if (offset_pad < 0 || offset_pad % 2 != 0) return kNoNote;
    auto index = offset_pad / 2;
    return index < static_cast<int>(std::size(kScale)) ? index : kNoNote;
}

void CoreUI::_on_pad_touch(const uint16_t pad)
{
    auto index = _pad_note_index(pad);
    if (index == kNoNote) return;

    if (_is_tap_pushed) {
        if (index == 0) {
            _core.toggle_auto_pump();
        }
        else if (index == 4) {
            _core.swap_pump();
        }
        else {
            // Tap + pads 2..4 → low / mid / high pressure sensitivity
            _hw.SetPadsMaxDelta(kPadSensitivity[index - 1]);
        }
        return;
    }
    _trigger_note(kScale[index]);
}
void CoreUI::_on_pad_release(const uint16_t pad)
{
    auto index = _pad_note_index(pad);
    if (index != kNoNote) _release_note(kScale[index]);
}

// Pressure → feedback, like MIDI aftertouch
void CoreUI::_process_pads_pressure()
{
    auto pressure = 0.f;
    for (uint16_t pad = 0; pad < Hardware::kNumPads; pad++) {
        if (_pad_note_index(pad) != kNoNote) pressure = std::max(pressure, _hw.GetPadPressure(pad));
    }
    // Only push changes, so an idle pad doesn't override MIDI aftertouch
    if (pressure == _pads_pressure) return;
    _pads_pressure = pressure;
    _core.set_feedback_mod_norm(pressure);
}

void CoreUI::_trigger_note(const uint8_t note)
{   
    using E = infrasonic::FeedbackSynth::Engine;
    auto clamped = std::clamp(note, E::kMinPitch, E::kMaxPitch);
    _core.note_on(clamped);
    _hw.SetGateOut(true);
}
void CoreUI::_release_note(const uint8_t note)
{
    using E = infrasonic::FeedbackSynth::Engine;
    auto clamped = std::clamp(note, E::kMinPitch, E::kMaxPitch);
     _core.note_off(clamped);
    _hw.SetGateOut(false);
}
bool CoreUI::_is_the_drone_note() const
{
    return _drone_mode && _core.active_notes_count() == 0;
}
void CoreUI::tick()
{
    static auto was_high = false;
    auto is_high = _hw.GetGateInputState();
    if (is_high && !was_high) {
        _core.pump();
    }
    was_high = is_high;
    _midi.process();
    _core.tick();
}
