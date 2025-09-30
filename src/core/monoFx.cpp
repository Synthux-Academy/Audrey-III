#include "Utility/dsp.h"
#include "fx.h"
#include "../common.h"
#include "daisysp.h"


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

void MonoFx::set_mix(const float norm)
{
    _mix = norm;
}


void MonoFx::process(float& inout0, float& inout1)
{
   
    float left = inout0;
    float right = inout1;

    float wetL = _drive.Process(left);
    float wetR = _drive.Process(right);
    
    wetL = daisysp::soft_saturate(wetL, 0.9f);
    wetR = daisysp::soft_saturate(wetR, 0.9f);    

    left = infrasonic::lerp(left, wetL, 1.0f);
    right = infrasonic::lerp(right, wetR, 1.0f);

 
    inout0 = left * _mix;
    inout1 = right  * _mix;
    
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
