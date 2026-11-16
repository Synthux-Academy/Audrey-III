#include "core.ui.h"
#include "Utility/dsp.h"
#include "config.h"
#include "expose.h"
#include "hw/integrated/rest_mode.h"

using namespace daisy;
using namespace infrasonic;
using namespace synthux::audrey;

CoreUI::CoreUI(Hardware& hw, Core& core, Settings& settings):
_hw                 { hw },
_core               { core },
_midi               { hw, core },
_settings           { settings },
_link               { hw.midi_usb },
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
    _midi.set_on_poly_aftertouch(std::bind(&CoreUI::_on_midi_poly_aftertouch, this, _1, _2));
    _midi.set_on_pitch_bend(std::bind(&CoreUI::_on_midi_pitch_bend, this, _1));
    _midi.set_on_usb_sysex([this](const uint8_t* data, const size_t length) {
        _link.on_sysex(data, length, System::GetNow());
    });

    _pad_notes.fill(kNoPadNote);
    _hw.SetOnPadTouch(std::bind(&CoreUI::_on_pad_touch, this, _1));
    _hw.SetOnPadRelease(std::bind(&CoreUI::_on_pad_release, this, _1));

    _pump_amnt.set(0.f);
    _pump_length.set(.5f);
    _verb_send.set(0.f, false);
    _input_level.set(0.f, false);
    _body.set(0.f, false);
    _knob_choice_timer.Init();
    _value_show_timer.Init();
    _verb_decay.set((kReverbFeedbackStart - kReverbFeedbackMin) / (kReverbFeedbackMax - kReverbFeedbackMin));
    _let_go_peak_kof = 1.f / (kLetGoPeakSec * sr);
    _val_init_timer.Init();

    _external_clock_timer.Init();
    _clock_blink_timer.Init();

    _load_settings(_settings.data());
};

// Engine range the settings validate notes against
static_assert(Settings::kMinNote == infrasonic::FeedbackSynth::Engine::kMinPitch);
static_assert(Settings::kMaxNote == infrasonic::FeedbackSynth::Engine::kMaxPitch);

// Tap + input knob: lower half off, upper half on; near the middle the state
// stays as it is, so a knob resting there doesn't flicker between the two
void CoreUI::_knob_choice_moved(const KnobChoice choice, const float knob)
{
    const auto was_on = _knob_choice_on(choice);
    const auto on = was_on ? knob > 0.5f - kKnobChoiceHysteresis : knob >= 0.5f + kKnobChoiceHysteresis;
    if (on != was_on) _core.set_input_ducking(on);
    _knob_choice = choice;
    _knob_choice_timer.Restart();
}

bool CoreUI::_knob_choice_on(const KnobChoice) const
{
    return _core.is_input_ducking();
}

void CoreUI::_load_settings(const Settings::Data& data)
{
    _midi.set_channel(data.midi_channel);
    _use_midi_clock = data.clock_sync;
    _bend_range = data.bend_range;
    _load_mode(data.mode());
}

// Everything a mode holds, as Audrey switches to it: changes made while playing in the
// mode before are gone. Notes already sounding keep their pitch.
void CoreUI::_load_mode(const Settings::Mode& mode)
{
    _scales = mode.scales;
    _scale_count = mode.scale_count;
    _scale = mode.default_scale;
    _set_pad_sensitivity(mode.sensitivity);
    _core.set_body_tracking(mode.body_tracking);
    _core.set_input_ducking(mode.input_ducking);
    _set_pump_interval(mode.pump_size);
}

// The plates' pressure sensitivity, and the same for MIDI aftertouch (channel and poly)
void CoreUI::_set_pad_sensitivity(const uint8_t level)
{
    _pad_sensitivity = level;
    _core.set_aftertouch_sensitivity(kPressureSensitivity[level]);
}

void CoreUI::_set_pump_interval(const uint8_t interval)
{
    _pump_interval = interval;
    _core.set_pump_quarters(kPumpQuarters[interval]);
}

// Tap + plate 6: the next mode, back to the first after the last
void CoreUI::_next_mode()
{
    const auto& data = _settings.data();
    if (data.mode_count < 2) return;
    _set_mode((data.current_mode + 1) % data.mode_count);
}

// Switches to the mode and loads it (stored a few seconds later, see Settings)
void CoreUI::_set_mode(const uint8_t mode)
{
    const auto& data = _settings.data();
    if (mode >= data.mode_count || mode == data.current_mode) return;
    _settings.set_current_mode(mode);
    _load_mode(_settings.data().mode());
}

void CoreUI::apply_settings(const Settings::Data& now, const Settings::Data& before)
{
    _midi.set_channel(now.midi_channel);
    _use_midi_clock = now.clock_sync;
    if (now.bend_range != _bend_range) {
        // A wheel held off centre moves to the new range at once
        _bend_range = now.bend_range;
        _apply_pitch_bend();
    }
    if (now.current_mode != before.current_mode) {
        // The mode playing was removed: the one that took its place
        _load_mode(now.mode());
        return;
    }
    // The same mode, edited: what's playing stays unless its stored value changed (or
    // the scale slot went away)
    const auto& was = before.mode();
    const auto& is = now.mode();
    const auto scale = _scale;
    const auto sensitivity = _pad_sensitivity;
    const auto body_tracking = _core.is_body_tracking();
    const auto input_ducking = _core.is_input_ducking();
    const auto pump_interval = _pump_interval;
    _load_mode(is);
    if (is.default_scale == was.default_scale && scale < _scale_count) _scale = scale;
    if (is.sensitivity == was.sensitivity) _set_pad_sensitivity(sensitivity);
    if (is.body_tracking == was.body_tracking) _core.set_body_tracking(body_tracking);
    if (is.input_ducking == was.input_ducking) _core.set_input_ducking(input_ducking);
    if (is.pump_size == was.pump_size) _set_pump_interval(pump_interval);
}

void CoreUI::process_loop_rate() 
{
    if (!_val_init && _val_init_timer.HasPassedMs(100)) {
        _pump_amnt.set(_hw.GetAnalogControlValue(Hardware::CTRL_PUMP));
        _verb_send.set(_hw.GetAnalogControlValue(Hardware::CTRL_VERB_SEND));
        _input_level.set(_hw.GetAnalogControlValue(Hardware::CTRL_INPUT));
        _body.set(_hw.GetAnalogControlValue(Hardware::CTRL_BODY));
        _set_drone_mode(kDroneAtStart);
        _changing_value_id = 0; // the knobs' first reads aren't moves
        
        _val_init = true;
    }

    _hw.ProcessDigitalControls();
    _hw.ProcessPads();
    _process_pads_pressure();
    _pot_monitor.Process();
    _process_ui_queue();
    _process_switches();
    _process_midi_ccs();

    // A division follows the tempo
    if (_echo_division != kNoEchoDivision && _core.tempo_bpm() != _echo_division_bpm) {
        _apply_echo_division();
    } 

    if (_pump_amnt.apply()) _core.set_pump_amnt_norm(_pump_amnt.value());
    if (_pump_length.apply()) _core.set_pump_duration_norm(_pump_length.value());
    if (_verb_send.apply()) _values[Hardware::CTRL_VERB_SEND].set(_verb_send.value());
    if (_input_level.apply()) _values[Hardware::CTRL_INPUT].set(_input_level.value());
    if (_body.apply()) _values[Hardware::CTRL_BODY].set(_body.value());
    if (_verb_decay.apply()) {
        _verb_feedback = kReverbFeedbackMin + (kReverbFeedbackMax - kReverbFeedbackMin) * _verb_decay.value();
        _core.set_reverb_feedback(_verb_feedback);
    }

    const auto display = _rest_display;
    const bool resting = display == RestDisplay::Resting;
    if(_led_timer.HasPassedMs(resting ? kRestLedFrameMs : kLedFrameMs))
    {
        _led_timer.Restart();
        _hw.leds.Clear();
        if (resting) _draw_rest_leds();
        else if (display == RestDisplay::FallingAsleep) _draw_falling_asleep_leds();
        else _draw_leds();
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
            rest::GetActivity().Note(rest::Source::Knob); // main loop
            if (id == Hardware::CTRL_PUMP) {
                _pump_amnt.process(val, !_is_tap_pushed, &_changing_value_id);
                _pump_length.process(val, _is_tap_pushed, &_changing_value_id);
                _value_show_timer.Restart();
            }
            else if (id == Hardware::CTRL_VERB_SEND) {
                // Tap held: reverb decay. Each picks up once the knob passes its value.
                _verb_send.process(val, !_is_tap_pushed, &_changing_value_id);
                _verb_decay.process(val, _is_tap_pushed, &_changing_value_id);
                _value_show_timer.Restart();
            }
            else if (id == Hardware::CTRL_INPUT) {
                // Tap held: the knob's half switches input ducking. Its own job picks up
                // again once the knob passes its value.
                _input_level.process(val, !_is_tap_pushed);
                if (_is_tap_pushed) _knob_choice_moved(KnobChoice::input_ducking, val);
            }
            else if (id == Hardware::CTRL_BODY) {
                // No Tap job: the body follows the knob with Tap held too
                _body.process(val, true);
            }
            else if (id == Hardware::CTRL_FREQ && _is_tap_pushed) {
                // Tap held: the tune steps to the nearest white note, at once rather
                // than over the knob's glide; it stays there until the knob moves again
                const auto snapped = _snap_tune_norm(val);
                _values[id].reset(snapped);
                _values[id].set(snapped);
            }
            else if (id == Hardware::CTRL_DLY_SPEED) {
                if (_is_tap_pushed) {
                    // Tap held: the knob's zone picks a clock division
                    const int count = kEchoDivisions.size();
                    _echo_division = static_cast<int8_t>(std::clamp(static_cast<int>(val * count), 0, count - 1));
                    _show_echo_division = true;
                    _knob_choice = KnobChoice::none;
                    _core.set_echo_speed_jumps(true);
                    _apply_echo_division();
                }
                else {
                    _core.set_echo_speed_jumps(false);
                    _echo_division = kNoEchoDivision;
                    _values[id].set(val);
                }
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

// Timer interrupt. The pump and channel pressure act at once; the rest is queued
// for the main loop.
void CoreUI::_on_midi_cc(const uint8_t control_number, const uint8_t value)
{
    switch (control_number) {
        case CoreMIDI::FakeAftertouch: {
            const auto pressure = value / 127.f;
            _core.set_aftertouch(pressure * pressure);
        } break;
        case CoreMIDI::Pump: {
            _core.pump();
        } break;
        default: {
            const uint8_t write = _midi_cc_write;
            const auto next = static_cast<uint8_t>((write + 1) % kMidiCCQueueSize);
            if (next == _midi_cc_read) break; // full
            // The main loop is done reading the slot before it moved the read index
            std::atomic_signal_fence(std::memory_order_acquire);
            _midi_ccs[write] = { control_number, value };
            // The slot is written before the main loop can see it
            std::atomic_signal_fence(std::memory_order_release);
            _midi_cc_write = next;
        } break;
    }
}

// Timer interrupt. As channel pressure, for the voice playing the note; the note is
// clamped as note-ons are, so it matches the voice's note.
void CoreUI::_on_midi_poly_aftertouch(const uint8_t note, const uint8_t pressure)
{
    using E = infrasonic::FeedbackSynth::Engine;
    const auto p = pressure / 127.f;
    _core.set_note_aftertouch(std::clamp(note, E::kMinPitch, E::kMaxPitch), p * p);
}

// Timer interrupt
void CoreUI::_on_midi_pitch_bend(const int16_t value)
{
    _pitch_bend = value;
    _apply_pitch_bend();
}

// The wheel's value over the range: full up and full down are exactly the range
// (the wheel's top is 8191, its bottom -8192)
void CoreUI::_apply_pitch_bend()
{
    const int16_t value = _pitch_bend;
    const auto amount = value >= 0 ? value / 8191.f : value / 8192.f;
    _core.set_pitch_bend_semi(amount * _bend_range);
}

void CoreUI::_process_midi_ccs()
{
    uint8_t read = _midi_cc_read;
    while (read != _midi_cc_write) {
        // The interrupt wrote the slot before it moved the write index
        std::atomic_signal_fence(std::memory_order_acquire);
        const auto cc = _midi_ccs[read];
        read = static_cast<uint8_t>((read + 1) % kMidiCCQueueSize);
        // The slot is read before the interrupt can reuse it
        std::atomic_signal_fence(std::memory_order_release);
        _midi_cc_read = read;
        _apply_midi_cc(cc.number, cc.value);
    }
}

namespace {
    // 0..127 -> 0..1
    float cc_norm(const uint8_t value) { return value / 127.f; }
    // 0..63 off, 64..127 on
    bool cc_on(const uint8_t value) { return value >= 64; }
    // 0..127 in count equal zones (for 3: 0-42, 43-85, 86-127)
    uint8_t cc_zone(const uint8_t value, const size_t count)
    {
        return static_cast<uint8_t>(std::min<size_t>(value * count / 128, count - 1));
    }
}

// Main loop. Knob CCs go where the knob's moves go (its SmoothValue, or its MValue,
// which the knob then picks up from); switches set the state rather than toggle it.
// Nothing is saved.
void CoreUI::_apply_midi_cc(const uint8_t control_number, const uint8_t value)
{
    using H = Hardware;
    const auto norm = cc_norm(value);
    switch (control_number) {
        case CoreMIDI::OutputLevel:  _values[H::CTRL_OUTPUT].set(norm); break;
        case CoreMIDI::EchoRepeats:  _values[H::CTRL_DLY_REPS].set(norm); break;
        case CoreMIDI::EchoSend:     _values[H::CTRL_DLY_SEND].set(norm); break;
        case CoreMIDI::Tune:         _values[H::CTRL_FREQ].set(norm); break;
        case CoreMIDI::Feedback:     _values[H::CTRL_FDBACK].set(norm); break;
        case CoreMIDI::Decay:        _values[H::CTRL_FADER].set(norm); break;
        case CoreMIDI::LowPass:      _values[H::CTRL_LOW_PASS].set(norm); break;
        case CoreMIDI::HighPass:     _values[H::CTRL_HIGH_PASS].set(norm); break;
        case CoreMIDI::Body:         _body.set(norm); break;
        case CoreMIDI::InputLevel:   _input_level.set(norm); break;
        case CoreMIDI::PumpAmount:   _pump_amnt.set(norm); break;
        case CoreMIDI::PumpLength:   _pump_length.set(norm); break;
        case CoreMIDI::ReverbSend:   _verb_send.set(norm); break;
        case CoreMIDI::ReverbDecay:  _verb_decay.set(norm); break;
        case CoreMIDI::EchoSpeed: {
            // As the knob without Tap: ends a division, glides
            _core.set_echo_speed_jumps(false);
            _echo_division = kNoEchoDivision;
            _values[H::CTRL_DLY_SPEED].set(norm);
        } break;
        case CoreMIDI::EchoDivision: {
            // As Tap + the speed knob: crossfades to the division, follows the tempo
            _echo_division = static_cast<int8_t>(cc_zone(value, kEchoDivisions.size()));
            _core.set_echo_speed_jumps(true);
            _apply_echo_division();
        } break;
        case CoreMIDI::TuneSemitones: {
            // Chromatic, 64 = 0; a step at once, as the snapped tune knob
            constexpr auto range = infrasonic::FeedbackSynth::Engine::kTuneRangeSemi;
            const auto semi = std::clamp(std::round((value - 64) * range / 63.f), -range, range);
            const auto tune = (semi + range) / (2.f * range);
            _values[H::CTRL_FREQ].reset(tune);
            _values[H::CTRL_FREQ].set(tune);
        } break;
        case CoreMIDI::InputDucking: _core.set_input_ducking(cc_on(value)); break;
        case CoreMIDI::BodyTracking: _core.set_body_tracking(cc_on(value)); break;
        case CoreMIDI::Drone: {
            if (cc_on(value) != _core.is_droning()) _set_drone_mode(cc_on(value));
        } break;
        case CoreMIDI::AutoPump: {
            if (cc_on(value) != _core.is_auto_pumping()) _core.toggle_auto_pump();
        } break;
        case CoreMIDI::PumpInterval: {
            // Low to high 1/4, 1/2, 1 bar: the reverse of the settings' order
            const auto count = kPumpQuarters.size();
            _set_pump_interval(static_cast<uint8_t>(count - 1 - cc_zone(value, count)));
        } break;
        case CoreMIDI::Mode: {
            // A mode that isn't defined: the last one
            const auto count = _settings.data().mode_count;
            _set_mode(std::min<uint8_t>(cc_zone(value, Settings::kMaxModes), count - 1));
        } break;
        case CoreMIDI::AllSoundOff:  _stop_notes(true); break;
        case CoreMIDI::AllNotesOff:  _stop_notes(false); break;
        default: break;
    }
}

// All Sound Off (quickly): drone off and every voice released over the engine's quick
// release. All Notes Off: the held notes released with the decay; in drone mode the
// drone keeps sounding. Plates still touched release nothing when lifted.
void CoreUI::_stop_notes(const bool quickly)
{
    if (quickly) {
        _set_drone_mode(false); // releases every voice quickly (Core::reset)
    }
    else {
        _core.all_notes_off();
    }
    _pads_holding = 0;
    _hw.SetGateOut(false);
}

// Manual link: every control's value for the interactive manual, at tick rate
// (src/ui/manual.link.h, ids in specs/ui/controls.md)
void CoreUI::_fill_link_values(ManualLink::Values& v)
{
    using L = ManualLink;
    const auto to_14 = [](const float x) {
        return static_cast<uint16_t>(std::clamp(x, 0.f, 1.f) * L::kMax + .5f);
    };
    for (uint16_t i = 0; i < Hardware::CTRL_LAST; i++) {
        v[L::kIdKnobs + i] = to_14(_hw.GetAnalogControlValue(static_cast<Hardware::AnalogControlId>(i)));
    }
    for (uint16_t pad = 0; pad < Hardware::kNumPads; pad++) {
        v[L::kIdPlateTouched + pad]  = _hw.IsPadTouched(pad) ? 1 : 0;
        v[L::kIdPlatePressure + pad] = to_14(_hw.GetPadPressure(pad));
    }
    // The button itself, as down: every press taps the tempo, and the manual shows the ⇧ layer
    // once it has been held kShiftHoldMs, as _process_switches does
    v[L::kIdTap]         = _is_tap_down ? 1 : 0;
    v[L::kIdBackButton]  = _hw.GetBootButtonHeldTime() > 0 ? 1 : 0;
    v[L::kIdScale]       = _scale;
    v[L::kIdOctave]      = static_cast<uint16_t>(_octave + kMaxOctaveShift);
    v[L::kIdDrone]       = _core.is_droning() ? 1 : 0;
    v[L::kIdAutoPump]    = _core.is_auto_pumping() ? 1 : 0;
    v[L::kIdSensitivity] = _pad_sensitivity;
    v[L::kIdDucking]     = _core.is_input_ducking() ? 1 : 0;
    v[L::kIdBodyTrack]   = _core.is_body_tracking() ? 1 : 0;
    v[L::kIdReverbTime]  = to_14(_verb_decay.peek());
    v[L::kIdPumpLength]  = to_14(_pump_length.peek());
    v[L::kIdTempo]       = static_cast<uint16_t>(std::clamp(_core.tempo_bpm() * 10.f + .5f, 0.f, 16383.f));
}

// Button ....................................
void CoreUI::_process_switches()
{
    // Tap button ............................
    const auto now = System::GetNow();
    auto is_down = _hw.GetSwPushState();
    if (_tap_ignored) {
        // The hold that flipped auto-sleep at power-on: no tap, no Tap shift. Tap
        // counts again once it has read up for kTapIgnoreReleaseMs, timed from the
        // first pass here: the switch is only debounced from the main loop on.
        if (is_down || !_tap_release_timing) {
            _tap_release_timing = true;
            _tap_up_since       = now;
        }
        else if (now - _tap_up_since >= kTapIgnoreReleaseMs) {
            _tap_ignored = false;
        }
        is_down = false;
    }
    if (is_down && !_is_tap_down) {
        // Every press taps the tempo, at once
        _core.tap();
        const auto in_row = _tap_count > 0 && now - _tap_down_ms < Tempo::kMaxTapIntervalMs;
        _tap_count = in_row ? std::min<uint8_t>(_tap_count + 1, kTapsToBlink) : 1;
        _tap_down_ms = now;
    }
    _is_tap_down = is_down;
    // Shift only once Tap is held; a hold ends the row of taps
    const auto is_shift = is_down && now - _tap_down_ms >= kShiftHoldMs;
    if (is_shift) _tap_count = 0;
    // The knobs switch jobs: a value shown from before goes
    if (is_shift != _is_tap_pushed) _changing_value_id = 0;
    if (!is_shift) {
        _show_echo_division = false;
        _knob_choice = KnobChoice::none;
    }
    _is_tap_pushed = is_shift;
}

// The kTapsToBlink-th tap in a row, until the taps stop
bool CoreUI::_is_tapping() const
{
    return _tap_count >= kTapsToBlink && System::GetNow() - _tap_down_ms < Tempo::kMaxTapIntervalMs;
}

// Echo time of the selected division at the current tempo, before capping
float CoreUI::_echo_division_sec() const
{
    return kEchoDivisions[_echo_division] * 4.f * 60.f / _core.tempo_bpm();
}

// Sets the echo to the selected division, held within the echo's range, through the
// speed knob's value (the inverse of Core::set_echo_speed_norm). It skips the knob's
// glide, so the echo gets the new time in one step and crossfades to it.
void CoreUI::_apply_echo_division()
{
    _echo_division_bpm = _core.tempo_bpm();
    const auto sec = std::clamp(_echo_division_sec(), Core::kMinEchoDelaySec, Core::kMaxEchoDelaySec);
    const auto norm = std::sqrt((sec - Core::kMinEchoDelaySec) / (Core::kMaxEchoDelaySec - Core::kMinEchoDelaySec));
    _values[Hardware::CTRL_DLY_SPEED].reset(norm);
    _values[Hardware::CTRL_DLY_SPEED].set(norm);
}

// Drone mode is toggled with Tap + plate 2 (Audrey IV has no drone switch).
// Turning it on starts no note: the next note played and released keeps sounding.
// Turning it off stops the sound.
void CoreUI::_set_drone_mode(const bool on)
{
    _core.set_droning(on);
    if (on) {
        auto note = _octave_note(_scales[_scale][0]);
        _core.note_on(note);
        _core.note_off(note);
        _pad_notes[5] = note;
    }
}

float CoreUI::_snap_tune_norm(const float norm) const
{
    constexpr auto range = infrasonic::FeedbackSynth::Engine::kTuneRangeSemi;
    const auto semi = norm * 2.f * range - range;
    auto nearest = kTuneWhiteNotes[0];
    for (auto note: kTuneWhiteNotes) {
        if (std::abs(note - semi) < std::abs(nearest - semi)) nearest = note;
    }
    return (nearest + range) / (2.f * range);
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
            case kTapPadBodyTracking:
                _core.set_body_tracking(!_core.is_body_tracking());
                break;
            case kTapPadDrone:
                _set_drone_mode(!_core.is_droning());
                break;
            case kTapPadScale:
                _scale = (_scale + 1) % _scale_count;
                break;
            case kTapPadAutoPump:
                _core.toggle_auto_pump();
                break;
            case kTapPadSensitivity:
                _set_pad_sensitivity((_pad_sensitivity + 1) % kPressureSensitivity.size());
                break;
            case kTapPadMode:
                _next_mode();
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
    auto note = _octave_note(_scales[_scale][index]);
    _pad_notes[pad] = note;
    // The press starts from 0: a touch alone gives the voice no feedback
    _pads_pressure_peak[pad] = 0.f;
    _trigger_note(note);
    _core.set_note_feedback_scale(note, 0.f);
    _pads_holding |= 1 << pad;
}
void CoreUI::_on_pad_release(const uint16_t pad)
{
    _pads_tap_touch &= ~(1 << pad);
    // Only touches that played a note release one (not Tap combos or octave plates)
    if (!(_pads_holding & (1 << pad))) return;
    _pads_holding &= ~(1 << pad);
    // The note keeps the scale it last got: nothing is pushed, so nothing jumps
    _release_note(_pad_notes[pad]);
}

// Pressure → feedback of the voice playing the plate's note, like MIDI aftertouch
void CoreUI::_process_pads_pressure()
{
    for (uint16_t pad = 0; pad < kNumNotePads; pad++) {
        // Only the press beyond a touch counts, rescaled to 0..1 so the feedback rises
        // from 0; a plate touched with Tap held gives nothing
        const auto above_touch = (_hw.GetPadPressure(pad) - kPadTouchPressure) / (1.f - kPadTouchPressure);
        const auto is_tap_touch = _pads_tap_touch & (1 << pad);
        _pads_pressure_in[pad] = is_tap_touch ? 0.f : std::max(above_touch, 0.f);
    }
}

// At callback rate. Pressure scales the held note's feedback, up to the knob.
void CoreUI::_apply_pads_pressure()
{
    const auto sensitivity = kPressureSensitivity[_pad_sensitivity];
    for (uint16_t pad = 0; pad < kNumNotePads; pad++) {
        // Only held plates: a let-go note keeps the scale it last got
        if (!(_pads_holding & (1 << pad))) continue;
        const auto pressure = std::min(_pads_pressure_in[pad] * sensitivity, 1.f);
        // The voice gets the peak: up at once, down slowly, so the press dropping as
        // the finger lifts doesn't cut the feedback before the release
        auto& peak = _pads_pressure_peak[pad];
        const auto held = std::max(pressure, peak + (pressure - peak) * _let_go_peak_kof);
        // Only push changes, so the core isn't recomputing every voice each block
        if (held == peak) continue;
        peak = held;
        _core.set_note_feedback_scale(_pad_notes[pad], held);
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
        rest::GetActivity().Note(rest::Source::Sync); // TIM5 tick: the only writer
    }
    was_high = is_high;
    // The clock is only touched here, in the timer interrupt (SynClock isn't
    // thread-safe)
    auto realtime = _midi.process();
    // The manual link reports here, where MIDI is parsed and sent from; not while USB transfer
    // mode has USB MIDI off (nothing would send it)
    const auto now = System::GetNow();
    if (_midi.usb_enabled() && _link.report_due(now)) {
        _fill_link_values(_link_values);
        _link.report(_link_values);
    }
    // Only while following the master. Before its first pulse there's no
    // need: switching to its clock restarts the clock anyway.
    if (realtime.start && _core.external_clock()) {
        _core.handle_start();
    }
    if (_use_midi_clock && realtime.pulses > 0) {
        _core.set_external_clock(true);
        _external_clock_timer.Restart();
    }
    else if (_external_clock_timer.HasPassedMs(150)) {
        _core.set_external_clock(false);
    }
    _core.tick(realtime.pulses); // ignored by the internal clock
}
