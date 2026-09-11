#pragma once

#include <stdint.h>
#include "smooth.h"

namespace synthux::audrey {
class FeedbackEnvelope {
public:
    FeedbackEnvelope() = default;
    ~FeedbackEnvelope() = default;

    void init(const float sample_rate)
    {
        _sample_rate = sample_rate;
        _smooth.init(sample_rate, .004f); // 4ms smoothing
        set_release_sec(.01f);
    }

    float out() const { return _out; }

    float process(const bool gate)
    {
        auto out = 0.f;
        switch (_state) {
            case State::idle: {
                if (gate) _state = State::attack;
            } break;
            case State::attack: {
                if (!gate) _state = State::release;
                else {
                    out = _smooth.process(1.f);
                    if (!_smooth.is_smoothing()) _state = State::hold;
                } 
            } break;
            case State::hold: {
                if (!gate) {
                    _state = State::release;
                    _release_iterator = 0;
                }
                out = 1.f;
            } break;
            case State::release: {
                auto out_tg = 0.f;
                auto x1 = _release_iterator * _release_kof;
                if (x1 < kReleaseSettleThres) {
                    _release_iterator ++;
                    auto x2 = x1 * x1;
                    out_tg = (1.f - x1) / (4.f * x2 + 1);
                    // out_tg = 1 - x1;
                }
                out = _smooth.process(out_tg);
                if (out < .001f) _state = State::idle;
            } break;
        }
        _out = std::clamp(out, 0.f, 1.f);
        return _out;
    }

    void set_release_sec(const float sec)
    {
        _release_kof = .8f / (std::max(sec, 0.01f) * _sample_rate);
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

    float _out;

    uint32_t _release_iterator;
};
    
};
