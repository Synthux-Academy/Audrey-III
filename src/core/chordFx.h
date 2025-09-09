#pragma once

#include "../nocopy.h"
#include "daisysp.h"

namespace spotykach {

class ChordFx {
public:
    
    void init(const float sample_rate);

    void set_intencity(const float norm);
    float get_intencity();
    void set_mix(const float norm);
    float get_mix();

    void process(float& inout0, float& inout1);

private:
    daisysp::Overdrive _drive;
    daisysp::Resonator _res;
    
    float _mix = 1.0f;
    float _intencity = 0.0f;
};

};
