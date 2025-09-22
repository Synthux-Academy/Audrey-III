#include "Utility/dsp.h"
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
    _drive.SetDrive(0.0f); 
    
    _dust.Init();
    _dust.SetDensity(0.0001f);

}

void MonoFx::set_intensity(const float norm)
{
    _dust_mix = daisysp::fmap(norm, 0.2f, 0.4f);
    _drive.SetDrive(daisysp::fmap(norm, 0.2f, 1.0f, daisysp::Mapping::EXP));
    _intensity = norm;
}

float MonoFx::get_intensity()
{
    return _intensity;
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

    float wet = _dust.Process() * _dust_mix;
    wet += _drive.Process(left);
    wet = daisysp::soft_saturate(wet, 0.9f);
    left = infrasonic::lerp(left, wet, _mix);

    inout0 = left;
    inout1 = left;
}

void MonoFx::set_soft_saturate_tresh(const float norm)
{
    float t = daisysp::fclamp(norm, 0.0f, 1.0f);
    _soft_saturate_tresh = t;
}


void MonoFx::set_drive(const float norm)
{
    float t = daisysp::fclamp(norm, 0.0f, 1.0f);
    _drive.SetDrive(t); 
}

void MonoFx::set_density(const float norm)
{
    float t = daisysp::fclamp(norm, 0.0f, 0.01f);
    _dust.SetDensity(t);
}


void MonoFx::set_dust_mix(const float norm)
{
    float t = daisysp::fclamp(norm, 0.0f, 1.0f);
    _dust_mix = t;
}
