#include "core.ui.h"
#include "Utility/dsp.h"
#include "config.h"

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
    _values[H::CTRL_FADER].init(sr, std::bind(&Core::set_decay_norm, &_core, _1));
    _values[H::CTRL_PUMP].init(sr, std::bind(&Core::set_pump_amnt_norm, &_core, _1));
    _values[H::CTRL_INPUT].init(sr, std::bind(&Core::set_input_level_norm, &_core, _1));
    _values[H::CTRL_OUTPUT].init(sr, std::bind(&Core::set_output_level_norm, &_core, _1));

    _led_timer.Init();

    _pot_monitor.Init(_ui_queue, _hw, 500, 0.01f, 0.005f);

    _midi.set_on_note_on(std::bind(&CoreUI::_on_midi_note_on, this, _1, _2));
    _midi.set_on_note_off(std::bind(&CoreUI::_on_midi_note_off, this, _1));
    _midi.set_on_cc(std::bind(&CoreUI::_on_midi_cc, this, _1, _2));

    _hw.SetOnPadTouch(std::bind(&CoreUI::_on_pad_touch, this, _1));
    _hw.SetOnPadRelease(std::bind(&CoreUI::_on_pad_release, this, _1));

    _set_gate_src(GateSrc::InternalClock);
};

void CoreUI::process_loop_rate() 
{
    _hw.ProcessDigitalControls();
    _hw.ProcessPads();
    _pot_monitor.Process();;
    _process_ui_queue();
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
            _values[id].set(val);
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
        case CoreMIDI::Aftertouch: {
            _core.set_feedback_mod_norm(value * value);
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
            _core.note_on(24); //C1
            _core.note_off(24);
        }
    }
    was_state = is_state;
}

static constexpr uint8_t kScale[] = { 24, 37, 54, 63, 70 };
void CoreUI::_on_pad_touch(const uint16_t pad)
{
    auto offset_pad = 10 - pad;
    if (offset_pad == 8 && _is_tap_pushed) {
        _core.swap_pump();
    }
    else if (offset_pad % 2 == 0) {
        _trigger_note(kScale[offset_pad / 2]);
    }
}
void CoreUI::_on_pad_release(const uint16_t pad)
{
    auto offset_pad = 10 - pad;
    if (offset_pad % 2 == 0) _release_note(kScale[offset_pad / 2]);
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
void CoreUI::_set_gate_src(const GateSrc src)
{
    if (src == _gate_src) return;
    _gate_src = src;

    switch (src) {
        case GateSrc::InternalClock: _core.setup_clock(4, false); break;
        case GateSrc::GateIn: _core.setup_clock(1, true); break;
        case GateSrc::MIDIClock: _core.setup_clock(24, true);
    }
}
void CoreUI::tick()
{
    auto external = false;
    auto has_midi_clock = _midi.process();
    switch (_gate_src) {
        case GateSrc::GateIn: {
            static auto was_high = false;
            auto is_high = _hw.GetGateInputState();
            external = is_high && !was_high;
            was_high = is_high;
        } break;
        case GateSrc::MIDIClock: {
            external = has_midi_clock;
        } break;
        default: break;
    }
    _core.tick(external);
}
