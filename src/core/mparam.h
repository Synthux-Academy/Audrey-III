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

        ParameterManager(){}
        ~ParameterManager() = default;
        
        //FEEDBACK//
        MValue frequency;
        MValue feedback;
        MValue body;
        MValue lpf;
        MValue hpf;
        
        //REVERB//
        MValue reverb_decay;
        MValue reverb_send;

        //DELAY//
        MValue delay_reps;
        MValue delay_send;
        MValue delay_speed;

        //MOD//
        MValue animate;
        MValue pump_depth;
        MValue pump_decay;
        
        //I/O//
        MValue input_level;
        MValue dj;
        MValue output_level;



        MValue mult;
        MValue trigger;
        MValue divider;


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