#pragma once
#include <cmath>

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
    void init(const float sample_rate, const float time_s = 0.001f) {
        init(sample_rate, time_s, time_s);
    }

    // Asymmetric smoothing: independent rise (attack) and fall (decay) times.
    void init(const float sample_rate, const float attack_s, const float decay_s) {
        _sample_rate = sample_rate;
        _attack_kof  = _time_to_kof(attack_s);
        _decay_kof   = _time_to_kof(decay_s);
        _kof         = _rising ? _attack_kof : _decay_kof;
    }

    void set_attack_time(const float attack_s) {
        _attack_kof = _time_to_kof(attack_s);
        if (_rising) _kof = _attack_kof;
    }

    void set_decay_time(const float decay_s) {
        _decay_kof = _time_to_kof(decay_s);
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

    void reset(const float value = 0.0f) {
        _value = value;
        _is_smoothing = false;
    }

private:
    float _time_to_kof(const float time_s) const {
        if (time_s <= 0.f || _sample_rate <= 0.f) return 1.f;
        return 1.0f / (time_s * _sample_rate);
    }

    float _sample_rate = 0.f;
    float _attack_kof;
    float _decay_kof;
    float _kof;
    float _value;
    bool  _rising;
    bool  _is_smoothing;
};

};
