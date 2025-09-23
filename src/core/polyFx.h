#pragma once

#include "nocopy.h"
#include "daisysp.h"

namespace spotykach {

class PolyFx {
public:
    
    void init(const float sample_rate);

    void set_intensity(const float norm);
    float intensity() const { return _intensity; }
    void set_mix(const float norm);
    float mix() const { return _mix; }

    void set_downsamplefactor(const float norm);
    void set_bitcrushfactor(const float norm);
    void set_bitstocrush(const float norm);
    void set_frequency(const float norm);

    void process(float& inout0, float& inout1);

private:
    daisysp::Decimator _decimator;
    daisysp::SampleRateReducer _reducer;

    float _mix = 1.0f;
    float _intensity = 0.0f;
};

};
