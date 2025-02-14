#pragma once

#ifndef LFO_H
#define LFO_H

#include "lutsinosc.h"

namespace spotykach {

class LFO {
public:
    LFO() {};
    ~LFO() {};

    void init(const float sample_rate) { _sine.init(sample_rate); }
    
    void set_freq(const float freq) { _sine.set_freq(freq); }

    float process() { return _sine.process(); }

private:
    LUTSinOsc _sine;
};
};

#endif