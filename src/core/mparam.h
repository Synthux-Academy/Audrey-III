#pragma once
#include <daisysp.h>
#include <map>
#include <string>
#include "../ui/mvalue.h"

namespace spotykach
{

    class ParameterManager
    {
    public:
        enum class Type: uint8_t {
            LFO,
            ENV_A,
            ENV_B,
            FOLLOWER
        };

        enum class ParamId: uint8_t {
            Frequency = 0,
            Body,
            Lpf,
            Hpf,
            Dj,
            ReverbMix,
            ReverbDecay,
            ReverbSend,
            Feedback,
            InputLevel,
            FollowerSpeed,
            EnvAShape,
            EnvALength,
            EnvBShape,
            EnvBLength,
            LfoRate,
            Brightness,
            Structure,
            Damping,
            Mult,
            Trigger,
            Divider,
            Count  // Total number of parameters
        };

        ParameterManager() : _lfo(0.f), _env_a(0.f), _env_b(0.f), _follower(0.f), _step(0) {}
        ~ParameterManager() = default;

        struct Parameter
        {
            MValue value;
            MValue lfo_amount;
            MValue env_a_amount;
            MValue env_b_amount;
            MValue follower_amount;
        };

        Parameter frequency;
        Parameter body;
        Parameter lpf;
        Parameter hpf;
        Parameter dj;
        Parameter reverb_mix;
        Parameter reverb_decay;
        Parameter reverb_send;
        Parameter feedback;
        Parameter input_level;
        Parameter follower_speed;
        Parameter env_a_shape;
        Parameter env_a_length;
        Parameter env_b_shape;
        Parameter env_b_length;
        Parameter lfo_rate;
        Parameter brightness;
        Parameter structure;
        Parameter damping;
        Parameter mult;
        Parameter trigger;
        Parameter divider;

        struct StepValues {
            MValue frequency;
            MValue body;
            MValue lpf;
            MValue hpf;
            MValue dj;
            MValue reverb_mix;
            MValue reverb_decay;
            MValue reverb_send;
            MValue feedback;
            MValue input_level;
            MValue follower_speed;
            MValue env_a_shape;
            MValue env_a_length;
            MValue env_b_shape;
            MValue env_b_length;
            MValue lfo_rate;
            MValue brightness;
            MValue structure;
            MValue damping;
            MValue mult;
            MValue trigger;
            MValue divider;
            // ... all 21 parameter values (just the main value, not modulation amounts)
        };
        static constexpr int kStepCount = 4; // number of supported steps
        StepValues _paramsteps[kStepCount];

        // For preset loading later
        void load_preset(/* preset data */)
        {
            
        }

        void save_preset(/* preset data */)
        {
            
        }

        void tick() {
            if(_step < (kStepCount - 1)) {
                _step++;
            } else {
                _step = 0;
            }
        }

        void prepare(float lfo, float env_a, float env_b, float follower)
        {
            _lfo = lfo;
            _env_a = env_a;
            _env_b = env_b;
            _follower = follower;
        }

        int get_step() { return _step; }

        void store_step(int step, Parameter& param, float value) {
            if(step < 0 || step >= kStepCount) return;
            // Determine which parameter is being stored by comparing addresses
            if (&param == &frequency)           _paramsteps[step].frequency.process(value, true);
            else if (&param == &body)           _paramsteps[step].body.process(value, true);
            else if (&param == &lpf)            _paramsteps[step].lpf.process(value, true);
            else if (&param == &hpf)            _paramsteps[step].hpf.process(value, true);
            else if (&param == &dj)             _paramsteps[step].dj.process(value, true);
            else if (&param == &reverb_mix)     _paramsteps[step].reverb_mix.process(value, true);
            else if (&param == &reverb_decay)   _paramsteps[step].reverb_decay.process(value, true);
            else if (&param == &reverb_send)    _paramsteps[step].reverb_send.process(value, true);
            else if (&param == &feedback)       _paramsteps[step].feedback.process(value, true);
            else if (&param == &input_level)    _paramsteps[step].input_level.process(value, true);
            else if (&param == &follower_speed) _paramsteps[step].follower_speed.process(value, true);
            else if (&param == &env_a_shape)    _paramsteps[step].env_a_shape.process(value, true);
            else if (&param == &env_a_length)   _paramsteps[step].env_a_length.process(value, true);
            else if (&param == &env_b_shape)    _paramsteps[step].env_b_shape.process(value, true);
            else if (&param == &env_b_length)   _paramsteps[step].env_b_length.process(value, true);
            else if (&param == &lfo_rate)       _paramsteps[step].lfo_rate.process(value, true);
            else if (&param == &brightness)     _paramsteps[step].brightness.process(value, true);
            else if (&param == &structure)      _paramsteps[step].structure.process(value, true);
            else if (&param == &damping)        _paramsteps[step].damping.process(value, true);
            else if (&param == &mult)           _paramsteps[step].mult.process(value, true);
            else if (&param == &trigger)        _paramsteps[step].trigger.process(value, true);
            else if (&param == &divider)        _paramsteps[step].divider.process(value, true);
        }

        // Convenience overload: use current parameter value
        void store_step(int step, Parameter& param) {
            store_step(step, param, param.value.value());
        }

        MValue& get_step_value(int step, Parameter& param) {
            static MValue dummy;
            if(step < 0 || step >= kStepCount) return dummy;
            // Return the stored value for a specific parameter at a specific step
            if (&param == &frequency)           return _paramsteps[step].frequency;
            else if (&param == &body)           return _paramsteps[step].body;
            else if (&param == &lpf)            return _paramsteps[step].lpf;
            else if (&param == &hpf)            return _paramsteps[step].hpf;
            else if (&param == &dj)             return _paramsteps[step].dj;
            else if (&param == &reverb_mix)     return _paramsteps[step].reverb_mix;
            else if (&param == &reverb_decay)   return _paramsteps[step].reverb_decay;
            else if (&param == &reverb_send)    return _paramsteps[step].reverb_send;
            else if (&param == &feedback)       return _paramsteps[step].feedback;
            else if (&param == &input_level)    return _paramsteps[step].input_level;
            else if (&param == &follower_speed) return _paramsteps[step].follower_speed;
            else if (&param == &env_a_shape)    return _paramsteps[step].env_a_shape;
            else if (&param == &env_a_length)   return _paramsteps[step].env_a_length;
            else if (&param == &env_b_shape)    return _paramsteps[step].env_b_shape;
            else if (&param == &env_b_length)   return _paramsteps[step].env_b_length;
            else if (&param == &lfo_rate)       return _paramsteps[step].lfo_rate;
            else if (&param == &brightness)     return _paramsteps[step].brightness;
            else if (&param == &structure)      return _paramsteps[step].structure;
            else if (&param == &damping)        return _paramsteps[step].damping;
            else if (&param == &mult)           return _paramsteps[step].mult;
            else if (&param == &trigger)        return _paramsteps[step].trigger;
            else return _paramsteps[step].divider; // Default fallback
        }

        float get_modulation(Parameter& param) {
            float val = 0.0f;
            val += (_lfo * param.lfo_amount.value());
            val += (_env_a * param.env_a_amount.value());
            val += (_env_b * param.env_b_amount.value());
            val += (_follower * param.follower_amount.value());
            return val;
        }

        float get_modulated_value(Parameter& param) {
            float stepped_val = get_step_value(_step, param).value();
            float val = param.value.value();
            if(stepped_val != 0.0f) {
                val = stepped_val;
            }
            val += (_lfo * param.lfo_amount.value());
            val += (_env_a * param.env_a_amount.value());
            val += (_env_b * param.env_b_amount.value());
            val += (_follower * param.follower_amount.value());
            return val;
        }

        void clear_step(int step) {
            if(step < 0 || step >= kStepCount) return;
            // Clear all stored values for the specified step
            _paramsteps[step].frequency.set(0.0f);
            _paramsteps[step].body.set(0.0f);
            _paramsteps[step].lpf.set(0.0f);
            _paramsteps[step].hpf.set(0.0f);
            _paramsteps[step].dj.set(0.0f);
            _paramsteps[step].reverb_mix.set(0.0f);
            _paramsteps[step].reverb_decay.set(0.0f);
            _paramsteps[step].reverb_send.set(0.0f);
            _paramsteps[step].feedback.set(0.0f);
            _paramsteps[step].input_level.set(0.0f);
            _paramsteps[step].follower_speed.set(0.0f);
            _paramsteps[step].env_a_shape.set(0.0f);
            _paramsteps[step].env_a_length.set(0.0f);
            _paramsteps[step].env_b_shape.set(0.0f);
            _paramsteps[step].env_b_length.set(0.0f);
            _paramsteps[step].lfo_rate.set(0.0f);
            _paramsteps[step].brightness.set(0.0f);
            _paramsteps[step].structure.set(0.0f);
            _paramsteps[step].damping.set(0.0f);
            _paramsteps[step].mult.set(0.0f);
            _paramsteps[step].trigger.set(0.0f);
            _paramsteps[step].divider.set(0.0f);
        };

        void clear_modulator(Type type) {
            // Array of all parameters
            Parameter* params[] = {
                &frequency, &body, &lpf, &hpf, &dj,
                &reverb_mix, &reverb_decay, &reverb_send, &feedback, &input_level,
                &lfo_rate, &env_a_length, &env_a_shape,
                &env_b_length, &env_b_shape, &follower_speed
            };

            // Clear the appropriate modulation amount for each parameter
            for (auto* param : params) {
                switch(type) {
                    case Type::LFO:   param->lfo_amount.set(0.f); break;
                    case Type::ENV_A: param->env_a_amount.set(0.f); break;
                    case Type::ENV_B: param->env_b_amount.set(0.f); break;
                    case Type::FOLLOWER: param->follower_amount.set(0.f); break;
                }
            }
        }

        void clear_all_modulators() {
            clear_modulator(Type::LFO);
            clear_modulator(Type::ENV_A);
            clear_modulator(Type::ENV_B);
            clear_modulator(Type::FOLLOWER);
        }

    private:
        ParameterManager(const ParameterManager &) = delete;
        ParameterManager &operator=(const ParameterManager &) = delete;

        float _lfo;
        float _env_a;
        float _env_b;
        float _follower;

        int _step;
    };

}