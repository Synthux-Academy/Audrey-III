#include "fx.h"
#include "../common.h"
#include "daisysp.h"
#include "../../lib/libDaisy/src/dev/sdram.h"
#include "../../lib/DaisySP/DaisySP-LGPL/Source/Effects/reverbsc.h"

using namespace spotykach;
using namespace infrasonic;

// TODO: Create a seperate subclass per fxmode (reelFX etc).
// TODO: experiment with where in the chain the overall fx is applied
void Fx::init(const float sample_rate) 
{
    _sample_rate = sample_rate;

    // Place reverb instance in SDRAM to reduce SRAM usage
    if (!_reverb) {
        static daisysp::ReverbSc DSY_SDRAM_BSS reverb_sdram_instance;
        _reverb = &reverb_sdram_instance;
        _reverb->Init(_sample_rate);
    }

    // TODO implement reducer in this mode
    _decimator.Init();
    _decimator.SetDownsampleFactor(1.0f);
    _decimator.SetBitcrushFactor(1.0f);  
    _decimator.SetBitsToCrush(16);

    _flanger.Init(_sample_rate);
    _flanger.SetLfoFreq(100);
    _flanger.SetLfoDepth(1.0f);    
    _flanger.SetFeedback(1.0f);
    _flanger.SetDelay(0.5f);

    _drive.Init();
    _drive.SetDrive(0.25f); 
    
    _dust.Init();
    _dust.SetDensity(0.0001f);
    
    // TODO: implement limiter or copmpressor
    _limit.Init();
}

void Fx::set_mode(const Mode mode)
{
    if (mode == _mode) return;
    _mode = mode;
}

void Fx::set_flux_intencity(const float norm) 
{
    float t = daisysp::fclamp(norm, 0.0f, 1.0f);
    _intensity_flux = t;
    if (_reverb) {
        _reverb->SetFeedback(t);
    }
}
    
float Fx::get_flux_mix()
{
    return _intensity_flux;
}

void Fx::set_grit_intencity(const float norm)
{
    float t = daisysp::fclamp(norm, 0.0f, 1.0f);

    switch (_mode) {
        // REEL
        case Mode::Mono: {
            _intensity_grit_mono = t;
             _drive.SetDrive(t); 
            break;
        }
        // SLICE
        case Mode::Poly: {
            _intensity_grit_poly = t;
            // Decimator dry/wet
            _decimator.SetDownsampleFactor(t);
            _decimator.SetBitcrushFactor(t);
            _reducer.SetFreq(t);
            break;
        }
        // DRIFT
        case Mode::Chord: {
            _intensity_grit_chord = t;
            break;
        }
    }
}
float Fx::get_grit_intencity()
{
    switch (_mode) {
        case Mode::Mono: {
            return _intensity_grit_mono;
        }
        case Mode::Poly: {
            return _intensity_grit_poly;
        }
        case Mode::Chord: {
            return _intensity_grit_chord;
        }
        default: {
            return 0.0f;
        }
    }
}

void Fx::set_grit_mix(const float norm)
{
    float t = daisysp::fclamp(norm, 0.0f, 1.0f);
    // TODO: for nice curves in mixes, check LFO.set_glow function 
    switch (_mode) {
        case Mode::Mono: {
            _mix_grit_mono = t;
            break;
        }
        case Mode::Poly: {
            _mix_grit_poly = t;
            break;
        }
        case Mode::Chord: {
            _mix_grit_chord = t;
            break;
        }
    }
}

float Fx::get_grit_mix()
{
    switch (_mode) {
        case Mode::Mono: {
            return _mix_grit_mono;
        }
        case Mode::Poly: {
            return _mix_grit_poly;
        }
        case Mode::Chord: {
            return _mix_grit_chord;
        }
        default: {
            return 0.0f;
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
    // float osc = _osc.Process();

    // float left = osc;
    // float right = osc;
    float left = inout0;
    float right = inout1;
    // TODO: if mix <0.002 then do not process fx
    
    switch (_mode) {
        case Mode::Mono: {
            float wetL = _drive.Process(left);
            float wetR = _drive.Process(right);

            wetL += _dust.Process();
            wetR += _dust.Process();
            left = infrasonic::lerp(left, wetL, _mix_grit_mono);
            right = infrasonic::lerp(right, wetR, _mix_grit_mono);

            break;
        }
        case Mode::Poly: {
            float wetL = _decimator.Process(left);
            float wetR = _decimator.Process(right);
            left = infrasonic::lerp(left, wetL, _mix_grit_poly);
            right = infrasonic::lerp(right, wetR, _mix_grit_poly);
            break;
        }
        case Mode::Chord: {
            // float wetL = _over_drive.Process(left);
            // float wetR = _over_drive.Process(right);
            // left = infrasonic::lerp(left, wetL, _mix_grit_chord);
            // right = infrasonic::lerp(right, wetR, _mix_grit_chord);
            break;
        }
    }

      // process flux
        float revL = 0.0f, revR = 0.0f;
        if (_reverb) {
            _reverb->Process(left, right, &revL, &revR);
            float wetRL = revL;
            float wetRR = revR;
            left = infrasonic::lerp(left, wetRL, _mix_flux);
            right = infrasonic::lerp(right, wetRR, _mix_flux);
        }

    inout0 = left;
    inout1 = right;
}
