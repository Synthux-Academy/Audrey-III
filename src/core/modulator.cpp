#include "modulator.h"
#include "config.h"

using namespace spotykach;

void Modulator::init(const float sample_rate, ParameterManager* params, spotykach::Core* core)
{
    params_ = params;
    core_ = core; 
    _lfo.init(sample_rate);
    _type = Type::LFO;
    _lfo.set_glow(1.0f);
    _follower.set_amp(4.0f);
}

float Modulator::_calc_modulated_params(auto& param) {
  float val = 0.0f;
  val += (_out_lfo * param.lfo_amount.value());
  val += (_out_env[Modulator::Ref::A] * param.env_a_amount.value());
  val += (_out_env[Modulator::Ref::B] * param.env_b_amount.value());
  val += (_out_follower * param.follower_amount.value());
  
  // TODO make this nicer
  // TODO add envs
  return val;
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

void Modulator::set_envelope_shape(Ref which, const float shape) 
{
    float mod_norm = params_->env_b_shape.value.value() + _calc_modulated_params(params_->env_b_shape);
    
    if(which >= Ref::A) {
        float mod_norm = params_->env_a_shape.value.value() + _calc_modulated_params(params_->env_a_shape);
    }
    _envelope[which].set_shape(mod_norm);
}

void Modulator::set_envelope_length(Ref which, const float length) 
{
    float mod_norm = params_->env_b_length.value.value() + _calc_modulated_params(params_->env_b_length);

    if(which >= Ref::A) {
        float mod_norm = params_->env_a_length.value.value() + _calc_modulated_params(params_->env_a_length);
    }
    _envelope[which].set_length(mod_norm);
}

void Modulator::set_speed_norm(const float norm_val)
{
    float mod_norm = params_->lfo_rate.value.value() + _calc_modulated_params(params_->lfo_rate);

    _lfo.set_speed(mod_norm * kLFOFreqRange + kLFOFreqMin);
}

void Modulator::set_follower_speed_norm(const float norm_val)
{
    _follower.set_speed(norm_val); 
}

void Modulator::follow(const float in) 
{
        _follower.process(in);
}

void Modulator::process()
{
    _out_follower = _follower.value();
    _out_lfo = _lfo.process();
    for (int i = 0; i < Ref::Count; i++)
        _out_env[i] = _envelope[i].process(1.0f);

}
