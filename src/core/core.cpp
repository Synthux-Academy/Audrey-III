#include "core.h"

#include <functional>
#include <daisysp.h>

#include "infrasonic.utils.h"

using namespace synthux::audrey;
using namespace daisysp;

Core::Core():
_divider { Divider(kPPQN) }
{};
 
void Core::init(const float sample_rate, const float callback_buffer_size) {
    _engine.init(sample_rate);
    
    _clock.Init(2000, kPPQN);

    using namespace std::placeholders;
    auto on_clock = std::bind(&Core::_on_clock_tick, this, _1);
    _clock.SetTempo(_tempo.bpm());
    _clock.SetOnTick(on_clock);
    _clock.Run();
};

void Core::toggle_external_sync() 
{ 
    _clock.SetExternalClock(!_clock.ExternalClock());
}

void Core::tick(const bool external_tick) 
{ 
    _clock.Tick(external_tick);
    _tempo.process();
    _clock.SetTempo(_tempo.bpm());
}
void Core::_on_clock_tick(const bool external_tick) 
{ 
    // if (external_tick) {
    //     if (++_reset_count == 16) _reset_count = 0;
    //     if (_reset_count == 0) {
    //         _divider.reset();
    //     }
    // }

    // auto tick = _divider.tick();
    // auto quarter = false;
    // if (tick && _on_tick && _tick_count-- == 0) {
    //     _on_tick();
    //     _tick_count = 3;
    //     quarter = true;
    // }   
};

void Core::process(const float* const* in, float** out, size_t size) 
{
    float in_a[2] = { 0, 0 };
    float out_a[2] = { 0, 0 };

    for (size_t i = 0; i < size; i++) {
        in_a[0] = in[0][i];
        in_a[1] = in[1][i];

        _engine.process(in_a[0], in_a[1], out_a[0], out_a[1]);
        
        out[0][i] = SoftLimit(out_a[0]);
        out[1][i] = SoftLimit(out_a[1]);
    }
};
