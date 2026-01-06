// #pragma once

// #include "lfo.h"
// #include "follower.h"
// #include "nocopy.h"
// #include "adenv.h"
// #include "mparam.h"

// namespace spotykach { class Core; }


// namespace spotykach {
// class Modulator {
// public:
//     enum Ref: uint8_t {
//         A,
//         B,
//         Count
//     };
//     enum class Type: uint8_t {
//         Follow,
//         LFO,
//         Envelope
//     };

//     Modulator() = default;
//     ~Modulator() = default;

//     void init(const float sample_rate, ParameterManager* params, spotykach::Core* core);

//     Type type() const { return _type; };
//     void set_type(const Type type);
//     void set_lfo_type(const LFO::Type);

//     void set_speed_norm(const float); //also follower speed
//     void set_follower_speed_norm(const float);

//     void set_envelope_shape(Ref which, const float);
//     void set_envelope_length(Ref which, const float);
//     void envelope_trigger(Ref which) { _envelope[which].trigger(); }
//     void envelope_release(Ref which) { _envelope[which].release(); }
//     void envelope_set_loop(Ref which, bool loop) { _envelope[which].set_loop(loop); }
//     bool envelope_get_loop(Ref which) { return _envelope[which].get_loop(); }

//     void follow(const float);
//     void process();
//     float lfo_value() {
//         return _out_lfo;
//     }
//     float env_value(Ref which) {
//         return _out_env[which];
//     }
//     float follower_value() {
//         return _out_follower;
//     }

//     void tick(float tempo) {
//         _tempo = tempo;
//     }

// private:
//     // NOCOPY(Modulator)
//     ParameterManager* params_ = nullptr;
//     spotykach::Core* core_ = nullptr;

//     LFO         _lfo;
//     Follower    _follower;
//     ADEnvelope  _envelope[Ref::Count];
    
//     Type _type;
//     float _out_lfo;
//     float _out_env[Ref::Count];
//     float _out_follower;
//     float _tempo;
// };

// };