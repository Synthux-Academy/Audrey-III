#pragma once

#include "../nocopy.h"
#include "daisysp.h"

namespace spotykach {

class MonoFx {
public:
    
    void init(const float sample_rate);

    void set_intencity(const float norm);
    float get_intencity();
    void set_mix(const float norm);
    float get_mix();

    void process(float& inout0, float& inout1);

private:
    
    daisysp::Dust _dust;
    daisysp::Overdrive _drive;

    float _mix = 1.0f;
    float _intencity = 0.0f;
    float _soft_saturate_tresh = 0.0f;

};

};
