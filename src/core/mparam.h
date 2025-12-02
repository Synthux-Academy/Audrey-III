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
            switch(type) {
                case Type::LFO:
                    frequency.lfo_amount.set(0.f);
                    body.lfo_amount.set(0.f);
                    lpf.lfo_amount.set(0.f);
                    hpf.lfo_amount.set(0.f);
                    reverb_mix.lfo_amount.set(0.f);
                    reverb_decay.lfo_amount.set(0.f);
                    feedback.lfo_amount.set(0.f);
                    break;
                case Type::ENV_A:
                    frequency.env_a_amount.set(0.f);
                    body.env_a_amount.set(0.f);
                    lpf.env_a_amount.set(0.f);
                    hpf.env_a_amount.set(0.f);
                    reverb_mix.env_a_amount.set(0.f);
                    reverb_decay.env_a_amount.set(0.f);
                    feedback.env_a_amount.set(0.f);
                    break;
                case Type::ENV_B:
                    frequency.env_b_amount.set(0.f);
                    body.env_b_amount.set(0.f);
                    lpf.env_b_amount.set(0.f);
                    hpf.env_b_amount.set(0.f);
                    reverb_mix.env_b_amount.set(0.f);
                    reverb_decay.env_b_amount.set(0.f);
                    feedback.env_b_amount.set(0.f);
                    break;
                default:
                    break;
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