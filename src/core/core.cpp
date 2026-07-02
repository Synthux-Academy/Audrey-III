#include "core.h"

#include <functional>
#include <daisysp.h>

#include "infrasonic.utils.h"

using namespace synthux::audrey;
using namespace daisysp;

Core::Core():
_divider { Divider(kPPQN) }
{};
 
void Core::init(const float sample_rate, const float callback_buffer_size) 
{
    _string.Init(sample_rate);
    _string.SetFreq(440.f);
    _string.SetBrightness(.8f);
    _string.SetDamping(.5f);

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

};

void Core::process(const float* const* in, float** out, size_t size) 
{
    float in_a[2] = { 0, 0 };
    float out_a[2] = { 0, 0 };

    for (size_t i = 0; i < size; i++) {
        in_a[0] = in[0][i];
        in_a[1] = in[1][i];

        // _engine.process(in_a[0], in_a[1], out_a[0], out_a[1]);
        out_a[0] = out_a[1] = _string.Process(in_a[0] * _input);
        
        out[0][i] = SoftLimit(out_a[0]);
        out[1][i] = SoftLimit(out_a[1]);
    }
};
