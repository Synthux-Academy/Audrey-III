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
    void process_loop_rate();
    void process_audio_cb_rate();
    void tick();

private:
    NOCOPY(CoreUI)

    static constexpr uint8_t kScale[] = { 24, 37, 54, 63, 70 };
    static constexpr int8_t kNoNote = -1;

    // Pad max delta per sensitivity level, set with Tap + note pad (low → high)
    static constexpr std::array<float, 3> kPadSensitivity = { 500.f, 375.f, 50.f };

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

    void _on_pad_touch(const uint16_t);
    void _on_pad_release(const uint16_t);
    void _process_pads_pressure();
    int8_t _pad_note_index(const uint16_t) const;

    void _trigger_note(const uint8_t);
    void _release_note(const uint8_t);
    bool _is_the_drone_note() const;

    void _draw_leds();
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

    synthux::MValue _pump_amnt;
    synthux::MValue _pump_size;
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
    bool _drone_mode;
    bool _is_tap_pushed;
    bool _val_init;
    float _pads_pressure;
};

};
};
