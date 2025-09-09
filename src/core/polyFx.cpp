#include "fx.h"
#include "../common.h"
#include <math.h>

using namespace spotykach;
using namespace infrasonic;

void PolyFx::init(const float sample_rate) 
{
    // TODO implement reducer in this mode
    _decimator.Init();
    _decimator.SetDownsampleFactor(1.0f);
    _decimator.SetBitcrushFactor(1.0f);  
    _decimator.SetBitsToCrush(16);
    _reducer.Init();
}

void PolyFx::set_intencity(const float norm)
{
    float t = daisysp::fclamp(norm, 0.0f, 1.0f);
    _decimator.SetBitcrushFactor(t);
    // Exponential response: higher exponent increases curvature
    const float exponent = 3.0f;
    float curved = 1.0f - powf(t, exponent);
    _reducer.SetFreq(curved);
    _intencity = t;
}

float PolyFx::get_intencity()
{
    return _intencity;
}

void PolyFx::set_mix(const float norm)
{
    float t = daisysp::fclamp(norm, 0.0f, 1.0f);
    _mix = t;
}

float PolyFx::get_mix()
{
    return _mix;
}

void PolyFx::process(float& inout0, float& inout1)
{
    if (_mix < 0.02f) {
        return;
    }
    float left = inout0;
    float right = inout1;

    float wetL = _decimator.Process(left);
    float wetR = _decimator.Process(right);
    wetL = _reducer.Process(wetL);
    wetR = _reducer.Process(wetR);
    
    left = infrasonic::lerp(left, wetL, _mix);
    right = infrasonic::lerp(right, wetR, _mix);

    inout0 = left;
    inout1 = right;
}
