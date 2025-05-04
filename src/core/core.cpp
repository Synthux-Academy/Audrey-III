#include "core.h"
#include "daisysp.h"
#include <functional>
#include "../hw/buffer.sdram.h"
#include "../expose.h"

using namespace spotykach;
using namespace daisysp;

Core::Core():
_driver             { Driver(&(_decks[Deck::A]), &(_decks[Deck::B]), _click) },     
_dice               { std::uniform_int_distribution<uint8_t>(0, 100) }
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
    deck(Deck::A).init(sample_rate, buf_a, size);
    deck(Deck::A).track().init(pool.track_buffer_a());

    static float* buf_b[2] = { pool.sourceBuffer(), pool.sourceBuffer() };
    deck(Deck::B).init(sample_rate, buf_b, size);
    deck(Deck::B).track().init(pool.track_buffer_b());
};

void Core::set_lfo_a_type(const LFO::Type type) {
    _lfo_a.set_type(type);
}

void Core::set_lfo_a_freq_norm(const float norm_val) {
    _lfo_a.set_speed(norm_val * kLFOFreqRange + kLFOFreqMin);
}

void Core::set_lfo_a_amp_norm(const float norm_val) {
    _lfo_a.set_glow(norm_val);
}

void Core::set_lfo_b_type(const LFO::Type type) {
    _lfo_b.set_type(type);
}

void Core::set_lfo_b_freq_norm(const float norm_val) {
    _lfo_b.set_speed(norm_val * kLFOFreqRange + kLFOFreqMin);
}

void Core::set_lfo_b_amp_norm(const float norm_val) {
    _lfo_b.set_glow(norm_val);
}

void Core::process_lfo(float& out_a, float& out_b) {
    out_a = _lfo_a.process();
    out_b = _lfo_b.process();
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

    _resolve_mix();

    for (size_t i = 0; i < size; i++) {
        //TODO: Hardcoded to stereo
        if (_source[Deck::A] == Deck::Source::internal) {
            deck_b.process(in[0][i], in[1][i], out_b[0], out_b[1]);
            deck_a.process(out_b[0], out_b[1], out_a[0], out_a[1]);
        }
        else if (_source[Deck::B] == Deck::Source::internal) {
            deck_a.process(in[0][i], in[1][i], out_a[0], out_a[1]);
            deck_b.process(out_a[0], out_a[1], out_b[0], out_b[1]);
        }
        else {
            deck_a.process(in[0][i], in[1][i], out_a[0], out_a[1]);
            deck_b.process(in[0][i], in[1][i], out_b[0], out_b[1]);
        }

        _xfade.Process(out_a[0], out_a[1], out_b[0], out_b[1], _bus[0], _bus[1]);
        
        auto click = 0.f;
        if (deck_a.is_recording() || deck_b.is_recording()) {
            click = _click.process() * _click_mix;
        }
        
        out[0][i] = SoftLimit(_bus[0] + click);
        out[1][i] = SoftLimit(_bus[1] + click);
    }
};
