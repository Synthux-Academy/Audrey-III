#include "core.h"
#include "daisysp.h"
#include <functional>
#include "hw/buffer.sdram.h"
#include "expose.h"

using namespace spotykach;
using namespace daisysp;

Core::Core():
_driver { Driver(&(_decks[Deck::A]), &(_decks[Deck::B]), _click) },     
_dice   { std::uniform_int_distribution<uint8_t>(0, 100) }
{
    _source.fill(Deck::Source::external);
    _reverb_in.fill(0);
    _reverb_out.fill(0);
    _bus.fill(0);
    _xfade.SetStage(.5f);
};
  
void Core::init(const float sample_rate, const float callback_buffer_size) {
    _driver.init(sample_rate, callback_buffer_size);

    deck(Deck::A).ref = 1;
    deck(Deck::B).ref = 2;

    _click.init(sample_rate);
    _lfo_a.init(sample_rate);
    _lfo_b.init(sample_rate);

    auto& pool = SDRAMBuffer::pool();
    auto size = pool.sourceBufferSize();

    static float* buf_a[2] = { pool.sourceBuffer(), pool.sourceBuffer() };
    deck(Deck::A).init(sample_rate, buf_a, size, pool.slices_a());
    deck(Deck::A).track().init(pool.track_buffer_a());

    static float* buf_b[2] = { pool.sourceBuffer(), pool.sourceBuffer() };
    deck(Deck::B).init(sample_rate, buf_b, size, pool.slices_b());
    deck(Deck::B).track().init(pool.track_buffer_b());
};

void Core::set_mod_a_type(const ModType type)
{
    if (type != _mod_a_type && type == ModType::Follow) _follow_a.reset();
    _mod_a_type = type;
};
  
void Core::set_mod_b_type(const ModType type)
{
    if (type != _mod_b_type && type == ModType::Follow) _follow_b.reset();
    _mod_b_type = type;
};

void Core::set_lfo_a_type(const LFO::Type type) 
{
    _lfo_a.set_type(type);
};

void Core::set_lfo_a_freq_norm(const float norm_val) 
{
    switch (_mod_a_type) {
        case ModType::LFO: 
            _lfo_a.set_speed(norm_val * kLFOFreqRange + kLFOFreqMin); 
            break;

        case ModType::Follow: 
            _follow_a.set_speed(norm_val); 
            break;
    }
};

void Core::set_lfo_a_amp_norm(const float norm_val) 
{
    switch (_mod_a_type) {
        case ModType::Follow: _follow_a.set_amp(norm_val); break;
        case ModType::LFO: _lfo_a.set_glow(norm_val); break;
    }
};

void Core::set_lfo_b_type(const LFO::Type type) 
{
    _lfo_b.set_type(type);
};

void Core::set_lfo_b_freq_norm(const float norm_val) 
{
    switch (_mod_b_type) {
        case ModType::LFO: 
            _lfo_b.set_speed(norm_val * kLFOFreqRange + kLFOFreqMin); 
            break;

        case ModType::Follow: 
            _follow_b.set_speed(norm_val); 
            break;
    }
}

void Core::set_lfo_b_amp_norm(const float norm_val) 
{
    switch (_mod_b_type) {
        case ModType::Follow: _follow_b.set_amp(norm_val); break;
        case ModType::LFO: _lfo_b.set_glow(norm_val); break;
    }
}

void Core::process_mod(float& out_a, float& out_b) 
{
    switch (_mod_a_type) {
        case ModType::Follow:
            out_a = _follow_a.value();
            break;

        case ModType::LFO:
            out_a = _lfo_a.process();
            break;
    }

    switch (_mod_b_type) {
        case ModType::Follow:
            out_b = _follow_b.value();
            break;

        case ModType::LFO:
            out_b = _lfo_b.process();
            break;
    }
}

void Core::prepare() 
{
    // auto lfo_1_freq = _driver.tempo() * 0.001041666667f * round(_lfo_1_norm_freq * 100.f);
    // _lfo_a.set_freq(lfo_1_freq); // tempo / 240
}

void Core::process(const float* const* in, float** out, size_t size) 
{
    float in_a[2] = { 0, 0 };
    float in_b[2] = { 0, 0 };
    float out_a[2] = { 0, 0 };
    float out_b[2] = { 0, 0 };
    float fb_a[2] = { 0, 0 };
    float fb_b[2] = { 0, 0 };
    auto& deck_a = deck(Deck::A);
    auto& deck_b = deck(Deck::B);

    _resolve_mix();

    auto stereo = _route != Route::DoubleMono;

    for (size_t i = 0; i < size; i++) {
        if (stereo) {
            in_a[0] = in_b[0] = in[0][i];
            in_a[1] = in_b[1] = in[1][i];
        }
        else {
            in_a[0] = in_a[1] = in[0][i];
            in_b[0] = in_b[1] = in[1][i];
        }

        deck_a.process_out(in_a[0], in_a[1], out_a[0], out_a[1], fb_a[0], fb_a[1]);
        deck_b.process_out(in_b[0], in_b[1], out_b[0], out_b[1], fb_b[0], fb_b[1]);

        switch (_source[Deck::A]) {
            case Deck::Source::internal: deck_a.process_in(out_b[0], out_b[1], fb_a[0], fb_a[1]); break;
            case Deck::Source::external: deck_a.process_in(in_a[0], in_a[1], fb_a[0], fb_a[1]); break;
        }
        
        switch (_source[Deck::B]) {
            case Deck::Source::internal: deck_b.process_in(out_a[0], out_a[1], fb_b[0], fb_b[1]); break;
            case Deck::Source::external: deck_b.process_in(in_b[0], in_b[1], fb_b[0], fb_b[1]); break;
        }

        if (_mod_a_type == ModType::Follow) {
            _follow_a.process(out_a[0]);
        }

        if (_mod_b_type == ModType::Follow) {
            _follow_b.process(out_b[0]);
        }

        if (stereo) {
            _xfade.Process(out_a[0], out_a[1], out_b[0], out_b[1], _bus[0], _bus[1]);
        }
        else {
            auto sum_a = (out_a[0] + out_a[1]);
            auto sum_b = (out_b[0] + out_b[1]);
            _xfade.Process(sum_a, 0, 0, sum_b, _bus[0], _bus[1]);
        }
        
        auto click = _click.process() * _click_mix;
        
        out[0][i] = SoftLimit(_bus[0] + click);
        out[1][i] = SoftLimit(_bus[1] + click);
    }
};
