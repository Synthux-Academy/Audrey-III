#include "fx.h"

using namespace spotykach;

void Fx::init(const float sample_rate) 
{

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

}

void Fx::set_grit_mix(const float norm)
{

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
    switch (_mode) {
        case Mode::Mono: break;
        case Mode::Poly: break;
        case Mode::Chord: break;
    }
}
