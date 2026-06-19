#include "core.h"
#include "daisysp.h"
#include <functional>
#include "hw/buffer.sdram.h"
#include "expose.h"
#include "../common.h"

using namespace synthux;
using namespace audrey;
using namespace daisysp;

Core::Core():
_divider { Divider(kPPQN) }
{};
 
void Core::init(const float sample_rate, const float callback_buffer_size) {
    _engine.init(sample_rate, &params, this, callback_buffer_size);
    
    _clock.Init(2000, kPPQNExtern, kPPQN);

    auto& pool = SDRAMBuffer::pool();
    auto size = pool.sourceBufferSize();

    static float* buf_a[2] = { pool.sourceBuffer(), pool.sourceBuffer() };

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

void Core::_on_clock_tick(const bool external_tick) 
{ 
    if (external_tick) {
        if (++_reset_count == 16) _reset_count = 0;
        if (_reset_count == 0) {
            _divider.reset();
        }
    }

    auto tick = _divider.tick();
    auto quarter = false;
    if (tick && _on_tick && _tick_count-- == 0) {
        _on_tick();
        _tick_count = 3;
        quarter = true;
        // params.tick();
    }   

    _engine.tick();
    //_mod.tick(_clock.Tempo() * 0.01666667); // convert bpm to hz
};

void Core::process(const float* const* in, float** out, size_t size) 
{
    float in_a[2] = { 0, 0 };
    float out_a[2] = { 0, 0 };
    float fb_a[2] = { 0, 0 };
    
    auto stereo = true;

    for (size_t i = 0; i < size; i++) {

        in_a[0] = in[0][i];
        in_a[1] = in[1][i];

        _engine.Process(in_a[1], out_a[0], out_a[1]);
        
        out[0][i] = SoftLimit(out_a[0]); //+ click);
        out[1][i] = SoftLimit(out_a[1]); //+ click);
    }
};
