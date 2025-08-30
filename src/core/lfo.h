#pragma once

#ifndef LFO_H
#define LFO_H

#include "lutsinosc.h"
#include "daisysp.h"
#include "random.lfo.h"

namespace spotykach {

class LFO {
public:
    enum class Type: uint8_t {
        sine,
        square,
        saw,
        random
    };

    LFO() = default;
    ~LFO() = default;

    void init(const float sample_rate) { 
        _sine.init(sample_rate); 
        _osc.Init(sample_rate);
        _osc.SetAmp(1.f);
        _random.init(sample_rate);
    }
    
    void set_speed(const float value) { 
        _sine.set_freq(value); 
        _osc.SetFreq(value);
        _random.set_freq(value);
    }

    void set_glow(const float val) {
        if (val < .5f) _amp = 1.5f * val / (val + 1.f); 
        else _amp = val * val * 0.6666666667f + .334f;
        _amp = std::clamp(_amp, 0.f, 1.f);
    }

    void set_type(const Type type) {
        _type = type;

        switch (_type) {
            case Type::saw: _osc.SetWaveform(daisysp::Oscillator::WAVE_RAMP); break;
            case Type::square: _osc.SetWaveform(daisysp::Oscillator::WAVE_SQUARE); break;
            default: break;
        }
    }

    float process() {
        return (_sample() + 1.f) * .5f * _amp;
     }

private:
    
     float _sample() {
        switch (_type) {
            case Type::saw: return _osc.Process();
            case Type::square: return _osc.Process();
            case Type::random: return _random.process();
            default: return _sine.process();
        }
     } 

    LUTSinOsc _sine;
    RandomLFO _random;
    daisysp::Oscillator _osc;

    Type _type;

    float _amp;
};
};

#endif