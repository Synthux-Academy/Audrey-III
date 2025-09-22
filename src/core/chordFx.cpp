#include "fx.h"
#include "../common.h"
#include <daisysp.h>
#include <daisy_seed.h>

using namespace spotykach;
using namespace infrasonic;

void ChordFx::init(const float sample_rate) 
{

    _drive.Init();
    _drive.SetDrive(0.25f); 

    _res.Init(0.0f, 24, sample_rate);
}

void ChordFx::set_intensity(const float norm)
{
    float t = daisysp::fclamp(norm, 0.0f, 1.0f);
    _intensity = t;
    _drive.SetDrive(t); 
    _res.SetDamping(daisysp::fclamp(norm, 0.3f, 1.0f));
    _res.SetStructure(1.0 - t);

}
float ChordFx::get_intensity()
{
    return _intensity;
}

void ChordFx::set_mix(const float norm)
{
    float t = daisysp::fclamp(norm, 0.0f, 1.0f);
    _mix = t;
}

float ChordFx::get_mix()
{
    return _mix;
}


void ChordFx::process(float& inout0, float& inout1)
{
    if (_mix < 0.02f) {
        return;
    }
    float left = inout0;
    float right = inout1;

    float wetL = _drive.Process(left);
    float wetR = _drive.Process(right);

    wetL = infrasonic::lerp(wetL, _res.Process(wetL), 0.3f);
    wetR = infrasonic::lerp(wetR, _res.Process(wetR), 0.3f);


    inout0 = infrasonic::lerp(left, wetL, _mix*0.25f);
    inout1 = infrasonic::lerp(right, wetR, _mix*0.25f);
}
