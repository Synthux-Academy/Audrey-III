#pragma once

#include <daisy_seed.h>
#include <functional>
#include <cstring>
#include <bitset>
#include <array>

#include "infrasonic.utils.h"
#include "color.h"
#include "hw/hardware.h"
#include "core/core.h"
#include "core.midi.h"
#include "manual.link.h"
#include "nocopy.h"
#include "hold.h"
#include "mvalue.h"
#include "speed.map.h"
#include "time.iterval.h"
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
#ifdef AUDREY_BOARD_INTEGRATED
    // Blocking: the startup heartbeat, before the audio starts. flipped() is asked
    // every frame; once it returns true (auto-sleep was just flipped and the
    // start-up colour set to match), the two beats start again, in the new colour.
    void play_startup_heartbeat(const std::function<bool()>& flipped);
#else
    // Blocking: the startup heartbeat, before the audio starts
    void play_startup_heartbeat();
#endif
    void process_loop_rate();
    void process_audio_cb_rate();
    void tick();
    // The manual asked over USB for update mode (the manual link)
    bool update_mode_requested() const { return _link.update_mode_requested(); }

#ifdef AUDREY_BOARD_INTEGRATED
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
    static constexpr uint32_t kAutoSleepOnColor  = 0xff0000;
    static constexpr uint32_t kAutoSleepOffColor = 0x0000ff;
    // Auto-sleep flipped after the start-up beats (plate 1 let go late): the logo
    // beats twice more in the start-up colour, as at start-up, then as usual
    void show_setting_beats();
#endif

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

    // Tap (SW2) held + plate
    static constexpr uint16_t kTapPadBodyTrack   = 0; // plate 1 ("mode"): body tracks the note on/off
    static constexpr uint16_t kTapPadDrone       = 1; // plate 2: drone mode on/off
    static constexpr uint16_t kTapPadScale       = 2; // plate 3: next scale
    static constexpr uint16_t kTapPadAutoPump    = 3; // plate 4: auto pump on/off
    static constexpr uint16_t kTapPadSensitivity = 4; // plate 5: next pressure sensitivity
    static constexpr uint16_t kTapPadDucking     = 5; // plate 6 (lowest note): input ducking on/off

    static constexpr bool kDroneAtStart = false;

    // Tap + tune knob snaps the tune to these, in semitones: the white notes from C
    // an octave down to C an octave up, tune 0 being C
    static constexpr std::array<int8_t, 15> kTuneWhiteNotes = {
        -12, -10, -8, -7, -5, -3, -1, 0, 2, 4, 5, 7, 9, 11, 12
    };

    // Scales, low to high, played left to right on the window plates: the mode's
    // degrees 1-3-5-7-9-11 from C1, so the 3rd and 7th tell the modes apart.
    // Cycled with Tap + plate 3.
    static constexpr std::array<std::array<uint8_t, kNumNotePads>, 3> kScales = {{
        { 24, 27, 31, 32, 34, 36 }, // C minor
        { 24, 27, 31, 33, 36, 41 }, // C dorian
        { 24, 28, 31, 34, 38, 41 }, // C mixolydian
    }};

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
    static constexpr std::array<float, 3> kPressureSensitivity = { .6f, 1.f, 2.f };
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
        0xff0000, 0xff5000, 0xffffff, 0xffc000, 0x00ff00
    };
    // Drone on: shown under plate 2 while Tap is held (off when drone is off)
    static constexpr uint32_t kDroneLedColor = 0xffffff;
    // Scale major, dorian, mixolydian: shown under plate 3 while Tap is held
    static constexpr std::array<uint32_t, kScales.size()> kScaleColors = { 0xffc000, 0x00ffff, 0xff5000 };
    // Pressure sensitivity low, mid, high: shown under plate 5 while Tap is held
    static constexpr std::array<uint32_t, 3> kSensitivityColors = { 0xff0000, 0xffc000, 0x00ff00 };
    // Input ducking off, on: shown under plate 6 while Tap is held
    static constexpr std::array<uint32_t, 2> kDuckingColors = { 0x0000ff, 0xff00ff };
    // Auto pump off, on: shown under plate 4 while Tap is held
    static constexpr std::array<uint32_t, 2> kPumpingColors = { 0x0000ff, 0xff00ff };
    // Body tracking off, on: shown under plate 1 while Tap is held
    static constexpr std::array<uint32_t, 2> kBodyTrackColors = { 0x0000ff, 0x00ff00 };
    static constexpr float kStatusLedBrightness = 0.5f;

    // Heartbeat on the LED behind the logo, faster with more feedback
    static constexpr uint16_t kHeartLed = 2;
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

    static constexpr std::array<float, 7> kSpeedSteps = { 
        .125f,          // -24
        .25f,           // -12
        .33371f,        // -7
        .5f,            // 0
        .5830516667f,   // 7 
        .666666667f,    // 12
        1.f             // 24
    };

    static constexpr int kLFOColor      = 0x0000ff;
    static constexpr int kEnvBColor     = 0xff0f99;
    static constexpr int kEnvAColor     = 0x00ff00;
    static constexpr int kFollowerColor = 0x00e1ff;

    static constexpr uint8_t kMaxFireClusters = 8;

    void _process_ui_queue();
    void _process_switches();

    void _on_midi_note_on(const uint8_t note, const uint8_t velocity);
    void _on_midi_note_off(const uint8_t note);
    void _on_midi_cc(const uint8_t control_number, const float value);
    void _fill_link_values(ManualLink::Values&);

    void _on_pad_touch(const uint16_t);
    void _on_pad_release(const uint16_t);
    void _process_pads_pressure();
    void _apply_pads_pressure();
    int8_t _pad_note_index(const uint16_t) const;
    float _snap_tune_norm(const float) const;
    uint8_t _octave_note(const uint8_t) const;
    void _set_drone_mode(const bool);

    void _trigger_note(const uint8_t);
    void _release_note(const uint8_t);
    bool _is_the_drone_note() const;

    void _draw_leds();
    void _draw_board_leds(const infrasonic::Color& ring_color);
    float _heartbeat_brightness(const float phase, const float depth) const;
    void _draw_loading_leds(const float t);
    void _draw_pitch_ring( const uint32_t color, float t);
    void _set_led(const uint16_t ring, const uint16_t idx, const int color, const float brightness);
    void _draw_ring_param(int ring, uint16_t i, int mode_color_a, float intensity, float mix);
    float _seconds_to_t(float seconds);
    void _draw_value_to_ring(MValue& param, uint16_t ctrl);
    void _draw_mvalue(MValue& m_value, int color, float additional_val = 0.0f);

    Hardware&   _hw;
    Core&       _core;
    CoreMIDI    _midi;
    Settings&   _settings;
    ManualLink  _link;
    ManualLink::Values _link_values {};

    synthux::MValue _pump_amnt;
    synthux::MValue _pump_size;
    synthux::MValue _verb_send;
    synthux::MValue _verb_decay; // knob position over the reverb feedback range
    float _verb_feedback = kReverbFeedbackStart;
    daisy::StopwatchTimer _val_init_timer;

    daisy::UiEventQueue _ui_queue;
    daisy::PotMonitor<Hardware, Hardware::kNumAnalogControls> _pot_monitor;

    std::array<SmoothValue, Hardware::CTRL_LAST> _values;

    LEDRing _ring;
    daisy::StopwatchTimer _led_timer;
    std::array<Cluster, kMaxFireClusters> _led_clusters;
    const float _t_frame = 0.0005f;
    const float _t_step = 0.002f;

    bool _leds_loaded;

    bool _is_tap_pushed;
    bool _val_init;
    std::array<float, kNumNotePads> _pads_pressure_peak {}; // peak of the scale, pushed as the note's feedback scale
    std::array<float, kNumNotePads> _pads_pressure_in {}; // note-plate pressure above the touch
    float _let_go_peak_kof;
    int8_t _octave = 0;
    float _heart_phase = 0.f; // 0..1 within the current beat
    uint8_t _pad_sensitivity = 1; // index in kPressureSensitivity, mid at power-up
    uint8_t _scale = 1; // index in kScales, dorian at power-up
    // Note each note plate last played, kept after release so its LED follows the decay
    std::array<uint8_t, kNumNotePads> _pad_notes;
    uint16_t _pads_holding = 0; // note plates whose touch played a note, until released
    uint16_t _pads_tap_touch = 0; // plates touched while Tap was held, until released

#ifdef AUDREY_BOARD_INTEGRATED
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
    // Main loop only (set before it starts)
    RestDisplay _rest_display = RestDisplay::Normal;
    uint32_t _fall_asleep_since = 0;
    uint32_t _startup_heart_color = kHeartColor;
    bool _setting_beats = false; // show_setting_beats, until its two beats are done
    uint32_t _setting_beats_since = 0;
#endif
};

};
};
