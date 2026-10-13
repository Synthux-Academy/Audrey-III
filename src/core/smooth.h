#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace synthux {

class OnePoleSmoother {
public:
    OnePoleSmoother():
    _attack_kof     { 1.f },
    _decay_kof      { 1.f },
    _kof            { 1.f },
    _value          { 0.f },
    _rising         { true },
    _is_smoothing   { false }
    {}
    ~OnePoleSmoother() = default;

    // Symmetric smoothing: same time constant up and down.
    void init(const float sample_rate, const float time_s = 0.001f, const bool settle = true) {
        init(sample_rate, time_s, time_s);
    }

    // Asymmetric smoothing: independent rise (attack) and fall (decay) times.
    void init(const float sample_rate, const float attack_s, const float decay_s, const bool settle = true) {
        _sample_rate = sample_rate;
        _attack_kof  = _time_to_kof(attack_s, settle);
        _decay_kof   = _time_to_kof(decay_s, settle);
        _kof         = _rising ? _attack_kof : _decay_kof;
    }

    void set_attack_time(const float attack_s, const bool settle = true) {
        _attack_kof = _time_to_kof(attack_s, settle);
        if (_rising) _kof = _attack_kof;
    }

    void set_decay_time(const float decay_s, const bool settle = true) {
        _decay_kof = _time_to_kof(decay_s, settle);
        if (!_rising) _kof = _decay_kof;
    }

    float process(const float target_value) {
        auto diff = target_value - _value;
        if (!_is_smoothing && std::abs(diff) < .002f) return _value;

        // Swap the working coefficient only when the travel direction flips,
        // so the per-sample path stays a single multiply-add.
        const bool rising = diff > 0.f;
        if (rising != _rising) {
            _rising = rising;
            _kof = rising ? _attack_kof : _decay_kof;
        }

        _is_smoothing = true;
        _value += _kof * diff;

        if (std::abs(target_value - _value) < .002f) {
            _value = target_value;
            _is_smoothing = false;
        }

        return _value;
    }

    bool is_smoothing() const { return _is_smoothing; }

    void reset(const float value = 0.0f) {
        _value = value;
        _is_smoothing = false;
    }

private:
    float _time_to_kof(const float time_s, const bool settle) const {
        auto t = 1.f;
        if (time_s > 0.f && _sample_rate > 0.f) {
            t = 1.0f / (time_s * _sample_rate);
        }
        return settle ? t * 4.6f : t;
    }

    float _sample_rate = 0.f;
    float _attack_kof;
    float _decay_kof;
    float _kof;
    float _value;
    bool  _rising;
    bool  _is_smoothing;
};

// Ramps to each new target in a straight line over a set time, so the change
// is as fast at the start as at the end (a one-pole jumps off quickest).
// A target that changes mid-ramp starts a new ramp from where it is.
class LinearSmoother {
public:
    LinearSmoother() = default;
    ~LinearSmoother() = default;

    void init(const float sample_rate, const float time_s = 0.001f) {
        _sample_rate = sample_rate;
        set_time(time_s);
    }

    // Applies from the next new target on
    void set_time(const float time_s) {
        _steps = std::max<uint32_t>(1, static_cast<uint32_t>(time_s * _sample_rate));
    }

    float process(const float target_value) {
        if (target_value != _target) {
            _target    = target_value;
            _remaining = _steps;
            _step      = (_target - _value) / _steps;
        }
        if (_remaining > 0) {
            _value = --_remaining > 0 ? _value + _step : _target;
        }
        return _value;
    }

    bool is_smoothing() const { return _remaining > 0; }

    void reset(const float value = 0.0f) {
        _value     = value;
        _target    = value;
        _remaining = 0;
    }

private:
    float    _sample_rate = 0.f;
    uint32_t _steps       = 1;
    uint32_t _remaining   = 0;
    float    _step        = 0.f;
    float    _value       = 0.f;
    float    _target      = 0.f;
};

};
