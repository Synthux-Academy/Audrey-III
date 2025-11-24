#include "modulator.h"
#include "config.h"

using namespace spotykach;

void Modulator::init(const float sample_rate)
{
    _lfo.init(sample_rate);
}

void Modulator::set_type(const Type type)
{
    if (type != _type && type == Type::Follow) _follower.reset();
    _type = type;
}

void Modulator::set_lfo_type(const LFO::Type type)
{
    _lfo.set_type(type);
}

void Modulator::set_speed_norm(const float norm_val)
{
    _lfo.set_speed(norm_val * kLFOFreqRange + kLFOFreqMin);
    _follower.set_speed(norm_val); 
}

void Modulator::set_amp_norm(const float norm_val)
{
    _follower.set_amp(norm_val);
    _lfo.set_glow(norm_val);
}

void Modulator::follow(const float in) 
{
    if (_type == Type::Follow) {
        _follower.process(in);
    }
}

void Modulator::process(float& out)
{
    switch (_type) {
        case Type::Follow: out = _follower.value(); break;
        case Type::LFO: out = _lfo.process(); break;
    }

    _out = out;
}
