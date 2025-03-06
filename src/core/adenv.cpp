#include "adenv.h"
#include <algorithm>

using namespace spotykach;

ADEnvelope::ADEnvelope():
  _out          { 0.f },
  _t_attack_kof { 0.f },
  _t_decay_kof  { 0.f },
  _t_attack     { 0.f },
  _t_decay      { 0.f },
  _phase        { 0.f }
  {};

void ADEnvelope::set_shape(float shape, const size_t length) {
    if (shape < 0.25) {
        _t_attack = 96;
        _t_decay = static_cast<size_t>(4.f * length * shape);
    }
    else if (shape >= 0.25 && shape <= 0.75) {
        shape = 2.f * shape - 0.5;
        _t_attack = (length * shape);
        _t_decay = (length * (1.f - shape));
    }
    else {
        _t_decay = 96;
        _t_attack = length * (1.f - 4.f * (shape - .75f));
    }
    _t_attack_kof = 1.f / _t_attack;
    _t_decay_kof = 1.f / _t_decay;
    _length = length;
    _decay_phase = _length - _t_decay;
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
    if (!_is_active) {
        _out = 0.f;
        return _out;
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

void ADEnvelope::inverse_phase() { 
    if (_is_active) {
        _phase = _length - _phase;
    }
}

void ADEnvelope::reset() {
    _phase = 0.f;
    _is_active = false;
}
