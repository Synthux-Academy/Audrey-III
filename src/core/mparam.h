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
            ENV_B
        };
        ParameterManager() = default;
        ~ParameterManager() = default;

        struct Parameter
        {
            MValue value;
            MValue lfo_amount;
            MValue env_a_amount;
            MValue env_b_amount;
        };

        Parameter frequency;
        Parameter body;
        Parameter lpf;
        Parameter hpf;
        Parameter reverb_mix;
        Parameter reverb_decay;
        Parameter feedback;
        Parameter env_a_shape;
        Parameter env_a_length;
        Parameter env_b_shape;
        Parameter env_b_length;
        Parameter lfo_rate;

        // Helper to initialize all from saved values
        void init_from_engine(float freq, float freq_mod)
        {
            frequency.value.set(freq);
            // frequency.mod1_amount.set(freq_mod);
        }

        // For preset loading later
        void load_preset(/* preset data */)
        {
            // TODO: load all values from preset
        }

        void save_preset(/* preset data */)
        {
            // TODO: save all values to preset
        }

        float get_modulated_value(Parameter& param, float lfo, float env_a, float env_b) {
            float val = 0.0f;
            val += (lfo * param.lfo_amount.value());
            val += (env_a * param.env_a_amount.value());
            val += (env_b * param.env_b_amount.value());
            return val;
        }

        void clear_modulator(Type type) {
            // Array of all parameters
            Parameter* params[] = {
                &frequency, &body, &lpf, &hpf, 
                &reverb_mix, &reverb_decay, &feedback,
                &lfo_rate, &env_a_length, &env_a_shape,
                &env_b_length, &env_b_shape
            };

            // Clear the appropriate modulation amount for each parameter
            for (auto* param : params) {
                switch(type) {
                    case Type::LFO:   param->lfo_amount.set(0.f); break;
                    case Type::ENV_A: param->env_a_amount.set(0.f); break;
                    case Type::ENV_B: param->env_b_amount.set(0.f); break;
                }
            }
        }

        void clear_all_modulators() {
            clear_modulator(Type::LFO);
            clear_modulator(Type::ENV_A);
            clear_modulator(Type::ENV_B);
        }

    private:
        ParameterManager(const ParameterManager &) = delete;
        ParameterManager &operator=(const ParameterManager &) = delete;
    };

}