#include "adenv.h"
#include <algorithm>

using namespace spotykach;

ADEnvelope::ADEnvelope():
  _out          { 0.f },
  _shape        { 0.f },
  _t_attack_kof { 0.f },
  _t_decay_kof  { 0.f },
  _t_attack     { 0.f },
  _t_decay      { 0.f },
  _phase        { 0.f },
  _smooth_shape { false }
  {};

void ADEnvelope::set_length(const size_t value) { 
    if (value != _length) {
        _length = (value +0.05) * 48000;
        _make_shape();
        _smooth_shape = true;
    }
}

void ADEnvelope::set_shape(float shape) { 
    if (std::abs(shape - _shape) > 0.02) {
        if (shape < 0.02) shape = 0.f;
        if (shape > 0.98) shape = 1.f;
        _shape = shape;
        _make_shape();
        _smooth_shape = true;
    }
}

void ADEnvelope::_make_shape() {
    if (_shape < 0.33) {
        _t_attack = 0;
        _t_decay = 4.f * _length * _shape;
    }
    else if (_shape >= 0.33 && _shape < 0.99) {
        auto shape = 2.f * _shape - 0.5;
        _t_attack = _length * shape;
        _t_decay = _length * (1.f - shape);
    }
    else {
        _t_decay = 0;
        _t_attack = _length * (1.f - 4.f * (_shape - .75f));
    }
    _decay_phase = _length - _t_decay;
    _t_attack_kof = 1.f / _t_attack;
    _t_decay_kof = 1.f / _t_decay;
}

void ADEnvelope::reverse() {
    _phase = std::max(_length - _phase, 0.f);
}

void ADEnvelope::trigger() {
    _phase = 0.f;
    _state = State::Attack;
    _smooth_shape = false;
}

void ADEnvelope::release() {
    if(_state == State::Attack || _state == State::Decay) {
        _state = State::Decay;
        _phase = 0.f;
    }
}

float ADEnvelope::process(const float increment) {
    switch(_state) {
        case State::Idle:
            _out = 0.f;
            break;

        case State::Attack:
            if(_phase < _t_attack) {
                _target_out = _amp_attack(_phase * _t_attack_kof);
            } else {
                _target_out = 1.f;
            }
            _phase += increment;
            break;

        case State::Decay:
            if(_phase < _t_decay) {
                _target_out = _amp_decay(_phase * _t_decay_kof);
                _phase += increment;
            } else {
                _state = State::Idle;
                _target_out = 0.f;
            }
            break;
    }

    _phase += increment;

    if (_smooth_shape && std::abs(_target_out - _out) > 0.02) {
        _out += (_target_out - _out) * 0.005208333333f; //4ms //0.002083333333f; //10ms
    }
    else {
        _out = _target_out;
        _smooth_shape = false;
    }

    return std::clamp(_out, 0.f, 1.f);
};

void ADEnvelope::reset() {
    _phase = 0.f;
}
