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
#include "touch.h"
#include "nocopy.h"
#include "hold.h"
#include "mvalue.h"
#include "speed.map.h"
#include "time.iterval.h"
#include "led.ring.h"
#include "core/mparam.h"
#include "settings.h"

namespace synthux {
namespace audrey { 

class CoreUI {
public:
    CoreUI(Hardware&, Core&, Settings&);
    ~CoreUI() = default;

    struct Cluster {
        float brightness;
        float position;
        float size;
        float time;
        uint8_t state; // 0 is idle, 1 is growing, 2 is shrinking
    };

    void init();
    void process();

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

    static constexpr int kLFOColor      = 0x0000ff;
    static constexpr int kEnvBColor     = 0xff0f99;
    static constexpr int kEnvAColor     = 0x00ff00;
    static constexpr int kFollowerColor = 0x00e1ff;

    void _process_ui_queue();
    void _process_midi();
    void _process_switches();

    void _draw_leds();
    void _draw_loading_leds(const float t);
    void _draw_pitch_ring( const uint32_t color, float t);
    void _set_led(const uint16_t ring, const uint16_t idx, const int color, const float brightness);
    void _draw_ring_param(int ring, uint16_t i, int mode_color_a, float intensity, float mix);
    void _draw_audrey_ledring(const float t);
    float _seconds_to_t(float seconds);
    void _draw_value_to_ring(MValue& param, uint16_t ctrl);
    void _draw_mvalue(MValue& m_value, int color, float additional_val = 0.0f);
    
    Hardware&   _hw;
    Core&       _core;
    Settings&   _settings;
    Touch       _touch;

    daisy::UiEventQueue _ui_queue;
    daisy::PotMonitor<Hardware, Hardware::kNumAnalogControls> _pot_monitor;
    std::bitset<Hardware::CTRL_LAST> _init;
    std::bitset<Hardware::CTRL_LAST> _moved;

    uint16_t last_pot_moved = 99;

    std::array<Cluster, 5> _clusters;

    std::array<MValue, 5> _fx_reso_freq;

    LEDRing _ring;

    const float _t_frame = 0.0005f;
    const float _t_step = 0.002f;

    bool _is_init;
    daisy::StopwatchTimer _startup_timer;

    daisy::StopwatchTimer _led_timer;
    daisy::StopwatchTimer _blink_timer;

    bool _tempo_tap;
    SpeedMap<60> _speed_map;

    TimeInterval<1500/*ms*/> _pot_latency;

    bool _is_tap_pushed;
    bool _leds_loaded;
};

};
};