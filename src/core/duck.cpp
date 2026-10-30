//


#include "duck.h"
#include "infrasonic.utils.h"

using namespace synthux::audrey;

Duck::Duck():
_state      { State::Idle },
_target_out { 1.f },
_out        { 1.f },
_amnt_norm  { 0.f },
_iterator   { 0 }
{}

void Duck::init(const float sample_rate)
{
    _sample_rate = sample_rate;
    _smooth_kof = 4.6f / (sample_rate * .003f); //3ms to prevent click
    set_time_sec(.5f);
}

inline float unitclamp(const float val)
{
    return std::max(0.f, std::min(val, 1.f));
}

void Duck::set_amnt_norm(const float norm)
{
    auto log_norm = infrasonic::unitclamp(1 + daisysp::fastlog10f(norm) * .5f);
    auto db = infrasonic::map(log_norm, .005f, .998f, -50.f, 0.f);
    _amnt_norm = unitclamp(infrasonic::dbfs2lin(db));
}

void Duck::set_time_sec(const float sec)
{
    auto env_samp = sec * _sample_rate;
    _fall_samp = kFallSec * _sample_rate;
    _fall_mult = 1.f / _fall_samp;
    
    _raise_samp = env_samp - _fall_samp;
    _raise_mult = 1.f / _raise_samp;
}

inline uint32_t fall_iterator_for_out(const float out, const uint32_t fall_samp)
{
    return std::sqrt(unitclamp(1.f - out)) * fall_samp;
}
void Duck::trigger()
{
    switch (_state) {
        case State::Idle:  _state = State::Fall; _iterator = 0; break;
        case State::Raise: _state = State::Fall; _iterator = fall_iterator_for_out(_out, _fall_samp); break;
        case State::Fall:  break;
    }
}

float Duck::process()
{
    switch (_state) {
        case State::Idle: {
            _target_out = 1.f;
        } break;
        case State::Raise: {
            if (_iterator <= _raise_samp) {
                _target_out = _iterator * _raise_mult;
                _target_out *= _target_out;
                _iterator ++;
            }
            else {
                // Raise doesn't automatically go into Fall.
                // It's happening on trigger.
                _state = State::Idle;
                _target_out = 1.f;
                _iterator = 0;
            }
        } break;
        case State::Fall: {
            if (_iterator <= _fall_samp) {
                auto f = _iterator * _fall_mult;
                _target_out = 1.f - f * f;
                _iterator ++;
            }
            else {
                _state = State::Raise;
                _iterator = 0;
            }
        } break;
    }
    
    _out += _smooth_kof * (_target_out - _out);

    return unitclamp(1.f - (1.f - _out) * _amnt_norm);
};
