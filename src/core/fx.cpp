#include "fx.h"
#include "../common.h"
#include "daisysp.h"
#include "../../lib/libDaisy/src/dev/sdram.h"
#include "../../lib/DaisySP/DaisySP-LGPL/Source/Effects/reverbsc.h"
#include "memory/sdram_alloc.h"

using namespace spotykach;
using namespace infrasonic;

static const uint32_t kBufferLengthSec = 5;
static const uint32_t kSampleRate = 48000;
static const size_t kBufferLenghtSamples = kBufferLengthSec * kSampleRate;
static float DSY_SDRAM_BSS delay_buf0[kBufferLenghtSamples];
static float DSY_SDRAM_BSS delay_buf1[kBufferLenghtSamples];
static EchoDelay<kBufferLenghtSamples> echo_delay_[2];  


// TODO: experiment with where in the chain the overall fx is applied
void Fx::init(const float sample_rate) 
{
    _sample_rate = sample_rate;
    _mono_fx.init(_sample_rate);
    _poly_fx.init(_sample_rate);
    _chord_fx.init(_sample_rate);
    
    
    echo_delay_[0]->Init(sample_rate, delay_buf0);
    echo_delay_[0]->SetDelayTime(5.0f, true);
    echo_delay_[0]->SetFeedback(0.5f);
    echo_delay_[0]->SetLagTime(0.5f);

    echo_delay_[1]->Init(sample_rate, delay_buf1);
    echo_delay_[1]->SetDelayTime(5.0f, true);
    echo_delay_[1]->SetFeedback(0.5f);
    echo_delay_[1]->SetLagTime(0.5f);  
}

void Fx::set_mode(const Mode mode)
{
    if (mode == _mode) return;
    _mode = mode;
}

void Fx::set_drift_on(const bool state) 
{
    if (state == _drift_on) return;
    _drift_on = state;
}

void Fx::set_flux_on(const bool state) 
{
    if (state == _flux_on) return;
    _flux_on = state;
}

void Fx::toggle_drift_lock() 
{
    drift_lock = !drift_lock;
}

void Fx::toggle_flux_lock() 
{
    flux_lock = !flux_lock;
}

void Fx::set_flux_intensity(const float norm) 
{
    float t = daisysp::fclamp(norm, 0.0f, 5.0f);
    _flux_intensity = t;
    echo_delay_[0]->SetDelayTime(t);
    echo_delay_[1]->SetDelayTime(t);
}

void Fx::set_flux_fb(const float norm)
{
    float t = daisysp::fclamp(norm, -1.0f, 2.0f);
    _flux_fb = t;
    echo_delay_[0]->SetFeedback(t);
    echo_delay_[1]->SetFeedback(t);
}

float Fx::get_flux_intensity() 
{
    return _flux_intensity;
}

void Fx::set_grit_intensity(const float norm)
{
    float t = daisysp::fclamp(norm, 0.0f, 1.0f);

    switch (_mode) {
        // REEL
        case Mode::Mono: {
            _mono_fx.set_intensity(t);
            break;
        }
        // SLICE
        case Mode::Poly: {
            _poly_fx.set_intensity(t);
            break;
        }
        // DRIFT
        case Mode::Chord: {
            _chord_fx.set_intensity(t);
            break;
        }
    }
}

float Fx::get_grit_intensity()
{
    switch (_mode) {
        case Mode::Mono: {
            return _mono_fx.get_intensity();
        }
        case Mode::Poly: {
            return _poly_fx.get_intensity();
        }
        case Mode::Chord: {
            return _chord_fx.get_intensity();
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
     float t = daisysp::fclamp(norm, 0.0f, 0.5f);
     _flux_mix = t;
}

 
float Fx::get_flux_mix()
{
    return _flux_mix;
}

void Fx::set_param_1(const float norm)
{
    float t = daisysp::fclamp(norm, 0.0f, 1.0f);
    if (fabsf(t - _param1) > 1e-4f) {
        _param1 = t;
          unsigned milli = (unsigned)(t * 1000.0f + 0.5f);
        LOG_TAGGED("FX", "param1=%u.%03u", milli / 1000, milli % 1000);
        // _mono_fx.set_soft_saturate_tresh(t);
        // _poly_fx.set_downsamplefactor(t);
    }
}

void Fx::set_param_2(const float norm)
{
    float t = daisysp::fclamp(norm, 0.0f, 1.0f);
    if (fabsf(t - _param2) > 1e-4f) {
        _param2 = t;
        unsigned milli = (unsigned)(t * 1000.0f + 0.5f);
        LOG_TAGGED("FX", "param2=%u.%03u", milli / 1000, milli % 1000);
        // _mono_fx.set_drive(t);
        // _poly_fx.set_bitcrushfactor(t);
    }
}

void Fx::set_param_3(const float norm)
{
    float t = daisysp::fclamp(norm, 0.0f, 1.0f);
    if (fabsf(t - _param3) > 1e-4f) {
        _param3 = t;
        unsigned milli = (unsigned)(t * 1000.0f + 0.5f);
        LOG_TAGGED("FX", "param3=%u.%03u", milli / 1000, milli % 1000);
        // _mono_fx.set_dust_mix(t);
        // _poly_fx.set_bitstocrush(t);
    }
}

void Fx::set_param_4(const float norm)
{
    float t = daisysp::fclamp(norm, 0.0f, 1.0f);
    if (fabsf(t - _param4) > 1e-4f) {
        _param4 = t;
        unsigned milli = (unsigned)(t * 1000.0f + 0.5f);
        LOG_TAGGED("FX", "param4=%u.%03u", milli / 1000, milli % 1000);
        // _mono_fx.set_density(t);
        // _poly_fx.set_frequency(t);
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
    
    if(_drift_on || drift_lock) {         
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
    }

    float echoL, echoR;

    echoL = echo_delay_[0]->Process(left);
    echoR = echo_delay_[1]->Process(right);
    

    // process flux
    // float revL = 0.0f, revR = 0.0f;
    // if (_reverb ) {
    //     _reverb->Process(left, right, &revL, &revR);
    //     float wetRL = revL;
    //     float wetRR = revR;
        // left = infrasonic::lerp(left, echoL, _flux_mix);
        // right = infrasonic::lerp(right, echoR, _flux_mix);
    // }

    inout0 = left;
    inout1 = right;
}