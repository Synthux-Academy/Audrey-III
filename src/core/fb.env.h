#pragma once

#include <stdint.h>
#include "smooth.h"

namespace synthux::audrey {
class FeedbackEnvelope {
public:
    FeedbackEnvelope() = default;
    ~FeedbackEnvelope() = default;

    void init(const float sample_rate, const float attack_sec = .004f)
    {
        _sample_rate = sample_rate;
        _smooth.init(sample_rate, attack_sec);
        set_release_sec(.01f);
    }

    float out() const { return _out; }
    // Not idle yet, or still settling to 0
    bool is_active() const { return _state != State::idle || _out > 0.f; }

    void set_release_curve(const float norm)
    {
        _release_curve_kof = 67.697f * (std::max(norm, .25f) - .25f) - .9f; //50.9 * turn - 0.9
    }

    float process(const bool gate)
    {
        auto out_tg = 0.f;
        switch (_state) {
            case State::idle: {
                if (gate) _state = State::attack;
            } break;
            case State::attack: {
                if (!gate) {
                    _state = State::release;
                    _release_iterator = 0;
                }
                else {
                    out_tg = 1.f;
                    if (!_smooth.is_smoothing()) _state = State::hold;
                } 
            } break;
            case State::hold: {
                if (!gate) {
                    _state = State::release;
                    _release_iterator = 0;
                }
                out_tg = 1.f;
            } break;
            case State::release: {
                if (gate) {
                    _state = State::attack;
                }
                auto x = _release_iterator * _release_kof;
                if (x <= kReleaseSettleThres) {
                    _release_iterator ++;
                    out_tg = (1.f - x) / (1.f + _release_curve_kof * x);
                }
                else {
                    _state = State::idle;
                }
            } break;
        }
        _out = std::clamp(_smooth.process(out_tg), 0.f, 1.f);
        return _out;
    }

    void set_release_sec(const float sec)
    {
        _release_kof = 1.f / (std::max(sec, 0.01f) * _sample_rate);
    }

private:
    static constexpr auto kReleaseSettleThres = .998f;

    enum class State: uint8_t 
    {
        idle,
        attack,
        hold,
        release
    } _state;

    OnePoleSmoother _smooth;

    float _sample_rate;
    
    float _smooth_kof;
    float _release_kof;

    float _release_curve_kof;

    float _out;

    uint32_t _release_iterator;
};
    
};
