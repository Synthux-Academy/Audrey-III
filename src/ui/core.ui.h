#pragma once

#include <daisy_seed.h>
#include <functional>
#include <cstring>
#include <bitset>
#include <array>

#include "../common.h"
#include "color.h"
#include "hw/hardware.h"
#include "core/core.h"
#include "nocopy.h"
#include "hold.h"
#include "mvalue.h"
#include "speed.map.h"
#include "calibrator.h"
#include "time.iterval.h"
#include "led.ring.h"
#include "../core/mparam.h"

namespace spotykach { 

class CoreUI {
public:
    CoreUI(Hardware&, Core&, Settings&);
    ~CoreUI() = default;

    struct Cluster
    {
        float brightness;
        float position;
        float size;
        float time;
        int state; // 0 is idle, 1 is growing, 2 is shrinking
    };

    void init();
    void process();
    void read_cv();

    void set_lfo(const float a, const float b)  {
        _lfo_a = a;
        _lfo_b = b;
    }

    void calibrate(const bool recalibrate);

private:
    NOCOPY(CoreUI)

    static constexpr std::array<float, 7> kSpeedSteps = { 
        .125f,          // -24
        .25f,           // -12
        .33371f,        // -7
        .5f,            // 0
        .5830516667f,   // 7 
        .666666667f,    // 12
        1.f             // 24
    };

    static constexpr int kReelColor     = 0xff9400;
    static constexpr int kSliceColor    = 0x0000ff;
    static constexpr int kDriftColor    = 0x00ff00;
    static constexpr int kDelayColor    = 0xFF6565;
    static constexpr int kSoftFxColor   = 0xFFD524;
    static constexpr int kHarshFxColor  = 0xFF9A24;

    void _process_ui_queue();
    void _process_midi();
    void _process_switches();
    void _process_gate_in();
    void _process_modulator_pads(auto &param, float val);

    void _on_pad_touch(Hardware::Pad pad);
    void _on_pad_release(Hardware::Pad pad);

    void _on_tick();

    float snapped_speed(const float speed);

    void _draw_leds();
    void _draw_loading_leds(const float t);
    void _draw_ring(const Modulator::Ref, const uint32_t color, const float t);
    void _draw_pitch_ring(const Modulator::Ref, const uint32_t color, float t);
    void _set_led(const uint16_t ring, const uint16_t idx, const int color, const float brightness);
    void _draw_ring_param(int ring, uint16_t i, int mode_color_a, float intensity, float mix);
    void _draw_audrey_ledring(const Modulator::Ref ref, const float t);

    float _seconds_to_t(float seconds);
    void _draw_value_to_ring(const Modulator::Ref ref, spotykach::ParameterManager::Parameter& param, uint16_t ctrl);
    Hardware& _hw;
    Core& _core;
    Settings& _settings;
    Calibrator _calibrator;

    daisy::UiEventQueue _ui_queue;
    daisy::PotMonitor<Hardware, Hardware::kNumAnalogControls> _pot_monitor;
    std::bitset<Hardware::CTRL_LAST> _init;
    std::bitset<Hardware::CTRL_LAST> _moved;

    uint16_t last_pot_moved = 99;

    Hold<30> _hold_clear_a; //1.5s
    Hold<30> _hold_clear_b; //1.5s
    Hold<10>  _hold_click_mix; //250ms

    std::array<Cluster, 5> _clusters;


    MValue _click_mix;

    LEDRing _ring;

    float _lfo_a;
    float _lfo_b;

    const float _t_frame = 0.0005f;
    const float _t_step = 0.002f;

    bool _is_init;
    daisy::StopwatchTimer _startup_timer;

    daisy::StopwatchTimer _led_timer;
    daisy::StopwatchTimer _blink_timer;

    int _play_inc_a;
    int _play_inc_b;
    bool _show_rec_a;
    bool _show_rec_b;
    int8_t _alt_blink_count_a;
    int8_t _alt_blink_count_b;
    bool _middle_pitch_a;
    bool _middle_pitch_b;
    float pitch_seg_a;
    float pitch_seg_b;

    bool _tempo_tap;

    std::bitset<2> _gate_in;
    TimeInterval<8/*ms*/> _gate_a_latency;
    TimeInterval<8/*ms*/> _gate_b_latency;

    SpeedMap<60> _speed_map;

    TimeInterval<1500/*ms*/> _pot_latency;

    enum Touched: uint8_t {
        ENV_A,
        ENV_B,
        ALT,
        LFO,
        INPUT,
        PAD1,
        PAD2,
        PAD3,
        PAD4,
        PAD5,
        TouchedOptions
    };
    std::bitset<TouchedOptions> _touched;
    // std::bitset<Deck::Ref::Count> _pitch_quantized;

    bool _led_on;
    bool _was_tapped;
    bool _leds_loaded;
};

};
