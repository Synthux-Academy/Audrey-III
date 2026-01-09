#include "adenv.h"
#include <algorithm>
#include <cmath>

using namespace spotykach;

ADEnvelope::ADEnvelope():  
  _length(0.f),
  _shape(0.f),
  _state(State::Idle),
  _out(0.f),
  _target_out(0.f),
  _t_attack_kof(0.f),
  _t_decay_kof(0.f),
  _t_attack(0.1f),
  _t_decay(48000.f),
  _smooth_shape(false)
{
   set_decay(0.5f);
}

void ADEnvelope::set_decay(float norm) {
    norm = std::clamp(norm, 0.f, 1.f);
    const float min_s = 0.005f;
    const float max_s = 10.0f;
    const float sample_rate = 48000.f;
    _t_attack = 0.02f * sample_rate;
    float seconds = min_s * powf(max_s/min_s, norm);
    float new_decay = seconds * sample_rate;

    if (std::abs(new_decay - _t_decay) > 1.0f) {
        _t_decay = new_decay;
        _t_attack_kof = 1.f / _t_attack;
        _t_decay_kof = 1.f / _t_decay;
        _smooth_shape = true;
    }
}

// void ADEnvelope::set_length(float norm) {
//     norm = std::clamp(norm, 0.f, 1.f);
//     const float min_s = 0.05f;
//     const float max_s = 60.0f;
//     const float sample_rate = 48000.f;
//     float seconds = min_s * powf(max_s - min_s, norm);
//     float new_len = seconds * sample_rate;

//     if (std::abs(new_len - _length) > 1.0f) {
//         _length = new_len;
//         _make_shape();
//         _smooth_shape = true;
//     }
// }

// void ADEnvelope::set_shape(float shape) { 
//     if (std::abs(shape - _shape) > 0.02) {
//         if (shape < 0.02) shape = 0.f;
//         if (shape > 0.98) shape = 1.f;
//         _shape = shape;
//         _make_shape();
//         _smooth_shape = true;
//     }
// }

void ADEnvelope::set_loop(bool loop) {
    _loop = loop;
}

// void ADEnvelope::_make_shape() {
//     if (_shape < 0.33) {
//         _t_attack = 0.f;
//         _t_decay = 3.f * _length * _shape;
//     }
//     else if (_shape >= 0.33 && _shape < 0.66) {
//         auto shape = 1.5f * (_shape - 0.33f);
//         _t_attack = _length * shape;
//         _t_decay = _length * (1.f - shape);
//     } else if (_shape >= 0.66 && _shape < 0.99f) {
//          auto shape = 1.5f * (_shape - 0.66f);
//          _t_attack = _length * (0.5 + shape);
//          _t_decay = _length * (0.5f - shape);
//     }
//     else {
//         _t_decay = 0.f;
//         _t_attack = _length;
//     }
//     _t_attack_kof = 1.f / _t_attack;
//     _t_decay_kof = 1.f / _t_decay;
// }

void ADEnvelope::trigger() {
    if (_state != State::Decay){
        _state = State::Attack;
        _phase = 0.f;
        _smooth_shape = false;
    } else {
        _state = State::Retrigger;
        _phase = 0.f;
        _release_start = _out;
        _smooth_shape = false;
    }
}

void ADEnvelope::release() {
    if (_state != State::Idle) {
        _state = State::Decay;
        _phase = 0.f;
        if (!_loop){
        _release_start = _out;
        }
    }
}

float ADEnvelope::process(const float increment) {

    if (_state == State::Idle) {
        _out = 0.f;
        _target_out = 0.f;
    } else if (_state == State::Attack) {
        if (_t_attack > 0.f && _phase < _t_attack) {
            _target_out = _s_curve(_phase * _t_attack_kof);
            _phase += increment;
        } else {
            _target_out = 1.f;
            _state = State::Decay;
            _phase = 0.f;
            _release_start = 1.f;
        }
    } else if (_state == State::Decay) {
        if (_t_decay > 0.f && _phase < _t_decay) {
            _target_out = _release_start * (1.f - _s_curve(_phase * _t_decay_kof));
            _phase += increment;
        } else {
            _target_out = 0.f;
            _state = State::Idle;
        }   
    } else if (_state == State::Retrigger) {
        if (_t_attack > 0.f && _phase < _t_attack) {
            _target_out = _release_start * (1.f - _s_curve(_phase * _t_attack_kof));
            _phase += increment;
        } else {
            _target_out = 0.f;
            _state = State::Attack;
            _phase = 0.f;
        }

    }

    if (_smooth_shape && std::abs(_target_out - _out) > 0.02f) {
        _out += (_target_out - _out) * 0.005208333333f; //4ms //0.002083333333f; //10ms
    } else {
        _out = _target_out;
        _smooth_shape = false;
    }

    return std::clamp(_out, 0.f, 1.f);
}

void ADEnvelope::reset() {
    _phase = 0.f;
    _out = 0.f;
    _target_out = 0.f;
    _state = State::Idle;
}