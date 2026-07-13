#pragma once

#include <array>
#include <daisysp.h>
#include "biquad.h"
#include "fx.string.h"
#include "softswitch.h"

namespace synthux {
namespace audrey {

class FxEngine {
public:
    FxEngine() = default;
    ~FxEngine() = default;

    void init(const float sample_rate);
    void process(const float in0, const float in1, float& out0, float& out1);

    void set_resonator_on(const bool on) { _onoff.set_on(_drone || on); }
    void set_drone(const bool on) { _drone = on; }

    void set_resonator_freq_norm(const float);
    void set_resonator_freq_mult(const float);
    void set_resonator_brightness(const float);
    void set_resonator_nonlinearity(const float);
    void set_resonator_damping(const float);

    void set_drive_norm(const float);

    void set_chorus_norm(const float);

    void set_lpf_norm(const float);
    void set_hpf_norm(const float);


private:
    FxString _resonator;

    daisysp::Overdrive _drive[2];

    daisysp::ChorusEngine _chorus[2];
    float _chorus_mix;

    infrasonic::LPF12 _lpf;
    infrasonic::HPF12 _hpf;

    SoftSwitch _onoff;
    bool _drone { false };

    float _base_freq_hz;
    float _freq_mult;
    void _apply_freq();
};

}
}
