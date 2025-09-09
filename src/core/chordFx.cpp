#include "fx.h"
#include "../common.h"
#include "daisysp.h"
#include "../../lib/libDaisy/src/dev/sdram.h"
#include "../../lib/DaisySP/DaisySP-LGPL/Source/Effects/reverbsc.h"

using namespace spotykach;
using namespace infrasonic;

void ChordFx::init(const float sample_rate) 
{

    _drive.Init();
    _drive.SetDrive(0.25f); 

    _res.Init(0.0, 10, sample_rate);
}

void ChordFx::set_intencity(const float norm)
{
    float t = daisysp::fclamp(norm, 0.0f, 1.0f);
    _intencity = t;
    _drive.SetDrive(t); 
    _res.SetDamping(daisysp::fclamp(norm, 0.3f, 1.0f));
    _res.SetStructure(1.0 - t);

}
float ChordFx::get_intencity()
{
    return _intencity;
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
    float drvL = _drive.Process(left);
    float drvR = _drive.Process(right);
    float resL = _res.Process(drvL);
    float resR = _res.Process(drvR);
    float wetL = infrasonic::lerp(drvL, resL, 0.7f);
    float wetR = infrasonic::lerp(drvR, resR, 0.7f);

    left = infrasonic::lerp(left, wetL, _mix);
    right = infrasonic::lerp(right, wetR, _mix);

    inout0 = left;
    inout1 = right;
}
