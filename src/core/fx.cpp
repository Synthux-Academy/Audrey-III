#include "fx.h"
#include "../common.h"

using namespace spotykach;
using namespace infrasonic;

// TODO: Create a seperate subclass per fxmode (reelFX etc).
// TODO: experiment with where in the chain the overall fx is applied
void Fx::init(const float sample_rate) 
{
    _sample_rate = sample_rate;

    _osc.Init(_sample_rate);
    _osc.SetWaveform(daisysp::Oscillator::WAVE_SQUARE);
    _osc.SetFreq(110.0f); // A2 for testing
    _osc.SetAmp(0.8f);

    _decimator.Init();
    _decimator.SetDownsampleFactor(0.5f);
    _decimator.SetBitcrushFactor(0.6f);  

    _overdrive.Init();
    _overdrive.SetDrive(0.82f);

    _flanger.Init(_sample_rate);
    _flanger.SetLfoFreq(1.0f);
    _flanger.SetLfoDepth(0.5f);
    _flanger.SetFeedback(0.5f);
    _flanger.SetDelay(0.5f);
    _flanger.SetFeedback(0.5f);

    _reducer.Init();
}

void Fx::set_mode(const Mode mode)
{
    if (mode == _mode) return;
    _mode = mode;
}

void Fx::set_flux_intencity(const float norm) 
{
    
}
    
void Fx::set_flux_mix(const float norm)
{
    
}

void Fx::set_grit_intencity(const float norm)
{
    float t = daisysp::fclamp(norm, 0.0f, 1.0f);

    switch (_mode) {
        case Mode::Mono: {
            _flanger.SetFeedback(t);
            break;
        }
        case Mode::Poly: {
            // Decimator dry/wet
            _decimator.SetDownsampleFactor(t); // more t => more downsampling
            _decimator.SetBitcrushFactor(t);   // more t => fewer bits
            float f = daisysp::fclamp(norm, -200, 200);
            _reducer.SetFreq(f);
            break;
        }
        case Mode::Chord: {
            // Overdrive dry/wet
            _overdrive.SetDrive(t);
            break;
        }
    }
}

void Fx::set_grit_mix(const float norm)
{
    float t = daisysp::fclamp(norm, 0.0f, 1.0f);
    // TODO: for nice curves in mixes, check LFO.set_glow function 
    switch (_mode) {
        case Mode::Mono: {
            _mix_flanger = t;
            break;
        }
        case Mode::Poly: {
            // Decimator dry/wet
            _mix_decimator = t;
            break;
        }
        case Mode::Chord: {
            // Overdrive dry/wet
            _mix_overdrive = t;
            break;
        }
    }
}

void Fx::process(float& inout0, float& inout1)
{   
    // FX is applied only on the buffered audio.
    // FX is distructive while overdubbing.
    // See Deck::process_out()
    //
    // Considering every mode has its own
    // set of FX it might make sense to introduce
    // ReelFx, SliceFx and DriftFx classes. In such
    // case this class going to serve as a router.

    // Generate test square wave
    float osc = _osc.Process();

    float left = osc;
    float right = osc;
    // TODO: if mix <0.002 then do not process fx
    
    switch (_mode) {
        case Mode::Mono: {
            // Flanger dry/wet
            float wetL = _flanger.Process(left);
            float wetR = _flanger.Process(right);
            left = infrasonic::lerp(left, wetL, _mix_flanger);
            right = infrasonic::lerp(right, wetR, _mix_flanger);
            break;
        }
        case Mode::Poly: {
            // Decimator dry/wet
            float wetL = _decimator.Process(left);
            float wetR = _decimator.Process(right);
            wetL = _reducer.Process(left);
            wetR = _reducer.Process(right);
            left = infrasonic::lerp(left, wetL, _mix_decimator);
            right = infrasonic::lerp(right, wetR, _mix_decimator);
            break;
        }
        case Mode::Chord: {
            // Overdrive dry/wet
            float wetL = _overdrive.Process(left);
            float wetR = _overdrive.Process(right);
            left = infrasonic::lerp(left, wetL, _mix_overdrive);
            right = infrasonic::lerp(right, wetR, _mix_overdrive);
            break;
        }
    }

    inout0 = left;
    inout1 = right;
}
