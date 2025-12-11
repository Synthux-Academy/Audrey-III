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
        ParameterManager() = default;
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

        void prepare(float lfo, float env_a, float env_b, float follower)
        {
            _lfo = lfo;
            _env_a = env_a;
            _env_b = env_b;
            _follower = follower;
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
            float val = param.value.value();;
            val += (_lfo * param.lfo_amount.value());
            val += (_env_a * param.env_a_amount.value());
            val += (_env_b * param.env_b_amount.value());
            val += (_follower * param.follower_amount.value());
            return val;
        }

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
    };

}