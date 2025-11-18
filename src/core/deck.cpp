#include "deck.h"
#include "config.h"
#include <functional>

#include "expose.h"

using namespace spotykach;


Deck::Deck():
_pattern_divider     { Divider(kPPQN, Every::_32th) },
_drifter             { Drifter(_generator, _dispatcher) },
_tempo               { 0.43f },
_record_tempo        { 0.f },
_start_step_kof      { 1.f },
_norm_size           { 1.f },
_norm_size_mod       { 0.f },
_size_mod_on         { false },
_in_out_mix          { .5f },
_in_out_mix_offset   { 0.f },
_feedback            { kDefaultFeedback },
_loop_tick_count     { 0 },
_max_loop_ticks      { 0 },
_loop_ticks          { 0 },
_through_loop_ticks  { 0 },
_active_slices_count { 0 },
_mode                { Mode(0xff) },
_is_armed            { false },
_is_play_queued      { false },
_is_record_queued    { false },
_is_playing          { false },
_adjust_count        { false },
_destructive_overdub { false }
{
    // Default mode
    _dispatcher.set_mode(DispatcherMode::Mono);
    //
};

void Deck::init(const float sample_rate, float **buf, const size_t size, size_t *slices) 
{
    _start_step_kof = 30.f * sample_rate; // 1/8

    _buffer.init(buf, size);

    // TODO move this out of the decks as well
    _engine.Init(sample_rate);

    _generator.init(&_buffer, slices);
    _generator.ref = ref;
    
    _fx.init(sample_rate);

    using namespace std::placeholders;

    auto on_vox_will_stop = std::bind(&Deck::_on_vox_stop, this, _1);
    _generator.set_on_vox_stop(on_vox_will_stop);

    auto on_event_on = std::bind(&Deck::_on_dispatcher_event_on, this, _1, _2);
    _dispatcher.set_on_event_on(on_event_on);

    auto on_event_off = std::bind(&Deck::_on_dispatcher_event_off, this, _1);
    _dispatcher.set_on_event_off(on_event_off);
};

void Deck::set_mode(const Mode new_mode)
{
    if (new_mode == _mode) return;
    _mode = new_mode;

    Event e;
    switch (_mode) {
        case Mode::Mono:
            _dispatcher.set_mode(DispatcherMode::Mono);
            _generator.set_speed_mode(SpeedMode::Tape);
            _generator.apply_speed();
            _generator.set_snap_to_slice(false);
            _generator.set_cont_start_mod(true);
            _set_size();
            if (_is_playing && !_track.is_empty()) {
                e = make_event();
                _dispatcher.event_on(&e);
            }
            break;

        case Mode::Poly:
            _dispatcher.set_mode(DispatcherMode::Poly);
            _generator.set_speed_mode(SpeedMode::Digital);
            _generator.apply_speed();
            _generator.apply_pitch();
            _generator.set_snap_to_slice(true);
            _generator.set_cont_start_mod(false);
            _set_grid();
            _set_size();
            _resolve_playhead();
            break;
        
        case Mode::Chord:
            _dispatcher.set_mode(DispatcherMode::Chord);
            _generator.set_speed_mode(SpeedMode::Tape);
            _generator.apply_speed();
            _generator.apply_pitch();
            _generator.set_snap_to_slice(false);
            _generator.set_cont_start_mod(true);
            _set_size();
            if (_is_playing) {
                e = make_event();
                _drifter.layer(&e);
            }
            break;
    }
};

void Deck::trigger(Event* event, const bool ephemeral, const bool hold) 
{
    if (is_empty() || (is_recording() && !is_overdubbing())) return;

    if (_track.is_recording() && !ephemeral) {
        if (_mode == Mode::Poly && _track.is_empty()) {
            _dispatcher.all_off();
        }
        _track.add_event(event);
    }

    if (_mode == Mode::Chord) {
        _dispatcher.all_off();
        _drifter.layer(event);
    }
    else {
        _dispatcher.event_on(event); 
    }
};
void Deck::clear_sequence() {
    _track.set_recording(false);
    _track.clear();
    _dispatcher.all_off();
    if (_is_playing) {
        auto e = make_event();
        trigger(&e, true, _mode == Mode::Poly);
    }
}

void Deck::toggle_recording() 
{
    if (is_overdubbing()) { // playing + recording
        _set_buf_armed(false);
    }
    else if (is_playing()) { // playing, not recording
        if (!_destructive_overdub || _mode != Mode::Poly) { //no overdub in slice mode for destructive overdub
            _is_armed = true;
            _start_recording();
        }
    }
    else if (is_recording()) { //recording, not playing
        if (_mode == Mode::Mono || _mode == Mode::Chord) {
            _set_size();
            toggle_play();
            _is_cut_queued = true;
        }
    }
    else if (!is_armed()) { //not playing, not recording, not armed
        _set_buf_armed(true);
    }
}

void Deck::_set_buf_armed(const bool on) 
{
    _is_armed = on;
    if (on) {
        _buffer.shift_window();
        switch (_mode) {
            case Mode::Mono: _detector.set_armed(true); break;
            case Mode::Poly: _is_record_queued = true; break;
            case Mode::Chord: _detector.set_armed(true); break;
        }
    }
    else if (_mode == Mode::Mono || _mode == Mode::Chord) {
        _stop_recording();
        _set_size();
    }  
};

void Deck::_start_recording() 
{
    _buffer.set_recording(true);
}

void Deck::_stop_recording() 
{
    _detector.set_armed(false);
    _buffer.set_recording(false);
    _record_tempo = _tempo;
    _set_grid(_mode == Mode::Poly);
    _set_size();
    _set_start();
};

void Deck::set_tempo(const float value) 
{
    _tempo = value;
    if (_generator.is_speed_mode(SpeedMode::Digital) && _record_tempo > 0) {
        _generator.set_speed(value / _record_tempo);
    }
};

// Start //////////////////////////////////////////
float Deck::norm_start() const { 
    if (_buffer.is_empty()) return 0.f;
    return _generator.start() / _buffer.window_size();
}
void Deck::set_start(const float val)
{
    _norm_start = val;
    _set_start();
}
void Deck::_set_start() 
{
    switch (_mode) {
        case Mode::Chord: _drifter.set_start(_norm_start); break;
        default: _generator.set_start(_norm_start);
    }
}
void Deck::set_start_mod_on(const bool on)
{
    if (_start_mod_on && !on) start_mod_in(0);
    _start_mod_on = on;
}
void Deck::start_mod_in(const float val)
{
    if (!_start_mod_on) return;
    auto norm_start_mod = std::abs(val) < 0.01 ? 0 : val;
    switch (_mode) {
        case Mode::Chord:
            _drifter.set_start_offset(norm_start_mod); 
            break;
        default: _generator.set_start_offset(norm_start_mod);
    }
}

// Length /////////////////////////////////////////
float Deck::norm_size(const bool incl_mod) const {
    if (_buffer.is_empty()) return 0.f;
    switch (_mode) {
        case Mode::Poly: 
            if (incl_mod) return static_cast<float>(_loop_ticks) / _max_loop_ticks;
            else return std::round(std::max(_norm_size * _max_loop_ticks, 1.f)) / _max_loop_ticks;
        
        default: 
            auto size = _norm_size * _norm_size;
            return incl_mod ? size + _norm_size_mod : size;
    }
}
void Deck::set_size(const float norm_size) 
{
    _norm_size = std::clamp(norm_size, 0.f, 1.f);
    _set_size();
};
void Deck::_set_size()
{
    switch (_mode) {
        case Mode::Mono:
            _generator.set_size(_norm_size);
            break;

        case Mode::Poly: {
            _quantize_loop(_norm_size);
            _generator.set_size(std::max(_norm_size, norm_size(false)));
            break;
        }

        case Mode::Chord: 
            _drifter.set_size(_norm_size); 
            break;
    }
}
void Deck::set_size_mod_on(const bool on) 
{ 
    if (_size_mod_on && !on) size_mod_in(0);
    _size_mod_on = on;
}
void Deck::size_mod_in(const float val) 
{
    if (!_size_mod_on) return;
    _norm_size_mod = std::abs(val) < 0.01 ? 0 : val;
    switch (_mode) {
        case Mode::Mono:
            _generator.set_size_offset(_norm_size_mod);    
            break;

        case Mode::Poly:
            _generator.set_size_offset(_norm_size_mod);
            _quantize_loop(std::clamp(_norm_size + _norm_size_mod, 0.f, 1.f));
            break;

        case Mode::Chord:
            _drifter.set_size_offset(_norm_size_mod);
            break;
    }
}

void Deck::set_reverse(const bool val) {
    _generator.set_reverse(val);
    if (_mode == Mode::Poly) {
        _loop_tick_count = _loop_ticks - _loop_tick_count;
    }
}

float Deck::norm_playhead_at(const uint8_t idx) const
{
    if (_buffer.is_empty()) return 0.f;
    return _generator.playhead_at(idx) / _buffer.window_size();
}

void Deck::_quantize_loop(const float norm_size) 
{
    if (_max_loop_ticks <= 0) return;
    auto loop_ticks = static_cast<int16_t>(std::round(norm_size * _max_loop_ticks));
    loop_ticks = std::min(_max_loop_ticks, loop_ticks);
    if (!is_recording() && loop_ticks == _max_loop_ticks && _loop_ticks < _max_loop_ticks) {
        _adjust_count = true;
    }
    _loop_ticks = loop_ticks;
}

void Deck::_resolve_playhead() 
{
    auto count = _max_loop_ticks * static_cast<float>(_buffer.read_head()) / static_cast<float>(_buffer.window_size());
    _loop_tick_count = count;
    _through_loop_ticks = count;
}

void Deck::tick(const bool common_tick, const bool quarter) 
{
    if (common_tick && quarter) {
        switch (_mode) {
            case Mode::Poly:
                _clock_recording();
                _play_if_pending();
                break;

            default:
                if (!_track.is_empty()) _play_if_pending();
        }
    }

    auto track_tick = false;
    if (_pattern_divider.tick()) {
        _track.tick();
        track_tick = true;
    }
    
    auto e = _internal_event(common_tick, track_tick);
    if (e != nullptr && e->on) {
        if (_dispatcher.is_holding()) {
            _dispatcher.release_holding();
        }
        _dispatcher.event_on(e);
    }
}

void Deck::_clock_recording() 
{
    if (is_recording()) {
        if (!is_armed()) {
            _stop_recording();
        }
        else if (_is_record_queued) {
            _is_cut_queued = true;
            _set_grid();
            _set_size();
            _is_record_queued = false;
        }    
    }
    else if (_is_record_queued) {
        _max_loop_ticks = 0;
        _buffer.set_recording(true);
        _is_record_queued = false;
    }
};

void Deck::_set_grid(const bool round) 
{
    auto ticks = _buffer.window_size() * _tempo / 720000.f; //4PPQN
    _max_loop_ticks = round ? std::round(ticks) : ticks;
    _loop_tick_count = -1;
    _through_loop_ticks = -1;
    _generator.auto_slice(_start_step_kof / _record_tempo, _max_loop_ticks / 2); //_max_loop_ticks are in 16ths
}

void Deck::toggle_play() 
{
    if (!_is_playing) {
        // Several times I've noticed I accidentally tap play to end sequence recording
        // this is to accomodate for such case - it's going to stop recording.
        if (_track.is_recording()) {
            _track.set_recording(false);
        }
        _track.rewind();

        if (_buffer.is_empty()) {
            return;
        }

        if (!_track.is_empty() || _mode == Mode::Poly) {
            _is_play_queued = true;
            return;
        }
    }
    
    if (!is_overdubbing()) {
        _is_playing = !_is_playing;
        if (_is_playing) {
            _do_play();
        }
        else {
            _loop_tick_count = -1;
            _through_loop_ticks = -1;
            _dispatcher.all_off();
            _track.stop();
        }
    }
};
void Deck::_play_if_pending()
{
    if (_is_play_queued) {
        _is_playing = true;
        _do_play();
        _is_play_queued = false;
    }
};

void Deck::_do_play() {
    if (is_overdubbing()) { // playing + recording
        _set_buf_armed(false);
    }

    if (!_track.is_empty()) {
        // going to be triggered from _internal_event
        return;
    }

    Event e;
    switch (_mode) {
        case Mode::Mono:
            e = make_event();
            _dispatcher.event_on(&e);    
            break;

        case Mode::Poly: 
            // going to be triggered from _internal_event
            break;

        case Mode::Chord:
            e = make_event();
            _drifter.layer(&e);
            break;
    }
};

void Deck::set_inout_mix(const float val) {
    _in_out_mix = std::clamp(val * 1.03f, 0.f, 1.f);
}
void Deck::inout_mix_mod_in(const float val) { 
    if (std::abs(val) < 0.01) _in_out_mix_offset = 0;
    else _in_out_mix_offset = val;
}
void Deck::_resolve_in_out_mix() {
    _inout_mix.SetStage(std::clamp(_in_out_mix + _in_out_mix_offset, 0.f, 1.f));
}

void Deck::set_feedback(const float value) { 
    if (!_destructive_overdub && is_overdubbing()) {
        auto val = std::clamp(value * 1.05f, 0.f, 1.f);
        _buffer.set_feedback(val);
    }
    else {
        _buffer.set_feedback(0.f);
    }
}

///////////////////////////////////////////////////////////////////////////////////
// PROCESS ////////////////////////////////////////////////////////////////////////

void Deck::process_out(const float in0, const float in1, float& out0, float& out1, float& fb0, float& fb1) 
{
    float bus[2] = { 0.f, 0.f};

    if (_is_cut_queued && _is_playing) {
        _is_cut_queued = false;
        _buffer.cut();
    }

    _generator.process(bus[0], bus[1]);

    // TODO: move this out of deck
    _engine.Process(in0, bus[0], bus[1]);

    _resolve_in_out_mix();
    _inout_mix.Process(in0, in1, bus[0], bus[1], out0, out1);

    fb0 = bus[0];
    fb1 = bus[1];


    _fx.process(out0, out1);

};

void Deck::process_in(const float in0, const float in1, const float fb0, const float fb1)
{
    auto src0 = in0;
    auto src1 = in1;
    if (_detector.is_active()) {
        _detector.process(in0, in1, src0, src1);
        if (_detector.is_open()) {
            _start_recording();
        }
    }

    if (_destructive_overdub && is_overdubbing()) {
        src0 = fb0;
        src1 = fb1;
    }

    _buffer.write(src0, src1);
}

///////////////////////////////////////////////////////////////////////////////////
// SCHEDULING /////////////////////////////////////////////////////////////////////

const Event* Deck::_internal_event(const bool common_tick, const bool track_tick) 
{
    if (!_is_playing) return nullptr;

    // Retrigger ////////////////////////////////////
    Event* event = nullptr;
    if (track_tick) event = _track.event();

    // Clocked //////////////////////////////////////
    if (_mode == Mode::Poly && common_tick) {
        if (++_through_loop_ticks >= _max_loop_ticks) {
            _through_loop_ticks = 0;
        }
        auto kickstart = _loop_tick_count < 0;
        if (_adjust_count) {
            _loop_tick_count = _through_loop_ticks;
            _adjust_count = false;
        }
        else {
            _loop_tick_count++;
        }
        if (_loop_tick_count >= _loop_ticks || kickstart) {
            _loop_tick_count = 0;
            if (_track.is_empty()) {
                static Event e = make_event();
                e.hold = true;
                event = &e;
            }
        }
    }

    return event;
    ////////////////////////////////////////////////////
};

void Deck::_on_vox_stop(const uint8_t vox_idx) 
{
    if (!_is_playing) return;
    Event e;
    switch (_mode) {
        case Mode::Mono:
            e = make_event();
            _dispatcher.event_on(&e);
            break;
        
        case Mode::Poly: break;

        case Mode::Chord:
            e = make_event();
            _drifter.layer(&e, vox_idx);
            break;
    }
};

void Deck::_on_dispatcher_event_on(const uint8_t vox_idx, const Event* event) 
{
    _generator.trigger(vox_idx, event);
};

void Deck::_on_dispatcher_event_off(const uint8_t vox_idx) 
{
    if (_mode != Mode::Chord) {
        _generator.stop(vox_idx);
    }
};

///////////////////////////////////////////////////////////////////////////////////
