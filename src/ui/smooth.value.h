#pragma once

#include <functional>

namespace synthux {

class SmoothValue {
public:
    SmoothValue(): 
    _kof            { 1.f }, 
    _value          { 0.f },
    _target         { 0.f },
    _is_smoothing   { false }
    {}
    ~SmoothValue() = default;

    void init(const float sample_rate, std::function<void(float)> handler, const float time_s = 0.05f) {
        _value_handler = handler;
        if (time_s <= 0.f || sample_rate <= 0.0f) {
            _kof = 1.f;
        } 
        else {
            _kof = 1.0f / (time_s * sample_rate);
        }
    }

    void set(const float target, const bool immediate = false)
    {
        if (immediate) {
            _value = _target;
        }
        else {
            _target = target;
        }
    } 

    void process() {
        auto diff = _target - _value;
        if (!_is_smoothing && std::abs(diff) < kEps) {
            if (_value_handler) _value_handler(_value);
        }
        
        _is_smoothing = true;
        _value += _kof * diff;
        
        if (std::abs(_target - _value) < kEps) {
            _value = _target;
            _is_smoothing = false;
        }
        
        if (_value_handler) _value_handler(_value);
    }

    float value() const 
    {
        return _value;
    }

    void reset(const float value = 0.0f) {
        _value = value;
        _is_smoothing = false;
    }

private:
    static constexpr auto kEps = .002f;

    std::function<void(float)> _value_handler;

    float   _kof;
    float   _value;
    float   _target;
    bool    _is_smoothing;
};

};
