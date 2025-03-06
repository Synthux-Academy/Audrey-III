#include "deck.h"
#include "ppqn.h"
#include <functional>

#include "../expose.h"

using namespace spotykach;

Deck::Deck():
_pattern_divider     { Divider(kPPQN) },
_mode                { Mode::Loop }
{
    auto ml = Mode::Loop;
    _straight_index[ml] = 0;
    _straight_index[ml] = 0;
    _euclid_index[ml] = std::min(_euclid_onsets.size(), size_t(1));
    _euclid_index[ml] = std::min(_euclid_onsets.size(), size_t(2));
    _last_euclid[ml] = false;
    _last_euclid[ml] = false;

    auto ms = Mode::Slice;
    _euclid_index[ms] = std::min(_euclid_onsets.size(), size_t(1));
    _euclid_index[ms] = std::min(_euclid_onsets.size(), size_t(2));
    _last_euclid[ms] = true;
    _last_euclid[ms] = true;

    _pattern.set_onsets(_straight_onsets[_straight_index[Mode::Loop]]);
    _pattern.set_onsets(_straight_onsets[_straight_index[Mode::Loop]]);
};

void Deck::init(float **buf_a, float **buf_b, const size_t size) {
    _buffer.init(buf_a, buf_b, size);
    _generator.init(&_buffer);
    _generator.ref = ref;

    for (auto& f: _fltr) {
        f.Init(48000);
        f.SetDrive(0.3f);
        f.SetFreq(12000.f);
        f.SetRes(0.f);
    }
    

    using namespace std::placeholders;

    auto on_slice_will_stop = std::bind(&Deck::_on_slice_will_stop, this);
    _generator.set_on_slice_will_stop(on_slice_will_stop);
};

void Deck::set_mode(const Mode new_mode) {
    if (new_mode == _mode) return;

    uint8_t idx;
    if (_last_euclid[new_mode]) {
        idx = _euclid_index[new_mode];
        _pattern.set_onsets(_euclid_onsets[idx]);
    }
    else {
        idx = _straight_index[new_mode];
        _pattern.set_onsets(_straight_onsets[idx]);
    }

    if (new_mode == Mode::Delay) {
        _buffer.set_is_flex_length(true);
        _buffer.set_recording(true);
        
        _generator.set_position(0);
        _generator.set_pos_mod_amnt(0);
        _generator.set_fixed_length(true);
        
        _is_playing = true;
    }
    else if (_mode == Mode::Delay) {
        _buffer.set_is_flex_length(false);
        _buffer.set_recording(false);

        _generator.set_fixed_length(false);
    }

    _mode = new_mode;
    _trigger_free_loop();
};

void Deck::toggle_straight() {
    auto idx = _straight_index[_mode];
    if (_last_euclid[_mode]) _last_euclid[_mode] = false;
    else if (idx == _straight_onsets.size()-1) idx = 0; 
    else idx++;
    _pattern.set_onsets(_straight_onsets[idx]);
    _straight_index[_mode] = idx;
};

void Deck::toggle_euclid() {
    auto idx = _euclid_index[_mode];
    if (!_last_euclid[_mode]) _last_euclid[_mode] = true;    
    else if (idx == _straight_onsets.size()-1) idx = 0; 
    else idx++;
    _pattern.set_onsets(_euclid_onsets[idx]);
    _euclid_index[_mode] = idx;
};

void Deck::plus_retrigger() {
    auto r = _generator.retrigger(); 
    if (r < 8) _generator.set_retrigger(r + 1);
};

void Deck::minus_retrigger() { 
    auto r = _generator.retrigger();
    if (r > 0) _generator.set_retrigger(r - 1);
};

void Deck::set_armed(const bool on) {
    if (on == _is_armed) return;
    _is_armed = on;
    if (on && !_is_playing) { _buffer.shift_window(); }
    if (!_is_clocked) { 
        _detector.set_armed(on); 
    }
};

void Deck::set_tempo(const float value) {
    _tempo = value;
    if (_generator.is_speed_mode(SpeedMode::digital) && _record_tempo > 0) {
        _generator.set_speed(.5f * value / _record_tempo);
    }
};

void Deck::set_clocked_length(const float norm_length) {
    auto max_length = _max_loop_ticks;
    auto length = static_cast<uint16_t>(norm_length * max_length);
    if (max_length > 0) length = std::max(uint16_t(1), length);
    if (!is_recording() && length == max_length && _loop_ticks < max_length) {
        _adjust_count = true;
    }
    _loop_ticks = length;
};

void Deck::set_clocked(const bool on) { 
    if (on == _is_clocked) return;
    if (on) {
        _record_tempo = _tempo;
        _max_loop_ticks = _ticks_per_buffer();
    }
    _is_clocked = on;
    auto speed_mode = on ? SpeedMode::digital : SpeedMode::tape;
    _generator.set_speed_mode(speed_mode);
};

void Deck::_set_recording(const bool value) {
    if (_mode == Mode::Delay) return;
    auto was_recording = _buffer.is_recording();
    _buffer.set_recording(value);
    if (was_recording && !value) {
        _generator.process_body();
    }
};

void Deck::clock_recording() {
    if (is_recording()) {
        if (!_is_armed) {
            _loop_tick_count = -1;
            _through_loop_ticks = -1;
            _set_recording(false);
            _max_loop_ticks = _ticks_per_buffer();
            _record_tempo = _tempo;
        }
    }
    else if (_is_armed) {
        _max_loop_ticks = 0;
        _set_recording(true);
    }
};

void Deck::toggle_play(const bool is_clock_running) {
    if (_mode == Mode::Delay) return;

    if ((_mode == Mode::Slice || _is_clocked) && !_is_playing && is_clock_running) {
        _is_about_to_play = true;
        return;
    }

    _is_playing = !_is_playing;
    if (_is_playing) {
        if (_mode == Mode::Loop) trigger();
    }
    else {
        stop(false);
        _pattern.reset();
        _loop_tick_count = 0;
        _through_loop_ticks = 0;
    }
};

void Deck::play_if_pending() {
    if (_is_about_to_play) {
        _is_playing = true;
        _is_about_to_play = false;
    }
};

bool Deck::should_trigger(const bool common_tick) {
    if (!_is_playing) return false;
    auto pattern_tick = _pattern_divider.tick() && _pattern.trigger();
    switch (_mode) {
        case Mode::Slice:
            return pattern_tick;

        case Mode::Loop: {
            if (!is_free() && pattern_tick) {
                stop(true);
                return _is_clocked;
            }

            if (!(_is_clocked && common_tick)) return false;
            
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
                stop(true);
                return true;
            }
            return false;
        }

        default: 
            //TODO: handle delay
            return false;
    };
};

void Deck::process(const float in0, const float in1, float& out0, float& out1) {
    float bus[2] = { 0.f, 0.f};
    _generator.process(bus[0], bus[1]);
    if (_mode == Mode::Loop) {
        for (size_t i = 0; i < _fltr.size(); i++) {
            _fltr[i].Process(bus[i]);
            bus[i] = _fltr[i].Low();
        }
    }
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

void Deck::stop(const bool one) {
    _generator.stop(one);   
};

uint16_t Deck::_ticks_per_buffer() {
    auto tick_kof = _tempo / 720000.f; // (bpm * 4 ticks per quarter) / (48000 sample rate * 60sec)
    return static_cast<uint16_t>(_buffer.length() * tick_kof);
};

void Deck::_on_slice_will_stop() {
    if (_active_slices_count > 0) _active_slices_count --;
    if (_mode == Mode::Delay) { 
        _buffer.wrap(); 
    }
    _trigger_free_loop();
};

void Deck::_trigger_free_loop() {
    if (!_is_playing || _active_slices_count > 0) return;
    switch (_mode) {
        case Mode::Delay: { 
            trigger();
            break;
        }
        
        case Mode::Loop: {
            if (!_is_clocked) { 
                trigger();
            }
            break;
        }
        
        default: break; 
    }
};

void Deck::trigger() { 
    if (_generator.activate()) {
        _active_slices_count++;
    }
};
