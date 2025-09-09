#pragma once

#include "../nocopy.h"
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
    float get_grit_intencity();
    void set_grit_mix(const float norm);
    float get_grit_mix();

    void set_flux_on(const bool);
    void set_drift_on(const bool);

    void process(float& inout0, float& inout1);

private:
    
    daisysp::SampleRateReducer _reducer;
    daisysp::Dust _dust;
    daisysp::Drip _drip;
    daisysp::Overdrive _drive;
    daisysp::Limiter _limit;
    daisysp::Decimator _decimator;
    daisysp::Flanger _flanger;

    float _sample_rate = 48000;
    float _mix_grit_poly = 1.0f;
    float _mix_grit_chord = 1.0f;
    float _mix_grit_mono = 1.0f;
    float _intensity_mono = 0.0f;
    float _intensity_poly = 0.0f;
    float _intensity_chord = 0.0f;

    NOCOPY(Fx)

    Mode _mode;
};

};
