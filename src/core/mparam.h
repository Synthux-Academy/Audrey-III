#pragma once
#include <daisysp.h>
#include <map>
#include <string>
#include "../ui/mvalue.h"

namespace audrey
{

    class ParameterManager
    {
    public:

        ParameterManager(){}
        ~ParameterManager() = default;
        
        //FEEDBACK//
        synthux::MValue frequency;
        synthux::MValue feedback;
        synthux::MValue body;
        synthux::MValue lpf;
        synthux::MValue hpf;
        
        //REVERB//
        synthux::MValue reverb_decay;
        synthux::MValue reverb_send;

        //DELAY//
        synthux::MValue delay_reps;
        synthux::MValue delay_send;
        synthux::MValue delay_speed;

        //MOD//
        synthux::MValue animate;
        synthux::MValue pump_depth;
        synthux::MValue pump_decay;
        
        //I/O//
        synthux::MValue input_level;
        synthux::MValue dj;
        synthux::MValue output_level;

        synthux::MValue mult;
        synthux::MValue trigger;
        synthux::MValue divider;


        // For preset loading later
        void load_preset(/* preset data */)
        {
            
        }

        void save_preset(/* preset data */)
        {
            
        }

        // void tick() {
        //     if(_step < (kStepCount - 1)) {
        //         _step++;
        //     } else {
        //         _step = 0;
        //     }
        // }

        // void prepare(float lfo, float env_a, float env_b, float follower)
        // {
        //     _lfo = lfo;
        //     _env_a = env_a;
        //     _env_b = env_b;
        //     _follower = follower;
        // }

    private:
        ParameterManager(const ParameterManager &) = delete;
        ParameterManager &operator=(const ParameterManager &) = delete;
    };

}