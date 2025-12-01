#pragma once

#include "lfo.h"
#include "follower.h"
#include "nocopy.h"
#include "adenv.h"

namespace spotykach {

class Modulator {
public:
    enum Ref: uint8_t {
        A,
        B,
        Count
    };
    enum class Type: uint8_t {
        Follow,
        LFO,
        Envelope
    };

    Modulator() = default;
    ~Modulator() = default;

    void init(const float sample_rate);

    Type type() const { return _type; };
    void set_type(const Type type);
    void set_lfo_type(const LFO::Type);

    void set_speed_norm(const float); //also follower speed

    void set_envelope_shape(const float);
    void set_envelope_length(const float);
    void envelope_trigger() { _envelope.trigger(); }
    void envelope_release() { _envelope.release(); }

    void follow(const float);
    void process();
    float lfo_value() {
        return _out_lfo;
    }
    float env_value() {
        return _out_env;
    }
    float follower_value() {
        return _out_follower;
    }

private:
    NOCOPY(Modulator)

    LFO         _lfo;
    Follower    _follower;
    ADEnvelope  _envelope;
    
    Type _type;
    float _out_lfo;
    float _out_env;
    float _out_follower;

};

};