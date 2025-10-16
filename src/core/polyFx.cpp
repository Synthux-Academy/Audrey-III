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
    _decimator.Init();
    _decimator.SetBitsToCrush(16);
    set_intensity(_intensity);
    _reducer.Init();
    _reducer.SetFreq(0.6f);
}

void PolyFx::set_intensity(const float norm)
{
    _decimator.SetDownsampleFactor(norm);
    _decimator.SetBitcrushFactor(daisysp::fmap(1.0f - norm, 0.5f, 0.7f, daisysp::Mapping::EXP));
    _intensity = norm;
}

void PolyFx::set_mix(const float norm)
{
    float t = daisysp::fclamp(norm, 0.0f, 1.0f);
    _mix = t;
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
    
    float left = inout0;
    float right = inout1;

    float wetL = _decimator.Process(left);
    float wetR = _decimator.Process(right);
    
    wetL = _reducer.Process(wetL); 
    wetR = _reducer.Process(wetR);

    wetL *= 2.0f;
    wetR *= 2.0f;

    left = infrasonic::lerp(left, wetL, 1.0f);
    right = infrasonic::lerp(right, wetR, 1.0f);
 
    inout0 = left * daisysp::fmin(0.1f, _mix );
    inout1 = right * daisysp::fmin(0.1f, _mix );
}
