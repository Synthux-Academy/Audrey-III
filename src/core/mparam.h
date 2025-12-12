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

            MValue& step_val = get_step_value(step, param);

            // if the stored step value is zero (empty), we can directly set it to the current knob position;
            if(step_val.value() == 0.0f ) {
                step_val.set(value);
            } else {
                step_val.process(value, true);
            }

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
            val += get_modulation(param);
            return val;
        }

        void clear_step(int step) {
            if(step < 0 || step >= kStepCount) return;
            // Clear all stored values for the specified step

            Parameter* params[] = {
                &frequency, &body, &lpf, &hpf, &dj, &reverb_mix, 
                &reverb_decay, &reverb_send, &feedback, &input_level, 
                &follower_speed, &env_a_shape, &env_a_length, &env_b_shape,
                 &env_b_length, &lfo_rate, &brightness, &structure, &damping, 
                 &mult, &trigger, &divider,     
            };

            for (auto* param : params) {
                get_step_value(step, *param).set(0.0f);
            }
        };

        void clear_modulator(Type type) {
            // Array of all parameters
            Parameter* params[] = {
                &frequency, &body, &lpf, &hpf, &dj, &reverb_mix, 
                &reverb_decay, &reverb_send, &feedback, &input_level, 
                &follower_speed, &env_a_shape, &env_a_length, &env_b_shape,
                 &env_b_length, &lfo_rate, &brightness, &structure, &damping, 
                 &mult, &trigger, &divider,     
            };

            // Clear the appropriate modulation amount for each parameter
            for (auto* param : params) {
                switch(type) {
                    case Type::LFO:   param->lfo_amount.set(0.0f); break;
                    case Type::ENV_A: param->env_a_amount.set(0.0f); break;
                    case Type::ENV_B: param->env_b_amount.set(0.0f); break;
                    case Type::FOLLOWER: param->follower_amount.set(0.0f); break;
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