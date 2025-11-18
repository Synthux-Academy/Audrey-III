#include "fx.h"
#include "../common.h"
#include "daisysp.h"
#include "../memory/sdram_alloc.h"

using namespace spotykach;
using namespace infrasonic;

void Fx::init(const float sample_rate)
{
    _mono_fx.init(sample_rate);
    _poly_fx.init(sample_rate);

    fb_delay_smooth_coef_ = onepole_coef(0.2f, sample_rate);

}

void Fx::set_mode_once(const Mode mode)
{
    if(_mode_initialized) return;
    _mode = mode;
    _mode_initialized = true;
}

void Fx::switch_mode() 
{
    if (_mode == Mode::Mono) {
        _mode = Mode::Poly;
    } 
    else {
        _mode = Mode::Mono;
    }
}


void Fx::set_grit_on(const bool state) 
{
    if (state == _grit_on) return;
    _grit_on = state;
}
void Fx::set_flux_on(const bool state) 
{
    if (state == _flux_on) return;
    _flux_on = state;
}

void Fx::toggle_grit_lock() 
{
    grit_lock = !grit_lock;
}

void Fx::toggle_flux_lock() 
{
    flux_lock = !flux_lock;
}

void Fx::set_flux_intensity(const float norm) 
{
    _flux_intensity = daisysp::fclamp(norm, 0.0f, 5.0f);

}

void Fx::set_flux_fb(const float norm)
{
    float v = daisysp::fclamp(norm, -1.0f, 2.0f);
    if (_flux_fb == v) return;
    _flux_fb = v;
}

void Fx::set_grit_intensity(const float norm)
{
    float t = daisysp::fclamp(norm, 0.0f, 1.0f);

    switch (_mode) {
        case Mode::Mono: _mono_fx.set_intensity(t); break;
        case Mode::Poly: _poly_fx.set_intensity(t); break;
        case Mode::Chord: break;
    }
}

float Fx::grit_intensity()
{
    switch (_mode) {
        case Mode::Mono: return _mono_fx.intensity();
        case Mode::Poly: return _poly_fx.intensity();
        default: return 0.0f;
    }
}

void Fx::set_grit_mix(const float norm)
{
    float t = daisysp::fclamp(norm, 0.0f, 1.0f);
    // TODO: for nice curves in mixes, check LFO.set_glow function 

     switch (_mode) {
        case Mode::Mono: _mono_fx.set_mix(t); break;
        case Mode::Poly: _poly_fx.set_mix(t); break;
        case Mode::Chord: break;
    }
}

float Fx::grit_mix()
{
    switch (_mode) {
        case Mode::Mono: return _mono_fx.mix();
        case Mode::Poly: return _poly_fx.mix();
        default: return 0.0f;
    }
}
 
void Fx::set_flux_mix(const float norm)
{
    _flux_mix = daisysp::fclamp(norm, 0.0f, 1.0f);
}

void Fx::process(float& inout0, float& inout1)
{
    float left = inout0;
    float right = inout1;

    // TODO: env. instead of harsh on/off    
    if(_grit_on || grit_lock) {         
        switch (_mode) {
            case Mode::Mono: _mono_fx.process(left, right); break;
            case Mode::Poly: _poly_fx.process(left, right); break;
            case Mode::Chord: break;
        }
    }
    
     inout0 = left;
    inout1 = right;
}