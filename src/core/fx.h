#pragma once

#include "nocopy.h"
#include "daisysp.h"
#include "mode.h"

namespace spotykach {

class Fx {
public:
    Fx() = default;
    ~Fx() = default;

    void init(const float sample_rate);

    void set_mode(const Mode);

    void set_flux_intencity(const float norm);
    void set_flux_mix(const float norm);

    void set_grit_intencity(const float norm);
    void set_grit_mix(const float norm);

    void set_flux_on(const bool);
    void set_drift_on(const bool);

    void process(float& inout0, float& inout1);

private:
    
    daisysp::Oscillator _osc;
    daisysp::Decimator _decimator;
    daisysp::Overdrive _overdrive;
    daisysp::Flanger _flanger;
    daisysp::SampleRateReducer _reducer;
    float _sample_rate = 48000.0f;
    float _mix_decimator = 0.0f;
    float _mix_overdrive = 0.0f;
    float _mix_flanger = 0.0f;
    NOCOPY(Fx)

    Mode _mode;
};

};
