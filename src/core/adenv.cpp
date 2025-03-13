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
  _phase        { 0.f }
  {};

void ADEnvelope::set_shape(float shape, const size_t length) {
    _target_shape = shape;
    _target_length = length;
}

void ADEnvelope::_make_shape() {
    if (_shape < 0.25) {
        _t_attack = 96;
        _t_decay = 4.f * _length * _shape;
    }
    else if (_shape >= 0.25 && _shape <= 0.75) {
        auto shape = 2.f * _shape - 0.5;
        _t_attack = _length * shape;
        _t_decay = _length * (1.f - shape);
    }
    else {
        _t_decay = 96;
        _t_attack = _length * (1.f - 4.f * (_shape - .75f));
    }
    _decay_phase = _length - _t_decay;
    _t_attack_kof = 1.f / _t_attack;
    _t_decay_kof = 1.f / _t_decay;
}

void ADEnvelope::trigger() {
    if (_phase > _decay_phase) {
        _phase = _ph_attack(_out);
    }
    else {
        _phase = 0.f;
    }
    _is_active = true;
};

float ADEnvelope::process(const float increment) {
    //TODO Check for optimisation
    _shape += (_target_shape - _shape) * 0.001041666667f; //20ms
    _length += (_target_length - _length) * 0.001041666667f; //20ms
    _make_shape();

    if (!_is_active) {
        _out = 0.f;
        return _out;
    }
    else if (_shape <= 0.001f) {    
        return 1.f;
    }
    else if (_phase <= _t_attack) {
        _out = _amp_attack(_phase * _t_attack_kof);
    }
    else if (_phase > _t_attack && _phase <= _decay_phase) {
        _out = 1.f;
    }
    else if (_phase > _decay_phase && _phase < _length) {
        _out = _amp_decay((_phase - _decay_phase) * _t_decay_kof);
    }
    else if (_phase >= _length) {
        _out = 0.f;
        _is_active = false;
    }

    _phase += increment;

    return std::clamp(_out, 0.f, 1.f);
};

void ADEnvelope::reset() {
    _phase = 0.f;
    _is_active = false;
}
