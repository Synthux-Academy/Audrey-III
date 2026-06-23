#pragma once

#include "ui/mvalue.h"
#include "nocopy.h"

namespace synthux {
namespace audrey {

class ParameterManager {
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

private:
    NOCOPY(ParameterManager)
};

};
};