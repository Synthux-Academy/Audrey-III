#include "adenv.h"
#include <algorithm>

using namespace spotykach;

ADEnvelope::ADEnvelope():
  _out { 0.f },
  _t_attack_kof { 0.f },
  _t_decay_kof { 0.f },
  _t_attack { 0 },
  _t_decay { 0 },
  _phase { 0 },
  _stage { Stage::idle }
  {};

void ADEnvelope::set_shape(float shape, const size_t length) {
    if (shape < 0.25) {
        _t_attack = 96;
        _t_decay = static_cast<size_t>(4.f * length * shape);
        _t_sustain = length - _t_decay;
    }
    else if (shape >= 0.25 && shape <= 0.75) {
        shape = 2.f * shape - 0.5;
        _t_attack = (length * shape);
        _t_decay = (length * (1.f - shape));
        _t_sustain = 0;
    }
    else {
        _t_decay = 96;
        _t_attack = length * (1.f - 4.f * (shape - .75f));
        _t_sustain = length - _t_attack;
    }
    _t_attack_kof = 1.f / _t_attack;
    _t_decay_kof = 1.f / _t_decay;
    _length = length;
}

void ADEnvelope::trigger() {
    switch (_stage) {
    case Stage::idle:
        _stage = Stage::attack;
        _phase = 0.f;
        break;

    case Stage::decay:
        _stage = Stage::attack;
        _phase = _ph_attack(_out);
        break;

    default: break;
    }
};

float ADEnvelope::process(const float increment) {
    switch (_stage) {
        case Stage::idle: 
        _out = 0.f;
        break;

        case Stage::attack: 
        _out = _amp_attack(_phase * _t_attack_kof);
        if (_phase >= _t_attack) {
            _stage = Stage::sustain;
            _phase = 0;
        }
        else {
            _phase += increment;
        }
        break;

        case Stage::sustain:
        _out = 1.f;
        if (_phase >= _t_sustain) {
            _stage = Stage::decay;
            _phase = 0;
        }
        else {
            _phase += increment;
        }
        break;   

        case Stage::decay:
        _out = _amp_decay(_phase * _t_decay_kof);
        if (_phase >= _t_decay) {
            _stage = Stage::idle;
            _phase = 0;
        }
        else {
            _phase += increment;
        }
        break;
    }
    return std::clamp(_out, 0.f, 1.f);
};

void ADEnvelope::reset() {
    _stage = Stage::idle;
}
