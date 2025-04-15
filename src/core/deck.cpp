#include "deck.h"
#include "ppqn.h"
#include <functional>

#include "../expose.h"

using namespace spotykach;

Event make_event(const bool one_shot = true) {
    Event e;
    std::memset(&e, 0, sizeof(Event));
    e.on = true;
    e.one_shot = one_shot;
    return e;
}

Deck::Deck():
_pattern_divider     { Divider(kPPQN, Every::_32th) },
_drifter             { Drifter(_generator, _dispatcher) },
_tempo               { 0.43f },
_record_tempo        { 0.f },
_loop_tick_count     { 0 },
_max_loop_ticks      { 0 },
_loop_ticks          { 0 },
_through_loop_ticks  { 0 },
_active_slices_count { 0 },
_mode                { Mode::Loop },
_is_armed            { false },
_is_clocked          { false },
_is_about_to_play    { false },
_is_playing          { false },
_adjust_count        { false }
{
    //Because mode is Loop
    _dispatcher.set_mode(DispatcherMode::Mono); 
    _generator.set_discrete_param(false);
    //
};

void Deck::init(const float sample_rate, float **buf_a, float **buf_b, const size_t size) 
{
    _start_step_kof = 15.f * sample_rate;

    _buffer.init(buf_a, buf_b, size);
    _generator.init(&_buffer);
    _generator.ref = ref;

    for (auto& f: _fltr) {
        f.Init(sample_rate);
        f.SetDrive(0.3f);
        f.SetFreq(12000.f);
        f.SetRes(0.f);
    }

    using namespace std::placeholders;

    auto on_slice_will_stop = std::bind(&Deck::_on_slice_will_stop, this, _1, _2);
    _generator.set_on_slice_will_stop(on_slice_will_stop);

    auto on_event_on = std::bind(&Deck::_on_dispatcher_event_on, this, _1, _2);
    _dispatcher.set_on_event_on(on_event_on);

    auto on_event_off = std::bind(&Deck::_on_dispatcher_event_off, this, _1);
    _dispatcher.set_on_event_off(on_event_off);
};

void Deck::set_mode(const Mode new_mode) 
{
    if (new_mode == _mode) return;
    _mode = new_mode;

    switch (_mode) {
        case Mode::Loop:    _dispatcher.set_mode(DispatcherMode::Mono);  break;
        case Mode::Slice:   _dispatcher.set_mode(DispatcherMode::Poly);  break;
        case Mode::Drift:   _dispatcher.set_mode(DispatcherMode::Chord); break;
    }

    _generator.set_discrete_param(_mode == Mode::Slice);

    if (_is_playing && !_is_clocked && _mode != Mode::Slice) {
        auto e = make_event(false);
        _dispatcher.event_on(&e);
    }
};

void Deck::trigger(Event* event, const bool ephemeral) 
{
    if (_track.is_recording() && !ephemeral) {
        if (_mode == Mode::Slice && _track.is_empty()) {
            _dispatcher.all_off();
        }
        _track.add_event(event);
    }
    if (_mode == Mode::Drift) {
        _dispatcher.all_off();
        _drifter.layer(event);
    }
    else {
        //Hold first slice
        auto hold = _is_playing && _track.is_empty();
        _dispatcher.event_on(event, hold); 
    }
};

void Deck::plus_retrigger() 
{
    auto r = _generator.retrigger(); 
    if (r < 8) _generator.set_retrigger(r + 1);
};

void Deck::minus_retrigger() 
{ 
    auto r = _generator.retrigger();
    if (r > 0) _generator.set_retrigger(r - 1);
};

void Deck::set_buf_armed(const bool on) 
{
    if (on == _is_armed) return;
    _is_armed = on;
    if (on && !_is_playing) { _buffer.shift_window(); }
    if (!_is_clocked) { 
        _detector.set_armed(on); 
    }
};

void Deck::set_tempo(const float value) 
{
    _tempo = value;
    if (_generator.is_speed_mode(SpeedMode::digital) && _record_tempo > 0) {
        _generator.set_speed(.5f * value / _record_tempo);
    }
};

void Deck::set_clocked_length(const float norm_length) 
{
    _norm_clocked_length = norm_length;
    if (_max_loop_ticks > 0) _evaluate_clocked_length();
};

void Deck::_evaluate_clocked_length() {
    auto max_length = _max_loop_ticks;
    auto length = static_cast<uint16_t>(_norm_clocked_length * max_length);
    if (max_length > 0) length = std::max(uint16_t(1), length);
    if (!is_buf_recording() && length == max_length && _loop_ticks < max_length) {
        _adjust_count = true;
    }
    _loop_ticks = length;
}

void Deck::set_clocked(const bool on) 
{ 
    if (on == _is_clocked) return;
    if (on) {
        _record_tempo = _tempo;
        _max_loop_ticks = _ticks_per_buffer();
    }
    _is_clocked = on;
    auto speed_mode = on ? SpeedMode::digital : SpeedMode::tape;
    _generator.set_speed_mode(speed_mode);
};

void Deck::_set_recording(const bool value) 
{
    auto was_recording = _buffer.is_recording();
    _buffer.set_recording(value);
    if (was_recording && !value) {
        _generator.process_length();
        _generator.set_snap_step(_start_step_kof / _tempo);
    }
};

void Deck::tick(const bool common_tick) 
{
    if (common_tick) {
        if (is_clocked()) _clock_recording();
        play_if_pending();
    }

    auto track_tick = false;
    if (_pattern_divider.tick()) {
        _track.tick();
        track_tick = true;
    }
    
    auto e = _internal_event(common_tick, track_tick);
    if (e != nullptr && e->on) {
        _dispatcher.event_on(e);
    }
}

void Deck::_clock_recording() 
{
    if (is_buf_recording()) {
        if (!_is_armed) {
            _loop_tick_count = -1;
            _through_loop_ticks = -1;
            _set_recording(false);
            _max_loop_ticks = _ticks_per_buffer();
            _record_tempo = _tempo;
            _evaluate_clocked_length();
        }
    }
    else if (_is_armed) {
        _max_loop_ticks = 0;
        _set_recording(true);
    }
};

void Deck::toggle_play(const bool is_clock_running) 
{
    if (!_is_playing) {
        // Several times I've noticed I accidentally tap play to end sequence recording
        // this is to accomodate for such case - it's going to stop recording.
        if (_track.is_recording()) {
            _track.set_recording(false);
        }
        _track.rewind();

        if (_buffer.is_empty()) return;
        
        if (is_clock_running && (!_track.is_empty() || _is_clocked)) {
            _is_about_to_play = true;
            return;
        }
    }

    _is_playing = !_is_playing;
    if (_is_playing) {
        _do_play();
    }
    else {
        _loop_tick_count = 0;
        _through_loop_ticks = 0;
        _dispatcher.all_off();
        _track.stop();
    }
};

void Deck::play_if_pending() 
{
    if (_is_about_to_play) {
        _is_playing = true;
        _do_play();
        _is_about_to_play = false;
    }
};

void Deck::clear_sequence() {
    _track.set_recording(false);
    _track.clear();
    _dispatcher.all_off();
    if (_mode == Mode::Slice && _is_playing) {
        Event e;
        memset(&e, 0, sizeof(Event));
        e.on = true;
        trigger(&e, true);
    }
}

void Deck::_do_play() {
    Event e = make_event(false);
    switch (_mode) {
        case Mode::Loop: 
            _dispatcher.event_on(&e);    
            break;

        case Mode::Slice:
            if (_track.is_empty()) _dispatcher.event_on(&e, true);
            break;

        case Mode::Drift:
            _drifter.layer(&e);
            break;
    }
};

const Event* Deck::_internal_event(const bool common_tick, const bool track_tick) 
{
    if (!_is_playing) return nullptr;

    // Retrigger ////////////////////////////////////
    Event* event = nullptr;
    if (track_tick) event = _track.event();   
    if (event != nullptr) {
        event->one_shot = _mode == Mode::Slice;
        return event;
    }

    // Clocked //////////////////////////////////////
    if (_is_clocked && common_tick) {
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
            static Event event = make_event();
            return &event;
        }
    }

    return nullptr;
    ////////////////////////////////////////////////////
};

void Deck::process(const float in0, const float in1, float& out0, float& out1) 
{
    float bus[2] = { 0.f, 0.f};
    _generator.process(bus[0], bus[1]);
    if (_mode == Mode::Loop) {
        for (size_t i = 0; i < _fltr.size(); i++) {
            _fltr[i].Process(bus[i]);
            bus[i] = _fltr[i].Low();
        }
    }
    // auto s = _test_osc.process();
    // _inout_mix.Process(s, s, bus[0], bus[1], bus[0], bus[1]);
    _inout_mix.Process(in0, in1, bus[0], bus[1], bus[0], bus[1]);

    auto src0 = bus[0];
    auto src1 = bus[1];
    if (!_is_clocked) {
        _detector.process(bus[0], bus[1], src0, src1);
        _set_recording(_detector.is_open());
    }

    if (_buffer.is_recording()) {
        _buffer.write(src0, src1);
    }

    out0 = bus[0];
    out1 = bus[1];
};

uint16_t Deck::_ticks_per_buffer() 
{
    auto tick_kof = _tempo / 720000.f; // (bpm * 4 ticks per quarter) / (48000 sample rate * 60sec)
    return static_cast<uint16_t>(_buffer.length() * tick_kof);
};

void Deck::_on_slice_will_stop(const bool one_shot, const uint8_t vox_idx) 
{
    if (one_shot) return;
    if (!_is_playing || _is_clocked) return;
    auto e = make_event(false);
    switch (_mode) {
        case Mode::Loop:
            _dispatcher.event_on(&e);
            break;
        
        case Mode::Slice:
            if (_track.is_empty()) _dispatcher.event_on(&e, _dispatcher.is_holding(vox_idx));
            break;

        case Mode::Drift:
            _drifter.layer(&e, vox_idx);
            break;
    }
};

void Deck::_on_dispatcher_event_on(const uint8_t vox_idx, const Event* event) 
{
    _generator.trigger(vox_idx, event);
};

void Deck::_on_dispatcher_event_off(const uint8_t slice_idx) 
{
    _generator.stop(slice_idx);
};
