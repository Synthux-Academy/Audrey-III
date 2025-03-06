#pragma once

#ifndef DECK_H
#define DECK_H

#include "../nocopy.h"
#include "detector.h"
#include "buffer.h"
#include "generator.h"
#include "cpattern.h"
#include "mode.h"
#include "divider.h"
#include "xfade.h"
#include "daisysp.h"

namespace spotykach  {

class Deck {
public:
    enum Ref: uint8_t {
        A,
        B,
        Count
    };

    enum class Source: uint8_t {
        external,
        internal
    };

    Deck();
    ~Deck() {};

    uint8_t ref;

    void init(float **buf_a, float **buf_b, const size_t size);
    void process(const float in0, const float in1, float& out0, float& out1);

    void toggle_straight();
    void toggle_euclid();

    void plus_retrigger();
    void minus_retrigger();

    bool is_active() const { return _is_playing || _is_armed || _is_about_to_play; }

    void toggle_play(const bool is_clock_running);
    bool is_playing() { return _is_playing; }
    void play_if_pending();
    void stop(const bool one);

    bool is_armed() const { return _is_armed; }
    void set_armed(const bool val);
    bool is_recording() const { return _buffer.is_recording(); }

    bool is_clocked() const { return _is_clocked; }
    void set_clocked(const bool on);
    void set_clocked_length(const float);
    void clock_recording();
    void on_clock_tick(const bool common_tick);

    bool should_trigger(const bool common_tick);
    void trigger();

    void set_tempo(const float);
    void set_record_tempo(const float value) { _record_tempo = value; }

    Mode mode() const { return _mode; }
    void set_mode(const Mode val);

    bool is_free() { return _pattern.onsets() <= 1; }

    void set_inout_mix(const float val) { _inout_mix.SetStage(val); }

    void set_feedback(const float val) { _feedback = val; }

    void mod_in(const float lfo) { _generator.mod_in(lfo); }

    Buffer& buffer() { return _buffer; }
    Generator& slices() { return _generator; }

private:
    NOCOPY(Deck)

    uint16_t _ticks_per_buffer();
    void _on_slice_will_stop();
    void _trigger_free_loop();
    void _set_recording(const bool value);

    static constexpr std::array<uint8_t, 5> _straight_onsets = { 1, 2, 4, 8, 16 };
    static constexpr std::array<uint8_t, 5> _euclid_onsets = { 3, 5, 7, 9, 11 };

    std::array<daisysp::Svf, 2> _fltr;
    Detector        _detector;
    Buffer          _buffer;
    Generator       _generator;
    Divider         _pattern_divider;
    CPattern        _pattern;
    XFade           _inout_mix;

    std::array<uint8_t, Mode::Count> _straight_index;
    std::array<uint8_t, Mode::Count> _euclid_index;
    std::array<bool, Mode::Count> _last_euclid;

    float _tempo;
    float _record_tempo;
    float _feedback;

    int16_t _loop_tick_count;
    int16_t _max_loop_ticks;
    int16_t _loop_ticks;
    int16_t _through_loop_ticks;
    uint8_t _active_slices_count;

    Mode _mode;

    bool _is_armed;
    bool _is_clocked;
    bool _is_about_to_play;
    bool _is_playing;
    bool _adjust_count;
    
};
};

#endif
