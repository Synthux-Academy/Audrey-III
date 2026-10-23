#include "core.ui.h"
#include "Utility/dsp.h"
#include "expose.h"

using namespace daisy;
using namespace infrasonic;
using namespace synthux::audrey;

CoreUI::CoreUI(Hardware& hw, Core& core, Settings& settings):
_hw                 { hw },
_core               { core },
_midi               { hw, core },
_settings           { settings },
_led_clusters       { },
_leds_loaded        { false }
{};

void CoreUI::init(const float audio_cb_rate) {
    _hw.StartAdcs();
    using namespace std::placeholders;
    using H = Hardware;
    auto sr = audio_cb_rate;
    _values[H::CTRL_FREQ].init(sr, std::bind(&Core::set_tune_norm, &_core, _1), .2f);
    _values[H::CTRL_BODY].init(sr, std::bind(&Core::set_body_norm, &_core, _1), 1.f);
    _values[H::CTRL_HIGH_PASS].init(sr, std::bind(&Core::set_hpf_norm, &_core, _1));
    _values[H::CTRL_LOW_PASS].init(sr, std::bind(&Core::set_lpf_norm, &_core, _1));
    _values[H::CTRL_FDBACK].init(sr, std::bind(&Core::set_feedback_norm, &_core, _1));
    _values[H::CTRL_VERB_SEND].init(sr, std::bind(&Core::set_reverb_send_norm, &_core, _1));
    _values[H::CTRL_DLY_REPS].init(sr, std::bind(&Core::set_echo_fb_norm, &_core, _1));
    _values[H::CTRL_DLY_SEND].init(sr, std::bind(&Core::set_echo_send_norm, &_core, _1));
    _values[H::CTRL_DLY_SPEED].init(sr, std::bind(&Core::set_echo_speed_norm, &_core, _1), .1f);
    _values[H::CTRL_FADER].init(sr, std::bind(&Core::set_decay_norm, &_core, _1));
    _values[H::CTRL_INPUT].init(sr, std::bind(&Core::set_input_level_norm, &_core, _1));
    _values[H::CTRL_OUTPUT].init(sr, std::bind(&Core::set_output_level_norm, &_core, _1));

    _led_timer.Init();

    _pot_monitor.Init(_ui_queue, _hw, 500, 0.01f, 0.005f);

    _midi.set_on_note_on(std::bind(&CoreUI::_on_midi_note_on, this, _1, _2));
    _midi.set_on_note_off(std::bind(&CoreUI::_on_midi_note_off, this, _1));
    _midi.set_on_cc(std::bind(&CoreUI::_on_midi_cc, this, _1, _2));

    _pad_notes.fill(kNoPadNote);
    _hw.SetOnPadTouch(std::bind(&CoreUI::_on_pad_touch, this, _1));
    _hw.SetOnPadRelease(std::bind(&CoreUI::_on_pad_release, this, _1));

    _pump_amnt.set(0.f);
    _pump_size.set(.5f);
    _verb_send.set(0.f, false);
    _verb_decay.set((kReverbFeedbackStart - kReverbFeedbackMin) / (kReverbFeedbackMax - kReverbFeedbackMin));
    _gentle_rise_kof = 1.f / (kGentleRiseSec * sr);
    _audio_cb_rate = sr;
    _val_init_timer.Init();
};

void CoreUI::process_loop_rate() 
{
    if (!_val_init && _val_init_timer.HasPassedMs(100)) {
        _pump_amnt.set(_hw.GetAnalogControlValue(Hardware::CTRL_PUMP));
        _verb_send.set(_hw.GetAnalogControlValue(Hardware::CTRL_VERB_SEND));
        _set_drone_mode(kDroneAtStart);
        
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
    if (_verb_send.apply()) _values[Hardware::CTRL_VERB_SEND].set(_verb_send.value());
    if (_verb_decay.apply()) {
        _verb_feedback = kReverbFeedbackMin + (kReverbFeedbackMax - kReverbFeedbackMin) * _verb_decay.value();
        _core.set_reverb_feedback(_verb_feedback);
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
    _apply_pads_pressure();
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
            else if (id == Hardware::CTRL_VERB_SEND) {
                // Tap held: reverb decay. Each picks up once the knob passes its value.
                _verb_send.process(val, !_is_tap_pushed);
                _verb_decay.process(val, _is_tap_pushed);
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
void CoreUI::_process_switches()
{
    // Tap button ............................
    auto is_pushed = _hw.GetSwPushState();
    if (is_pushed && !_is_tap_pushed) {
        _core.tap();
    }
    _is_tap_pushed = is_pushed;
}

// Drone mode is toggled with Tap + plate 2 (Audrey IV has no drone switch).
// Turning it on starts no note: the next note played and released keeps sounding.
// Turning it off stops the sound.
void CoreUI::_set_drone_mode(const bool on)
{
    _core.set_droning(on);
    if (on) {
        auto note = _octave_note(kScales[_scale][0]);
        _core.note_on(note);
        _core.note_off(note);
        _pad_notes[5] = note;
    }
}

// Window plates 1-6 (right to left) play the scale low to high from left to right
int8_t CoreUI::_pad_note_index(const uint16_t pad) const
{
    if (pad >= kNumNotePads) return kNoNote;
    return static_cast<int8_t>(kNumNotePads - 1 - pad);
}

// Shifted by the octave setting. A note the synth can't play folds back
// an octave at a time, so every plate still sounds.
uint8_t CoreUI::_octave_note(const uint8_t note) const
{
    using E = infrasonic::FeedbackSynth::Engine;
    int shifted = note + 12 * _octave;
    while (shifted > E::kMaxPitch) shifted -= 12;
    while (shifted < E::kMinPitch) shifted += 12;
    return static_cast<uint8_t>(shifted);
}

void CoreUI::_on_pad_touch(const uint16_t pad)
{
    if (_is_tap_pushed) {
        // Only the Tap function: no note and no pressure until the finger lifts,
        // even if Tap is let go first
        _pads_tap_touch |= 1 << pad;
        switch (pad) {
            case kTapPadBodyTrack:
                _core.toggle_body_tracking();
                break;
            case kTapPadDrone:
                _set_drone_mode(!_core.is_droning());
                break;
            case kTapPadScale:
                _scale = (_scale + 1) % kScales.size();
                break;
            case kTapPadAutoPump:
                _core.toggle_auto_pump();
                break;
            case kTapPadSensitivity:
                _pad_sensitivity = (_pad_sensitivity + 1) % kPressureFeedbackDepth.size();
                break;
            case kTapPadDucking:
                _core.toggle_input_ducking();
                break;
            default: break;
        }
        return;
    }

    if (pad == kPadOctaveDown || pad == kPadOctaveUp) {
        auto step = pad == kPadOctaveUp ? 1 : -1;
        _octave = std::clamp<int8_t>(_octave + step, -kMaxOctaveShift, kMaxOctaveShift);
        return;
    }

    auto index = _pad_note_index(pad);
    if (index == kNoNote) return;
    // Remember the note: the release must match it even if the octave changed meanwhile
    auto note = _octave_note(kScales[_scale][index]);
    // Pressure now goes to the new note: don't leave the old one's voice stuck mid-fade
    if (_pad_notes[pad] != kNoPadNote && _pad_notes[pad] != note) {
        _core.set_note_feedback_mod_norm(_pad_notes[pad], 0.f);
    }
    _pad_notes[pad] = note;
    _pads_holding |= 1 << pad;
    _trigger_note(_pad_notes[pad]);
}
void CoreUI::_on_pad_release(const uint16_t pad)
{
    _pads_tap_touch &= ~(1 << pad);
    // Only touches that played a note release one (not Tap combos or octave plates)
    if (!(_pads_holding & (1 << pad))) return;
    _pads_holding &= ~(1 << pad);
    _release_note(_pad_notes[pad]);
}

// Pressure → feedback of the voice playing the plate's note, like MIDI aftertouch
void CoreUI::_process_pads_pressure()
{
    for (uint16_t pad = 0; pad < kNumNotePads; pad++) {
        // Only the press beyond a touch counts, rescaled to 0..1 so the feedback rises
        // from the knob; a plate touched with Tap held adds nothing
        const auto above_touch = (_hw.GetPadPressure(pad) - kPadTouchPressure) / (1.f - kPadTouchPressure);
        const auto is_tap_touch = _pads_tap_touch & (1 << pad);
        _pads_pressure_in[pad] = is_tap_touch ? 0.f : std::max(above_touch, 0.f);
    }
}

// At callback rate. Pressure adds pressure * depth to the feedback knob, up to full,
// slowly when the knob is low.
void CoreUI::_apply_pads_pressure()
{
    const auto knob = _values[Hardware::CTRL_FDBACK].value();
    const auto is_gentle = knob < kGentleFeedbackBelow;
    const auto depth = kPressureFeedbackDepth[_pad_sensitivity];
    // The core takes the mod as a share of the way from the knob to full feedback
    const auto headroom = 1.f - knob;
    // Let go: fade like the note does, as if the knob were turned down slowly
    const auto fall_kof = 1.f / (std::max(_core.release_sec(), kGentleFallSec) * _audio_cb_rate);
    for (uint16_t pad = 0; pad < kNumNotePads; pad++) {
        const auto target = headroom > 0.f ? std::min(_pads_pressure_in[pad] * depth / headroom, 1.f) : 0.f;
        auto& current = _pads_pressure[pad];
        auto pressure = target;
        if (is_gentle) {
            const auto kof = target > current ? _gentle_rise_kof : fall_kof;
            pressure = current + (target - current) * kof;
            if (std::abs(target - pressure) < 1e-4f) pressure = target;
        }
        // Only push changes, so an idle pad doesn't override MIDI aftertouch
        if (pressure == current) continue;
        current = pressure;
        if (_pad_notes[pad] != kNoPadNote) {
            _core.set_note_feedback_mod_norm(_pad_notes[pad], pressure);
        }
    }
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
