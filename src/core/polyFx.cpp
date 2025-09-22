#include "Utility/dsp.h"
#include "daisy_seed.h"
#include "fx.h"
#include "polyFX.h"
#include "daisy_seed.h"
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
    _reducer.SetFreq(0.6f);
}

void PolyFx::set_intensity(const float norm)
{
    _decimator.SetDownsampleFactor(1.0f - norm);
    _decimator.SetBitcrushFactor(daisysp::fmap(norm, 0.5f, 0.7f, daisysp::Mapping::EXP));
    _intensity = norm;
}

float PolyFx::get_intensity()
{
    return _intensity;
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

void PolyFx::set_downsamplefactor(const float norm)
{
    _decimator.SetDownsampleFactor(norm);
}

void PolyFx::set_bitcrushfactor(const float norm)
{
    _decimator.SetBitcrushFactor(norm);     
}

void PolyFx::set_bitstocrush(const float norm)
{
    
    int bits = static_cast<int>(norm * 16.0f + 0.5f); // map norm (0.0-1.0) to 0-16
    if(bits < 0) bits = 0;
    if(bits > 16) bits = 16;
    _decimator.SetBitsToCrush(static_cast<uint8_t>(bits));
}

void PolyFx::set_frequency(const float norm)
{
    _reducer.SetFreq(norm);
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

    wetL *= 2.0f;
    wetR *= 2.0f;
    
    left = infrasonic::lerp(left, wetL, _mix);
    right = infrasonic::lerp(right, wetR, _mix);

    inout0 = left;
    inout1 = right;
}
