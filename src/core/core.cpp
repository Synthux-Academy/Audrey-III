#include "core.h"
#include "daisysp.h"
#include <functional>
#include "hw/buffer.sdram.h"
#include "expose.h"
#include "../common.h"

using namespace spotykach;
using namespace daisysp;

Core::Core():
_divider {Divider(kPPQN) }
{};

// _dice   { std::uniform_int_distribution<uint8_t>(0, 100) }
// {
//     _reverb_in.fill(0);
//     _reverb_out.fill(0);
//     _bus.fill(0);
//     _xfade.SetStage(.5f);
// };
  
void Core::init(const float sample_rate, const float callback_buffer_size) {
    _engine.init(sample_rate, &params, this, callback_buffer_size);
    //_engine.SetEnvelope(&_env);

    _engine.set_frequency(440.0f);   // frequenza iniziale
    _engine.set_feedback(1.0f);      // feedback iniziale
    _engine.set_body(0.5f);          // corpo/volume
    _engine.Set_Input_Level(1.0f);   // livello ingresso
    _engine.SetOutputLevel(1.0f);    // livello uscita

    _clock.Init(2000, kPPQNExtern, kPPQN);
    //_mod.init(sample_rate, &params,  this);

    auto& pool = SDRAMBuffer::pool();
    auto size = pool.sourceBufferSize();

    static float* buf_a[2] = { pool.sourceBuffer(), pool.sourceBuffer() };

    using namespace std::placeholders;

    auto on_clock = std::bind(&Core::_on_clock_tick, this, _1);
    _clock.SetTempo(_tempo.bpm());
    _clock.SetOnTick(on_clock);
    _clock.Run();
};

// void Core::prepare() 
//  {
//     params.prepare(mod().lfo_value(), mod().env_value(Modulator::Ref::A), mod().env_value(Modulator::Ref::B), mod().follower_value());
//     // auto lfo_1_freq = _driver.tempo() * 0.001041666667f * round(_lfo_1_norm_freq * 100.f);
//     // _lfo_a.set_freq(lfo_1_freq); // tempo / 240
//  }

void Core::toggle_external_sync() 
{ 
    _clock.SetExternalClock(!_clock.ExternalClock());
}

void Core::_on_clock_tick(const bool external_tick) { 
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
    // _resolve_mix();

    //_mod.process();
    
    auto stereo = true;

    for (size_t i = 0; i < size; i++) {

        in_a[0] = in[0][i];
        in_a[1] = in[1][i];

        _engine.Process(in_a[1], out_a[0], out_a[1]);

        //auto click = _click.process() * _click_mix;
        
        out[0][i] = SoftLimit(out_a[0]); //+ click);
        out[1][i] = SoftLimit(out_a[1]); //+ click);
    }
};
