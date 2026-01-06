// #include "modulator.h"
// #include "config.h"

// using namespace spotykach;

// void Modulator::init(const float sample_rate, ParameterManager* params, spotykach::Core* core)
// {
//     params_ = params;
//     core_ = core; 
//     _lfo.init(sample_rate);
//     _type = Type::LFO;
//     _lfo.set_glow(1.0f);
//     _follower.set_amp(4.0f);
// }

// void Modulator::set_type(const Type type)
// {
//     if (type != _type && type == Type::Follow) _follower.reset();
//     _type = type;
// }

// void Modulator::set_lfo_type(const LFO::Type type)
// {
//     _lfo.set_type(type);
// }

// void Modulator::set_envelope_shape(Ref which, const float shape) 
// {   
//     if(which == Ref::A) {
//         _envelope[which].set_shape(params_->get_modulated_value(params_->env_a_shape));
//     } else {
//         _envelope[which].set_shape(params_->get_modulated_value(params_->env_b_shape));
//     }
// }

// void Modulator::set_envelope_length(Ref which, const float length) 
// {
//     if(which == Ref::A) {
//         _envelope[which].set_length(params_->get_modulated_value(params_->env_a_length));
//     } else {
//         _envelope[which].set_length(params_->get_modulated_value(params_->env_b_length));
//     }
// }

// void Modulator::set_speed_norm(const float norm_val)
// {
//     float v = params_->get_modulated_value(params_->lfo_rate); 

//     _lfo.set_speed((_tempo * 16) * v);
//     // _lfo.set_speed(mod_norm * kLFOFreqRange + kLFOFreqMin);
// }

// void Modulator::set_follower_speed_norm(const float norm_val)
// {
//     _follower.set_speed(norm_val); 
// }

// void Modulator::follow(const float in) 
// {
//     _follower.process(in);
// }

// void Modulator::process()
// {
//     _out_follower = _follower.value();
//     _out_lfo = _lfo.process();
    
//     for (int i = 0; i < Ref::Count; i++)
//         _out_env[i] = _envelope[i].process(1.0f);

// }
