#pragma once

#include <array>
#include <functional>

#include "window.h"
#include "buffer.h"
#include "adenv.h"
#include "config.h"
#include "../nocopy.h"
#include "../expose.h"

namespace spotykach {

enum class SpeedMode: uint8_t {
  Tape, //speed and pitch at once
  Digital //speed and pitch independent
};

class Slice {
  public:
    static constexpr size_t kMinLength = kWindowSize;

    Slice():
    _buffer             { nullptr },
    _on_will_stop       { nullptr },
    _fade_curve         { Hann<kSliceSlope>::curve },
    _playhead_shift     { 0.f },
    _playhead_increment { 1.f },
    _margin             { 2.f * kWindowSlope },
    _start              { 0.f },
    _start_offset       { 0.f },
    _length             { kMinLength },
    _slope_counter      { 0 },
    _speed_mode         { SpeedMode::Tape },
    _state              { State::idle },
    _is_reverse         { false },
    _is_one_shot        { false },
    _ignore_length      { false },
    _wrap               { false }
    {};

    void init(Buffer* buffer, const uint8_t vox_idx) {
        _buffer = buffer;
        _vox_idx = vox_idx;
    }

    uint8_t idx() { return _vox_idx; }

    void trigger(const bool one_shot = false, const bool wrap = false) {
      _is_one_shot = one_shot;
      _wrap = wrap;

      if (_state == State::idle) {
        _do_trigger();
      }
      else {
        _is_pending = true;
        _decay(false);
      }
    }

    void stop() {
      if (_wrap) {
        _stop();
      }
      else {
        _decay(false);
      }
    }

    void _decay(const bool notify) {
      if (_state != State::decay && _state != State::idle) {
        _state = State::decay;
        if (notify && _on_will_stop != nullptr) {
          _on_will_stop(_is_one_shot, _vox_idx);
        }
      }
      else {
        volatile auto a = 1;
        a++;
        return;
      }
    }

    void process(float& out0, float& out1) {
      out0 = 0.f;
      out1 = 0.f;
      auto att = _wrap ? 1.f : _fade_curve[_slope_counter];
      switch (_state) {
        case State::idle: return;
        case State::attack: 
          if (_wrap && _slope_counter == 0) {
            _buffer->wrap();
          }
          if (++_slope_counter == kSliceSlope - 1) {
            _state = State::sustain;
          }
          break;

        case State::decay:
          if (--_slope_counter == 0) {
            _stop();
            return;
          }
          break;

        case State::sustain:
          for (auto& w: _wins) {
            if (!w.is_active()) continue;
            
            auto play_head = _speed_mode == SpeedMode::Tape ? w.play_head() : w.steady_playhead();
            if (play_head >= _stop_position) { 
              _decay(true);
            }

            if (w.is_done()) {
              _activate(play_head);
            }
            
            break;
          }
      }

      auto w_out0 = 0.f;
      auto w_out1 = 0.f;
      if (_playhead_increment > 0) {
        for (auto& w: _wins) {
            if (!w.is_active()) continue;
            w_out0 = 0.f;
            w_out1 = 0.f;
            w.process(_buffer, w_out0, w_out1);
            out0 += w_out0;
            out1 += w_out1;
        }
        //att *= _env.process(_envelope_increment);
        out0 *= att;
        out1 *= att;
      }
    }

    bool is_playing() 
    {
      return _state != State::idle;
    }

    void set_on_will_stop(std::function<void(const bool, const uint8_t)>&& on_will_stop) { _on_will_stop = on_will_stop; }

    void set_speed_mode(const SpeedMode mode) { _speed_mode = mode; }

    void set_playhead_increment(const float value) 
    { 
      for (auto& w: _wins) w.set_increment(value);
      _playhead_increment = value; 
      _window_margin = kWindowSize * _playhead_increment;
      _calculate_stop();
    }

    void set_playhead_increment_offset(const float value) { _playhead_increment_offset = value; }

    void set_playhead_shift(const float shift) { _playhead_shift = shift; }

    void set_envelope_increment(const float value) { _envelope_increment = value; }

    void set_reverse(const bool value) 
    { 
      if (value != _is_reverse) {
        _is_reverse = value;
        if (!value && _state == State::decay) {
          _state = State::sustain;
        }
      }
    }

    void set_start(const float value) 
    { 
      _start = value; 
    }

    void set_start_offset(const float value) 
    { 
      _start_offset = value; 
    }

    void set_length(const size_t length) {
      if (_ignore_length) return;
      _length = length;
      _env.set_length(length);
      _calculate_stop();
    }

    void set_shape(const float shape) {
      _env.set_shape(shape);
    }

private:
    NOCOPY(Slice)

    bool _activate(float playhead, const bool is_first = false) {
      for (auto& w: _wins) {
          if (!w.is_active()) {
              std::bitset<Window::Position::options> position;
              if (is_first) {
                position.set(Window::Position::start);
              }
              if (playhead >= _length - _window_margin) {
                position.set(Window::Position::end);
                _ignore_length = !is_first;
              }
              w.set_position(position);

              // Upon start the first window starts with zero...
              if (_playhead_shift != 0 && playhead != 0) {
                  //... afterwards every window gets shifted by delta
                  if (_is_reverse) playhead -= _playhead_shift;
                  else playhead += _playhead_shift;
              }

              w.activate(
                playhead, 
                _playhead_increment + _playhead_increment_offset, 
                _start + _start_offset, 
                _length, 
                _is_reverse);
              
              return true;
          }
      }
      return false;
    }

    void _do_trigger() {
      _slope_counter = 0;
      _activate(0, true);
      _env.trigger();
      _state = State::attack;
    }

    void _stop() {
      _state = State::idle;
      _env.reset();
      _ignore_length = false;
      for (auto& w: _wins) w.deactivate();
      if (_is_pending) {
        _do_trigger();
        _is_pending = false;
      }
    }

    void _calculate_stop() {
      _stop_position = _length - kSliceSlope * _playhead_increment;
    }

    enum class State {
      idle,
      attack,
      sustain,
      decay
    };

    enum class Direction {
      none,
      fwd,
      rev
    };

    ADEnvelope _env;
    Buffer* _buffer;
    std::array<Window, 2> _wins;
    std::function<void(const bool, const uint8_t)> _on_will_stop;
    const std::array<float, kSliceSlope>& _fade_curve;

    float _playhead_shift;
    float _playhead_increment;
    float _playhead_increment_offset;
    float _envelope_increment;
    float _margin;
    float _window_margin;
    float _start;
    float _start_offset;
    size_t _length;
    size_t _stop_position;
    int16_t _slope_counter;
    SpeedMode _speed_mode;
    State _state;
    uint8_t _vox_idx;
    bool _is_reverse;
    bool _is_one_shot;
    bool _is_pending;
    bool _ignore_length;
    bool _wrap;
};

};

