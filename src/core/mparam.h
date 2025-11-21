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
        ParameterManager() = default;
        ~ParameterManager() = default;

        struct Parameter
        {
            MValue value;
            MValue lfo1_amount;
            MValue lfo2_amount;
            MValue env1_amount;
            MValue env2_amount;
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

    private:
        ParameterManager(const ParameterManager &) = delete;
        ParameterManager &operator=(const ParameterManager &) = delete;
    };

}