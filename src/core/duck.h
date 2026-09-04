//
//  ducker.h
//  Duck
//
// Produces fall/rize of parabolic shape.

#pragma once

#include <stdint.h>

namespace synthux::audrey {

class Duck {
public:
    Duck();
    ~Duck() = default;
    
    void init(const float sample_rate);
    
    void set_time_sec(const float);
    void set_amnt_norm(const float);
    
    void trigger();

    float process();
    
private:
    enum class State: uint8_t {
        Idle,
        Raise,
        Fall
    };
    
    static constexpr auto kFallSec = .01f; //10ms
    
    float _sample_rate;
    
    State _state;
    
    float _raise_samp;
    float _raise_mult;
    
    float _fall_samp;
    float _fall_mult;
    
    
    float _smooth_kof;
    float _target_out;
    float _out;
    float _amnt_norm;
    
    uint32_t _iterator;
};

};
