#pragma once

#include "../nocopy.h"
#include "mode.h"
#include "monoFx.h"
#include "polyFx.h"
#include "chordFx.h"
#include "echo.h"

#include <memory>

namespace spotykach {

class Fx {
public:
    Fx() = default;
    ~Fx() = default;

    void init(const float sample_rate);

    void set_mode(const Mode);

    void set_flux_intensity(const float norm);
    float get_flux_intensity();
    void set_flux_mix(const float norm);
    float get_flux_mix();

    void set_param_1(const float norm);
    void set_param_2(const float norm);
    void set_param_3(const float norm);
    void set_param_4(const float norm);

    void set_grit_intensity(const float norm);
    float get_grit_intensity();
    void set_grit_mix(const float norm);
    float get_grit_mix();

    void set_flux_on(const bool);
    void set_drift_on(const bool);

    void process(float& inout0, float& inout1);

private:
    MonoFx _mono_fx;
    PolyFx _poly_fx;
    ChordFx _chord_fx;

    float _sample_rate = 48000;
    float _flux_mix = 1.0f;
    float _flux_intensity = 0.0f;
    float _param1 = 0.0f;
    float _param2 = 0.0f;
    float _param3 = 0.0f;
    float _param4 = 0.0f;
    static constexpr size_t kMaxEchoDelaySamp = 48000 * 5;
    using EchoDelayPtr = std::unique_ptr<infrasonic::EchoDelay<kMaxEchoDelaySamp>>;
    EchoDelayPtr echo_delay_[2];
    
    NOCOPY(Fx)

    Mode _mode;
};

};
