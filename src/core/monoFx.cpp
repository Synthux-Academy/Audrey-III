#include "fx.h"
#include "../common.h"
#include "daisysp.h"
#include "../../lib/libDaisy/src/dev/sdram.h"
#include "../../lib/DaisySP/DaisySP-LGPL/Source/Effects/reverbsc.h"

using namespace spotykach;
using namespace infrasonic;

void MonoFx::init(const float sample_rate) 
{

    _drive.Init();
    _drive.SetDrive(0.25f); 
    
    _dust.Init();
    _dust.SetDensity(0.0001f);

}

void MonoFx::set_intencity(const float norm)
{
    float t = daisysp::fclamp(norm, 0.0f, 1.0f);
    _intencity = t;
    _soft_saturate_tresh = t;
    _drive.SetDrive(t); 

}
float MonoFx::get_intencity()
{
    return _intencity;
}

void MonoFx::set_mix(const float norm)
{
    _mix = norm;
}

float MonoFx::get_mix()
{
    return _mix;
}


void MonoFx::process(float& inout0, float& inout1)
{
    if (_mix < 0.02f) {
        return;
    }
    
    float left = inout0;

    float wet = _drive.Process(left);
    wet += _dust.Process() * 0.2f;
    wet = daisysp::soft_saturate(wet, _soft_saturate_tresh);
    left = infrasonic::lerp(left, wet, _mix);

    inout0 = left;
    inout1 = left;
}
