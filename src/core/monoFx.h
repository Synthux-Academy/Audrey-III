#pragma once

#include "nocopy.h"
#include "daisysp.h"

namespace spotykach {

class MonoFx {
public:
    
    void init(const float sample_rate);

    void set_intensity(const float norm);
    float intensity() const { return _intensity; }
    void set_mix(const float norm);
    float mix() const { return _mix; }

    // Controls
    void set_soft_saturate_tresh(const float norm);
    void set_drive(const float norm);
    void set_dust_mix(const float norm);
    void set_density(const float norm);

    void process(float& inout0, float& inout1);

private:
    
    daisysp::Dust _dust;
    daisysp::Overdrive _drive;

    float _mix = 0.5f;
    float _intensity = 0.5f;
    float _soft_saturate_tresh = 0.8f;
    float _dust_mix = 0.2f;
};

};
