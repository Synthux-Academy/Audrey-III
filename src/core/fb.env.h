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

    // norm: the voice's feedback. Up to kCurveFrom the curve holds and falls late
    // (kCurveMin); above, it steepens on a square up to kCurveMax at 1, so low and
    // mid feedbacks, with little loop gain to ring through it, stay convex
    void set_release_curve(const float norm)
    {
        const auto t = std::clamp((norm - kCurveFrom) / (1.f - kCurveFrom), 0.f, 1.f);
        _release_curve_kof = kCurveMin + (kCurveMax - kCurveMin) * t * t;
    }

    // release_start: the release phase (0..1 of the release time) a gate off starts
    // from; 0 is the whole release, 1 skips it
    float process(const bool gate, const float release_start = 0.f)
    {
        auto out_tg = 0.f;
        switch (_state) {
            case State::idle: {
                if (gate) _state = State::attack;
            } break;
            case State::attack: {
                if (!gate) {
                    _state = State::release;
                    _release_iterator = static_cast<uint32_t>(std::clamp(release_start, 0.f, 1.f) / _release_kof);
                }
                else {
                    out_tg = 1.f;
                    if (!_smooth.is_smoothing()) _state = State::hold;
                } 
            } break;
            case State::hold: {
                if (!gate) {
                    _state = State::release;
                    _release_iterator = static_cast<uint32_t>(std::clamp(release_start, 0.f, 1.f) / _release_kof);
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
        // The smoother stops within its dead band of the target, short of 0: snap
        // to 0 once idle so is_active() can go false
        if (_state == State::idle && _out < kIdleSnap) {
            _smooth.reset(0.f);
            _out = 0.f;
        }
        return _out;
    }

    void set_release_sec(const float sec)
    {
        _release_kof = 1.f / (std::max(sec, 0.01f) * _sample_rate);
    }

private:
    static constexpr auto kReleaseSettleThres = .998f;
    static constexpr auto kCurveFrom = .25f;
    static constexpr auto kCurveMin  = -.95f; // above -1: at -1 the curve never falls
    static constexpr auto kCurveMax  = 49.9f;
    // Above the smoother's .002 dead band, far below hearing on the string's input
    static constexpr auto kIdleSnap = .005f;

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
