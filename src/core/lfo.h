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
        random,
        follow
    };

    LFO() = default;
    ~LFO() = default;

    void init(const float sample_rate) { 
        _sine.init(sample_rate); 
        _sine.set_freq(2);
        _osc.Init(sample_rate);
        _osc.SetFreq(2);
        _osc.SetAmp(1.f);
        _random.init(sample_rate);
        _random.set_freq(2);
        _random.set_amp(1.f);
    }
    
    void set_speed(const float value) { 
        _sine.set_freq(value); 
        _osc.SetFreq(value);
        _random.set_freq(value);
    }

    void set_glow(const float val) {
        _osc.SetAmp(val);
        _random.set_amp(val);
        _sine.set_amp(val);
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
        switch (_type) {
            case Type::sine: return _sine.process();
            case Type::saw: return _osc.Process();
            case Type::square: return _osc.Process();
            case Type::random: return _random.process();
            case Type::follow: return 0.f;
        }

        return 0;
     }

private:
    
    LUTSinOsc _sine;
    RandomLFO _random;
    daisysp::Oscillator _osc;

    Type _type;
};
};

#endif