#pragma once

#include "nocopy.h"
#include "detector.h"
#include "buffer.h"
#include "generator.h"
#include "track.h"
#include "mode.h"
#include "divider.h"
#include "dispatcher.h"
#include "xfade.h"
#include "drifter.h"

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

    void init(const float sample_rate, float **buf_a, const size_t size, size_t *slices);
    void process_out(const float in0, const float in1, float& out0, float& out1);
    void process_in(const float in0, const float in1, const float fb0, const float fb1);

    bool is_active() const { return _is_playing || _is_armed || _is_play_queued || _track.is_recording(); }

    void toggle_play();
    bool is_playing() const { return _is_playing; }

    bool is_armed() const { return _is_armed; }
    void toggle_recording();
    void disarm() { _set_buf_armed(false); }
    bool is_recording() const { return _buffer.is_recording(); }
    bool is_overdubbing() const { return is_playing() && is_recording(); }
    bool is_empty() const { return _buffer.is_empty(); }

    void clear_sequence();
    
    void tick(const bool common_tick, const bool quarter);
    void trigger(Event *, const bool ephemeral = false, const bool hold = false);

    void set_start(const float);
    void start_mod_in(const float);
    void set_start_mod_on(const bool);

    void set_size(const float);
    void size_mod_in(const float);
    void set_size_mod_on(const bool on);

    void set_tempo(const float);
    void set_record_tempo(const float value) { _record_tempo = value; }

    Mode mode() const { return _mode; }
    void set_mode(const Mode val);

    void set_inout_mix(const float val) { 
        _in_out_mix = std::clamp(val * 1.03f, 0.f, 1.f);
        if (ref == 1) {
            // Expose::values().mix_a = val;
        }
        else {
            // Expose::values().mix_b = val;
        }
    }
    void inout_mix_mod_in(const float val) { 
        if (ref == 1) {
            // Expose::values().miom_a = val;
            _in_out_mix_offset = val + 0.00318;
        }
        else {
            // Expose::values().miom_b = val;
            _in_out_mix_offset = val + 0.01262;
        }
    }

    void set_feedback(const float value) { 
        _feedback = std::clamp(value * 1.05f, 0.f, 1.f); 

    }

    Track& track() { return _track; }
    Drifter& drifter() { return _drifter; }
    Buffer& buffer() { return _buffer; }
    Generator& slices() { return _generator; }

private:
    NOCOPY(Deck)

    void _start_recording();
    void _stop_recording();
    void _clock_recording();
    void _set_buf_armed(const bool val);
    void _set_grid();
    void _set_size();
    
    void _resolve_in_out_mix();

    void _quantize_loop(const float);
    
    void _resolve_playhead();
    void _do_play();
    void _play_if_pending();
    
    const Event* _internal_event(const bool common_tick, const bool track_tick);
    void _on_dispatcher_event_on(const uint8_t slice_idx, const Event* event);
    void _on_dispatcher_event_off(const uint8_t slice_idx);
    
    void _on_slice_stop(const uint8_t vox_idx);

    std::array<daisysp::Svf, 2> _fltr;
    Dispatcher<Generator::kVoxCount> _dispatcher;
    Detector        _detector;
    Buffer          _buffer;
    XFade           _inout_mix;
    Generator       _generator;
    Divider         _pattern_divider;
    Track           _track;
    Drifter         _drifter;
    
    float _tempo;
    float _record_tempo;
    
    float _start_step_kof;

    float _norm_size;
    float _norm_size_mod;
    float _size_mod_on;

    float _in_out_mix;
    float _in_out_mix_offset;

    float _feedback;

    int16_t _loop_tick_count;
    int16_t _max_loop_ticks;
    int16_t _loop_ticks;
    int16_t _through_loop_ticks;
    uint8_t _active_slices_count;

    Mode _mode;

    bool _is_armed;  
    bool _is_play_queued;
    bool _is_record_queued;
    bool _is_playing;
    bool _adjust_count;
    bool _start_mod_on;
    bool _length_mod_on;
    bool _is_cut_queued;
};
};
