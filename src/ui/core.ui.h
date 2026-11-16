#pragma once

#include <daisy_seed.h>
#include <functional>
#include <cstring>
#include <bitset>
#include <array>
#include <atomic>

#include "infrasonic.utils.h"
#include "color.h"
#include "hw/hardware.h"
#include "core/core.h"
#include "core.midi.h"
#include "manual.link.h"
#include "nocopy.h"
#include "mvalue.h"
#include "led.ring.h"
#include "settings.h"
#include "smooth.value.h"

namespace synthux {
namespace audrey { 

class CoreUI {
public:
    CoreUI(Hardware&, Core&, Settings&);
    ~CoreUI() = default;

    struct Cluster
    {
        float brightness;   // current rendered intensity (envelope * flicker)
        float position;     // normalized 0..1 position on the ring, fixed for the cluster's life
        float size;         // current glow width, in LED-step units
        float time;         // elapsed seconds in the current state
        int   state;        // 0 is idle, 1 is growing/holding, 2 is shrinking

        float hold_time;      // seconds to hold at full brightness before shrinking
        float flicker_value;  // smoothed random walk in [-1, 1] driving the fire flicker
        float flicker_depth;  // how far this cluster's flicker dips below full brightness (10-30%)
    };

    void init(const float audio_cb_rate);
    // Blocking: the startup heartbeat, before the audio starts
    void play_startup_heartbeat();
    void process_loop_rate();
    void process_audio_cb_rate();
    void tick();
    // The manual asked over USB for update mode (the manual link)
    bool update_mode_requested() const { return _link.update_mode_requested(); }

    CoreMIDI& midi() { return _midi; }

    // A save from the web page (main loop): new scales and MIDI settings at once; in the
    // mode playing, the current scale, sensitivity, body tracking and ducking follow their
    // stored values if those changed
    void apply_settings(const Settings::Data& now, const Settings::Data& before);

    // Rest mode display (specs/auto-sleep.md), set by the main loop:
    // - Normal: the usual picture
    // - FallingAsleep: from since_ms (rest::IdleTimer::FallAsleepAt), every LED
    //   crossfades to blue and breathes slowly, slower and dimmer, until only the
    //   rest beat is left when rest is due (since_ms + rest::kFallAsleepMs)
    // - Resting: every LED off but the one behind the logo, which beats slowly in
    //   blue; a slower LED frame rate
    enum class RestDisplay : uint8_t { Normal, FallingAsleep, Resting };
    void set_rest_display(const RestDisplay display, const uint32_t since_ms = 0)
    {
        _rest_display = display;
        if (display == RestDisplay::FallingAsleep) _fall_asleep_since = since_ms;
    }
    // Start-up heartbeat colour: red = auto-sleep on, blue = off
    void set_startup_heart_color(const uint32_t color) { _startup_heart_color = color; }
    static constexpr uint32_t kAutoSleepOffColor = 0x0000ff;
    // Started by Tap held 5 s at power-on (auto-sleep flipped), so Tap may still be
    // down: that press taps no tempo and shifts nothing until Tap has been let go
    void ignore_tap_until_released() { _tap_ignored = true; }

private:
    NOCOPY(CoreUI)

    static constexpr int8_t kNoNote = -1;
    static constexpr uint8_t kNoPadNote = 0xFF;

    // Audrey IV faceplate: plate N = pad N-1. Plates 1-6 sit under the LED
    // windows, right to left; plate 7 is lower left, plate 8 upper left.
    static constexpr uint16_t kNumNotePads   = 6;
    static constexpr uint16_t kPadOctaveDown = 6; // plate 7
    static constexpr uint16_t kPadOctaveUp   = 7; // plate 8
    static constexpr int8_t kMaxOctaveShift  = 2;

    // Tap (SW2) held + plate. Input ducking is on Tap + the input knob.
    static constexpr uint16_t kTapPadBodyTracking = 0; // plate 1 (highest note): body tracking on/off
    static constexpr uint16_t kTapPadDrone       = 1; // plate 2: drone mode on/off
    static constexpr uint16_t kTapPadScale       = 2; // plate 3: next scale
    static constexpr uint16_t kTapPadAutoPump    = 3; // plate 4: auto pump on/off
    static constexpr uint16_t kTapPadSensitivity = 4; // plate 5: next pressure sensitivity
    static constexpr uint16_t kTapPadMode        = 5; // plate 6 (lowest note): next mode

    // Tap + input knob: input ducking. The lower half of
    // the knob is off, the upper half on, with this much hysteresis around the middle.
    // While the knob moves (and kKnobChoiceShowMs after), the plate LEDs show the choice:
    // the left three (plates 6-4) for off, the right three (plates 1-3) for on.
    static constexpr float    kKnobChoiceHysteresis = 0.03f;
    static constexpr uint32_t kKnobChoiceShowMs     = 500;
    enum class KnobChoice: uint8_t { none, input_ducking };

    static constexpr bool kDroneAtStart = false;

    // A mode's pump size (1 bar, 1/2, 1/4) in quarter notes, for Core::set_pump_quarters
    static constexpr std::array<uint8_t, Settings::kNumPumpSizes> kPumpQuarters = { 4, 2, 1 };

    // Tap + echo speed knob picks the echo time as a division of the clock, in bars
    // (4 quarter notes), knob zones low to high. It follows the tempo until the knob
    // moves without Tap. Times outside the echo's range are held at its ends.
    // A division crossfades to its time (Core::set_echo_speed_jumps); the knob alone
    // glides.
    static constexpr std::array<float, kNumNotePads> kEchoDivisions = {
        1.f / 16.f, 
        1.f / 8.f, 
        3.f / 16.f, // 1/8.
        1.f / 4.f, 
        3.f / 8.f,  // 1/4.
        1.f / 2.f
    };
    static constexpr int8_t kNoEchoDivision = -1;

    // Tap + tune knob snaps the tune to these, in semitones: the white notes from C
    // an octave down to C an octave up, tune 0 being C
    static constexpr std::array<int8_t, 15> kTuneWhiteNotes = {
        -12, -10, -8, -7, -5, -3, -1, 0, 2, 4, 5, 7, 9, 11, 12
    };

    // Scales, low to high, played left to right on the window plates, come from the
    // settings (Settings::kFactoryScales unless the user changed them). Tap + plate 3
    // cycles through the defined ones.
    static_assert(Settings::kScaleNotes == kNumNotePads);

    // Audrey IV has no reverb decay knob: Tap + reverb knob sets the reverb feedback
    // over this range, from the engine's default at power-up. The reverb is lossless
    // (its tail is set by feedback alone) and sits inside each voice's loop: above
    // about 0.92 a held note builds up without bound (+25 dB RMS at 1), so the top
    // stays at 0.91 (RT60 about 4 s on its own).
    static constexpr float kReverbFeedbackMin   = 0.85f;
    static constexpr float kReverbFeedbackMax   = 0.91f;
    static constexpr float kReverbFeedbackStart = 0.85f;

    // Plate pressure sets the feedback of the voice playing that plate's note, with
    // the knob as its top: feedback = knob * min(press * sensitivity, 1). A touch
    // alone reads about kPadTouchPressure and gives 0; the press is rescaled to 0..1
    // from kPadTouchPressure to full. The sensitivity (low, mid, high) is cycled with
    // Tap + plate 5: low never reaches the knob, high reaches it at half press.
    // The voice follows the press up at once and down with a kLetGoPeakSec time
    // constant, so the press dropping as the finger lifts doesn't cut its tail; on
    // let-go it keeps what it had.
    static constexpr float kPadTouchPressure = 0.2f;
    static constexpr std::array<float, Settings::kNumSensitivities> kPressureSensitivity = { .6f, 1.f, 2.f };
    static constexpr float kLetGoPeakSec = 0.2f;

    // Board LEDs: one under each note plate (plates 1-6), one between plates 7 and 8
    static constexpr std::array<uint16_t, kNumNotePads> kPadLed = { 0, 1, 3, 4, 5, 6 };
    static constexpr uint16_t kOctaveLed = 7;
    // Plate LEDs take the ring's overall fire colour. They always glow at least
    // kPadGlowMin, growing to kPadGlowMax with the feedback in use (knob plus pressure);
    // a played note lights its plate up fully and fades with it.
    static constexpr float kPadGlowMin = 0.15f;
    static constexpr float kPadGlowMax = 0.6f;
    // Envelope level (dB) at which a plate LED reaches dark
    static constexpr float kPadLedFloorDb = -40.f;
    // Octave -2 .. +2: red, orange, white, yellow, green
    static constexpr std::array<uint32_t, 2 * kMaxOctaveShift + 1> kOctaveColors = {
        0xDC5ADC, 
        0xB191DC, 
        0xffffff, 
        0xffc000, 
        0xff0000
    };
    // Tap-held plate options: the factory default white, the second red, the third yellow
    static constexpr uint32_t kOptionDefault = 0xffffff;
    static constexpr uint32_t kOptionSecond  = 0xff0000;
    static constexpr uint32_t kOptionThird   = 0xffc000;
    // Drone off, on: shown under plate 2 while Tap is held
    static constexpr std::array<uint32_t, 2> kDroneColors = { kOptionDefault, kOptionSecond };
    // Scale slot 0, 1, 2 (whatever scale is in it): shown under plate 3 while Tap is held
    static constexpr std::array<uint32_t, Settings::kMaxScales> kScaleColors = { kOptionDefault, kOptionSecond, kOptionThird };
    // Mode 1, 2, 3: shown under plate 6 while Tap is held, and on the web page's tabs
    static constexpr std::array<uint32_t, Settings::kMaxModes> kModeColors = { kOptionDefault, kOptionSecond, kOptionThird };
    // Pressure sensitivity low, mid, high: shown under plate 5 while Tap is held
    static constexpr std::array<uint32_t, Settings::kNumSensitivities> kSensitivityColors = { kOptionThird, kOptionDefault, kOptionSecond };
    // Input ducking off, on: the plate LEDs while Tap + input knob moves
    static constexpr std::array<uint32_t, 2> kDuckingColors = { kOptionDefault, kOptionSecond };
    // Auto pump off, on: shown under plate 4 while Tap is held
    static constexpr std::array<uint32_t, 2> kPumpingColors = { kOptionSecond, kOptionDefault };
    // Body tracking off, on: shown under plate 1 while Tap is held
    static constexpr std::array<uint32_t, 2> kBodyTrackColors = { kOptionSecond, kOptionDefault };
    // Echo division, shown on the plate LEDs (1/16 leftmost) while Tap is held, once
    // the speed knob has moved; red when the time is held at the echo's range
    static constexpr uint32_t kEchoDivisionColor       = 0xffffff;
    static constexpr uint32_t kEchoDivisionCappedColor = 0xff0000;
    static constexpr float kStatusLedBrightness = 0.5f;
    // Pump, attack (Tap + pump), reverb send, reverb feedback (Tap + reverb): while the
    // knob moves (and kValueShowMs after), the ring shows the value as a white segment
    // from the start of the ring instead of the fire. A value the
    // knob hasn't picked up yet adds a red segment from it to the knob, breathing, with
    // a point at the knob (as on Spotykach's rings).
    static constexpr uint32_t kValueShowMs          = 1000;
    static constexpr uint32_t kValueColor           = 0xffffff;
    static constexpr uint32_t kValueDeviationColor  = 0xff0000;
    static constexpr float    kValueBrightness      = 0.6f;
    static constexpr float    kValueBreatheSec      = 1.5f;

    // Heartbeat on the LED behind the logo, faster with more feedback
    static constexpr uint16_t kHeartLed = 2;
    // While Tap is held, the heart LED blinks the clock's quarters instead, for
    // kClockBlinkMs, in the clock source's colour: internal, MIDI (Spotykach's)
    static constexpr uint32_t kClockBlinkMs = 88;
    // Tap held this long shifts the knobs and plates and shows the clock blink; a
    // shorter press is a tap. From the kTapsToBlink-th tap in a row (each press shorter
    // than kShiftHoldMs, less than Tempo::kMaxTapIntervalMs after the one before) the
    // blink shows too, until no tap comes for kMaxTapIntervalMs.
    static constexpr uint32_t kShiftHoldMs = 500;
    static constexpr uint8_t  kTapsToBlink = 3;
    static constexpr std::array<uint32_t, 2> kClockColors = { 0xffffff, 0x00ffef };
    static constexpr uint32_t kHeartColor = 0xff0000;
    static constexpr float kHeartBpmMin = 50.f;  // feedback 0
    static constexpr float kHeartBpmMax = 160.f; // feedback 1
    // Lub-dub as two soft swells (widths and offset in beats), overlapping
    static constexpr float kHeartLubWidth = 0.4f;
    static constexpr float kHeartDubAt    = 0.22f;
    static constexpr float kHeartDubWidth = 0.45f;
    static constexpr float kHeartDubLevel = 0.6f;
    // Brightness between beats (never off) and at the top of a full beat
    static constexpr float kHeartFloor = 0.3f;
    static constexpr float kHeartPeak  = 0.6f;
    // Share of the full swell at feedback 0; grows to all of it at feedback 1
    static constexpr float kHeartIdleDepth = 0.15f;
    // At power-up the heart beats this many times before the audio starts
    static constexpr float kStartupBeats = 2.f;
    static constexpr float kStartupBpm   = 60.f;

    static constexpr uint8_t kMaxFireClusters = 8;

    // MIDI CCs arrive in the timer interrupt and are applied in the main loop, where
    // the knobs, plates and settings are handled; the pump trigger and channel
    // pressure act at once. A CC that finds the queue full is dropped.
    struct MidiCC { uint8_t number; uint8_t value; };
    static constexpr uint8_t kMidiCCQueueSize = 64; // a power of 2

    void _process_ui_queue();
    void _process_switches();
    bool _is_tapping() const;

    void _on_midi_note_on(const uint8_t note, const uint8_t velocity);
    void _on_midi_note_off(const uint8_t note);
    void _on_midi_cc(const uint8_t control_number, const uint8_t value);
    void _on_midi_poly_aftertouch(const uint8_t note, const uint8_t pressure);
    void _on_midi_pitch_bend(const int16_t value);
    void _apply_pitch_bend();
    void _process_midi_ccs();
    void _apply_midi_cc(const uint8_t control_number, const uint8_t value);
    void _stop_notes(const bool quickly);
    void _fill_link_values(ManualLink::Values&);

    void _on_pad_touch(const uint16_t);
    void _on_pad_release(const uint16_t);
    void _process_pads_pressure();
    void _apply_pads_pressure();
    int8_t _pad_note_index(const uint16_t) const;
    float _snap_tune_norm(const float) const;
    uint8_t _octave_note(const uint8_t) const;
    void _set_drone_mode(const bool);
    float _echo_division_sec() const;
    void _apply_echo_division();

    void _trigger_note(const uint8_t);
    void _release_note(const uint8_t);
    bool _is_the_drone_note() const;
    void _load_settings(const Settings::Data&);
    void _load_mode(const Settings::Mode&);
    void _next_mode();
    void _set_mode(const uint8_t mode);
    void _set_pump_interval(const uint8_t interval);
    void _set_pad_sensitivity(const uint8_t level);
    void _knob_choice_moved(const KnobChoice, const float knob);
    bool _knob_choice_on(const KnobChoice) const;

    void _draw_leds();
    bool _show_changing_value();
    void _show_value(synthux::MValue&, const uint32_t color);
    bool _is_changing(const synthux::MValue&) const;
    void _draw_board_leds(const infrasonic::Color& ring_color);
    float _heartbeat_brightness(const float phase, const float depth) const;
    void _draw_pitch_ring( const uint32_t color, float t);
    void _set_led(const uint16_t ring, const uint16_t idx, const int color, const float brightness);
    void _draw_ring_param(int ring, uint16_t i, int mode_color_a, float intensity, float mix);

    Hardware&   _hw;
    Core&       _core;
    CoreMIDI    _midi;
    Settings&   _settings;
    ManualLink  _link;
    ManualLink::Values _link_values {};

    synthux::MValue _pump_amnt;
    synthux::MValue _pump_length;
    synthux::MValue _verb_send;
    synthux::MValue _verb_decay; // knob position over the reverb feedback range
    synthux::MValue _input_level; // the input knob's own job, picked up again after Tap
    synthux::MValue _body;        // the body knob, its start value read after init
    KnobChoice _knob_choice = KnobChoice::none; // shown on the plate LEDs, see kKnobChoiceShowMs
    daisy::StopwatchTimer _knob_choice_timer;   // since the knob last moved
    float _verb_feedback = kReverbFeedbackStart;
    int _changing_value_id = 0;              // the pump / reverb value last moved, see kValueShowMs
    daisy::StopwatchTimer _value_show_timer; // since it last moved
    daisy::StopwatchTimer _val_init_timer;

    daisy::UiEventQueue _ui_queue;
    daisy::PotMonitor<Hardware, Hardware::kNumAnalogControls> _pot_monitor;

    std::array<SmoothValue, Hardware::CTRL_LAST> _values;

    daisy::StopwatchTimer _external_clock_timer;

    LEDRing _ring;
    daisy::StopwatchTimer _led_timer;
    std::array<Cluster, kMaxFireClusters> _led_clusters;
    const float _t_frame = 0.0005f;
    const float _t_step = 0.002f;

    bool _leds_loaded;

    bool _is_tap_pushed = false; // shift: Tap held for kShiftHoldMs
    bool _is_tap_down = false;   // the button itself
    uint32_t _tap_down_ms = 0;   // when it was last pressed
    uint8_t _tap_count = 0;      // short presses in a row, see _is_tapping()
    bool _val_init;
    std::array<float, kNumNotePads> _pads_pressure_peak {}; // peak of the scale, pushed as the note's feedback scale
    std::array<float, kNumNotePads> _pads_pressure_in {}; // note-plate pressure above the touch
    float _let_go_peak_kof;
    int8_t _octave = 0;
    float _heart_phase = 0.f; // 0..1 within the current beat
    uint32_t _clock_quarters = 0;          // Core::quarters() at the last blink
    daisy::StopwatchTimer _clock_blink_timer; // since the last quarter
    uint8_t _pad_sensitivity = 1; // index in kPressureSensitivity, the settings' default at power-up
    std::array<Settings::Scale, Settings::kMaxScales> _scales = Settings::kFactoryScales;
    uint8_t _scale_count = Settings::kMaxScales;
    uint8_t _scale = 0; // index in _scales, the settings' default at power-up
    uint8_t _pump_interval = 0; // index in kPumpQuarters, the mode's pump size unless changed by MIDI
    volatile bool _use_midi_clock = kUseMIDIClockWhenAvailable; // follow a MIDI clock when one arrives
    // Pitch bend: the wheel's last value (-8192..8191) and the range from the settings,
    // semitones either way; both read in tick(), the range written in the main loop
    volatile int16_t _pitch_bend = 0;
    volatile uint8_t _bend_range = Settings::kDefaultBendRange;
    // Note each note plate last played, kept after release so its LED follows the decay
    std::array<uint8_t, kNumNotePads> _pad_notes;
    uint16_t _pads_holding = 0; // note plates whose touch played a note, until released
    uint16_t _pads_tap_touch = 0; // plates touched while Tap was held, until released
    int8_t _echo_division = kNoEchoDivision; // index in kEchoDivisions, or the knob sets the time
    float _echo_division_bpm = 0.f; // tempo the echo time was last set for
    bool _show_echo_division = false; // speed knob moved with Tap held, until Tap is let go
    // Single producer (tick), single consumer (main loop). Both run on the one core,
    // so the indices are plain volatile bytes and std::atomic_signal_fence (a compiler
    // barrier, no instruction) keeps each slot's access on the right side of the
    // index that hands it over.
    std::array<MidiCC, kMidiCCQueueSize> _midi_ccs {};
    volatile uint8_t _midi_cc_write = 0;
    volatile uint8_t _midi_cc_read = 0;

    void _draw_rest_leds();
    void _draw_falling_asleep_leds();
    float _rest_heart_brightness(const uint32_t now_ms) const;
    // Rest heartbeat: the same lub-dub, blue, one beat every 2 s (30 BPM). LED
    // current goes with (level x 0.8 cap)^2.6: floor about 1.5 %, peak about 31 %
    // of full (16 Nov: a 0.3 peak, 2.4 %, was almost invisible on the board)
    static constexpr uint32_t kRestHeartColor = 0x0000ff;
    static constexpr float kRestHeartBpm   = 30.f;
    static constexpr float kRestHeartFloor = 0.25f;
    static constexpr float kRestHeartPeak  = 0.8f;
    static constexpr uint32_t kLedFrameMs     = 2;
    static constexpr uint32_t kRestLedFrameMs = 10;
    // An ignored Tap (ignore_tap_until_released) counts again once it has read up
    // this long in a row, timed from the first main-loop pass: longer than the
    // 8 ms the switch's debounce needs to see a held Tap, and than contact bounce
    static constexpr uint32_t kTapIgnoreReleaseMs = 50;
    // Main loop only (set before it starts)
    RestDisplay _rest_display = RestDisplay::Normal;
    uint32_t _fall_asleep_since = 0;
    uint32_t _startup_heart_color = kHeartColor;
    bool _tap_ignored = false;
    bool _tap_release_timing = false;
    uint32_t _tap_up_since = 0;
};

};
};
