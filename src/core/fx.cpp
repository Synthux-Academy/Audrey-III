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
    _mono_fx.init(_sample_rate);
    _poly_fx.init(_sample_rate);
    _chord_fx.init(_sample_rate);
    

    // Place reverb instance in SDRAM to reduce SRAM usage
    if (!_reverb) {
        static daisysp::ReverbSc DSY_SDRAM_BSS reverb_sdram_instance;
        _reverb = &reverb_sdram_instance;
        _reverb->Init(_sample_rate);
    }    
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

float Fx::get_flux_intencity() 
{
    return _intensity_flux;
}

void Fx::set_grit_intencity(const float norm)
{
    float t = daisysp::fclamp(norm, 0.0f, 1.0f);

    switch (_mode) {
        // REEL
        case Mode::Mono: {
            _mono_fx.set_intencity(t);
            break;
        }
        // SLICE
        case Mode::Poly: {
            _poly_fx.set_intencity(t);
            break;
        }
        // DRIFT
        case Mode::Chord: {
            _chord_fx.set_intencity(t);
            break;
        }
    }
}
float Fx::get_grit_intencity()
{
    switch (_mode) {
        case Mode::Mono: {
            return _mono_fx.get_intencity();
        }
        case Mode::Poly: {
            return _poly_fx.get_intencity();
        }
        case Mode::Chord: {
            return _chord_fx.get_intencity();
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
            _mono_fx.set_mix(t);
            break;
        }
        case Mode::Poly: {
            _poly_fx.set_mix(t);
            break;
        }
        case Mode::Chord: {
            _chord_fx.set_mix(t);
            break;
        }
    }
}


float Fx::get_grit_mix()
{
    switch (_mode) {
        case Mode::Mono: {
            return _mono_fx.get_mix();
        }
        case Mode::Poly: {
            return _poly_fx.get_mix();
        }
        case Mode::Chord: {
            return _chord_fx.get_mix();
        }
        default: {
            return 0.0f;
        }
    }
}

 
void Fx::set_flux_mix(const float norm)
{
     float t = daisysp::fclamp(norm, 0.0f, 1.0f);
     _mix_flux = t;
}

 
float Fx::get_flux_mix()
{
    return _intensity_flux;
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
            _mono_fx.process(left, right);
            break;
        }
        case Mode::Poly: {
            _poly_fx.process(left, right);
            break;
        }
        case Mode::Chord: {
            _chord_fx.process(left, right);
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
