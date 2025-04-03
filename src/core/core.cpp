#include "core.h"
#include "daisysp.h"
#include <functional>
#include "../hw/buffer.sdram.h"
#include "../expose.h"

using namespace spotykach;
using namespace daisysp;

Core::Core():
_driver             { Driver(&(_decks[Deck::A]), &(_decks[Deck::B]), _click) },     
_dice               { std::uniform_int_distribution<uint8_t>(0, 100) },
_lfo_1_norm_freq    { .5f }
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

    _lfo_a.init(sample_rate);
    _lfo_a.set_freq(3.f);

    _lfo_b.init(sample_rate);
    _lfo_b.set_freq(3.f);

    _click.init(sample_rate);

    auto& pool = SDRAMBuffer::pool();
    auto size = pool.sourceBufferSize();

    static float* buf_a_1[2] = { pool.sourceBuffer(), pool.sourceBuffer() };
    static float* buf_a_2[2] = { pool.sourceBuffer(), pool.sourceBuffer() };
    deck(Deck::A).init(sample_rate, buf_a_1, buf_a_2, size);
    deck(Deck::A).track().init(pool.track_buffer_a());

    static float* buf_b_1[2] = { pool.sourceBuffer(), pool.sourceBuffer() };
    static float* buf_b_2[2] = { pool.sourceBuffer(), pool.sourceBuffer() };
    deck(Deck::B).init(sample_rate, buf_b_1, buf_b_2, size);
    deck(Deck::B).track().init(pool.track_buffer_b());
};

void Core::set_lfo_a_freq_norm(const float norm_val) {
    _lfo_a.set_freq(norm_val * kLFOFreqRange + kLFOFreqMin);
}

void Core::set_lfo_b_freq_norm(const float norm_val) {
    _lfo_b.set_freq(norm_val * kLFOFreqRange + kLFOFreqMin);
}

void Core::prepare() {
    // auto lfo_1_freq = _driver.tempo() * 0.001041666667f * round(_lfo_1_norm_freq * 100.f);
    // _lfo_a.set_freq(lfo_1_freq); // tempo / 240
}

void Core::process(const float* const* in, float** out, size_t size) {
    float out_a[2] = { 0, 0 };
    float out_b[2] = { 0, 0 };
    auto& deck_a = deck(Deck::A);
    auto& deck_b = deck(Deck::B);
    for (size_t i = 0; i < size; i++) {
        auto lfo_a_val = _lfo_a.process();
        deck_a.mod_in(lfo_a_val);

        auto lfo_b_val = _lfo_b.process();
        deck_b.mod_in(lfo_b_val);

        //TODO: Hardcoded to split mono
        if (_source[Deck::A] == Deck::Source::internal) {
            deck_b.process(in[1][i], in[1][i], out_b[0], out_b[1]);
            deck_a.process(out_b[0], out_b[1], out_a[0], out_a[1]);
        }
        else if (_source[Deck::B] == Deck::Source::internal) {
            deck_a.process(in[0][i], in[0][i], out_a[0], out_a[1]);
            deck_b.process(out_a[0], out_a[1], out_b[0], out_b[1]);
        }
        else {
            deck_a.process(in[0][i], in[1][i], out_a[0], out_a[1]);
            deck_b.process(in[0][i], in[1][i], out_b[0], out_b[1]);
        }

        _xfade.Process(out_a[0], out_a[1], out_b[0], out_b[1], _bus[0], _bus[1]);
        
        auto click = 0.f;
        if (deck_a.track().is_recording() || deck_b.track().is_recording()) {
            click = _click.process() * _click_mix;
        }
        
        out[0][i] = SoftLimit(_bus[0] + click);
        out[1][i] = SoftLimit(_bus[1] + click);
    }
};
