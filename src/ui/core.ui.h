#pragma once

#include <daisy_seed.h>
#include <functional>
#include <cstring>
#include <bitset>

#include "../common.h"
#include "color.h"
#include "hw/hardware.h"
#include "core/core.h"
#include "nocopy.h"
#include "hold.h"
#include "mvalue.h"
#include "speed.map.h"
#include "calibrator.h"

namespace spotykach { 

class CoreUI {
public:
    CoreUI(Hardware&, Core&, Settings&);
    ~CoreUI() = default;

    void init();
    void process();
    void read_cv();

    void show_rec();

    void set_lfo(const float a, const float b)  {
        _lfo_a = a;
        _lfo_b = b;
    }

    void calibrate();

private:
    NOCOPY(CoreUI)

    static constexpr int kReelColor     = 0xff9400;
    static constexpr int kSliceColor    = 0x0000ff;
    static constexpr int kDriftColor    = 0x00ff00;

    void _process_ui_queue();
    void _process_midi();
    void _process_switches();
    void _read_gate();

    void _on_pad_touch(Hardware::Pad pad);
    void _on_pad_release(Hardware::Pad pad);

    void _on_tick();

    void _draw_leds();
    void _guide_calibration();

    void _on_play_touch(const Deck::Ref, const bool reverse);

    Hardware& _hw;
    Core& _core;
    Settings& _settings;
    Calibrator _calibrator;

    daisy::UiEventQueue _ui_queue;
    daisy::PotMonitor<Hardware, Hardware::kNumAnalogControls> _pot_monitor;

    Hold<30> _hold_clear_a; //1.5s
    Hold<30> _hold_clear_b; //1.5s
    Hold<5>  _hold_click_mix; //250ms

    MValue _deck_a_mix;
    MValue _deck_a_feedback;

    MValue _deck_b_mix;
    MValue _deck_b_feedback;

    MValue _click_mix;

    float _lfo_a;
    float _lfo_b;

    daisy::StopwatchTimer _blink_timer;
    daisy::StopwatchTimer _rotate_play_timer;
    int _play_inc_a;
    int _play_inc_b;
    bool _show_rec_a;
    bool _show_rec_b;
    bool _middle_pitch_a;
    bool _middle_pitch_b;

    bool _tempo_tap;

    std::bitset<2> _gate_in;

    daisy::StopwatchTimer _led_timer;
    daisy::StopwatchTimer _midi_timer;
    uint16_t _last_pot_moved_a;
    uint16_t _last_pot_moved_b;
    bool    _test_note_on;
    bool    _midi_in_note_on;
    uint8_t _midi_in_nn;

    SpeedMap<60> _speed_map;

    enum Touched: uint8_t {
        ModSrcA,
        ModSrcB,
        Shift,
        TouchedOptions
    };
    std::bitset<TouchedOptions> _touched;

    bool _is_alt_touched;
    bool _led_on;
    bool _was_tapped;
};

};


