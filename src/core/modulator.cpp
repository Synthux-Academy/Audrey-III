#include "modulator.h"
#include "config.h"

using namespace spotykach;

void Modulator::init(const float sample_rate)
{
    _lfo.init(sample_rate);
    _type = Type::LFO;
    _lfo.set_glow(1.0f);
    _follower.set_amp(1.0f);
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

void Modulator::set_envelope_shape(const float shape) 
{
    _envelope.set_shape(shape);
}

void Modulator::set_envelope_length(const float length) 
{
    _envelope.set_length(length);
}

void Modulator::set_speed_norm(const float norm_val)
{
    _lfo.set_speed(norm_val * kLFOFreqRange + kLFOFreqMin);
    _follower.set_speed(norm_val); 
}

void Modulator::follow(const float in) 
{
    if (_type == Type::Follow) {
        _follower.process(in);
    }
}

void Modulator::process()
{
    _out_follower = _follower.value();
    _out_lfo = _lfo.process();
    _out_env = _envelope.process(1.0f);

}
