#include "fx.h"
#include "../common.h"
#include "daisysp.h"
#include "../../lib/libDaisy/src/dev/sdram.h"
#include "../../lib/DaisySP/DaisySP-LGPL/Source/Effects/reverbsc.h"

using namespace spotykach;
using namespace infrasonic;

void PolyFx::init(const float sample_rate) 
{
    // TODO implement reducer in this mode
    _decimator.Init();
    _decimator.SetDownsampleFactor(1.0f);
    _decimator.SetBitcrushFactor(1.0f);  
    _decimator.SetBitsToCrush(16);
}

void PolyFx::set_intencity(const float norm)
{
    float t = daisysp::fclamp(norm, 0.0f, 1.0f);
    _decimator.SetDownsampleFactor(t);
    _decimator.SetBitcrushFactor(t);
    // _reducer.SetFreq(t);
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
    float left = inout0;
    float right = inout1;

    float wetL = _decimator.Process(left);
    float wetR = _decimator.Process(right);
    left = infrasonic::lerp(left, wetL, _mix);
    right = infrasonic::lerp(right, wetR, _mix);

    inout0 = left;
    inout1 = right;
}
