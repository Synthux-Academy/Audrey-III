#pragma once

#ifndef SLICE_H
#define SLICE_H

#include <array>
#include "window.h"
#include "buffer.h"
#include "adenv.h"
#include "config.h"
#include "../nocopy.h"
#include "../expose.h"

namespace spotykach {

enum class SpeedMode: uint8_t {
  tape, //speed and pitch at once
  digital //speed and pitch independent
};

class Slice {
  public:
    int ref; //for conditional logging

    static constexpr size_t kMaxFixedLength = 96000; //2.0s @ 48K
    static constexpr size_t kMinLength = 2 * kWindowSize;

    Slice():
    _buffer             { nullptr },
    _on_will_stop       { nullptr },
    _playhead_shift     { 0.f },
    _playhead_increment { 1.f },
    _margin             { 2 * kWindowSlope },
    _start              { 0 },
    _length             { kMinLength },
    _stop_counter       { 0 },
    _direction          { Direction::fwd },
    _speed_mode         { SpeedMode::tape },
    _state              { State::idle }
    {}

    void init(Buffer* buffer) {
        _buffer = buffer;
    }

    void trigger() {
      if (_state == State::idle) {
        _state = State::playing;
        auto start = _direction == Direction::fwd ? 0 : _length - 1;
        _activate(start);
        _env.trigger();
      }
    }

    void stop() {
      if (_state == State::playing) {
        _state = State::stopping;
        _stop_counter = kWindowSlope - 1;
        if (_on_will_stop != nullptr) _on_will_stop();
      }
    }

    void process(float& out0, float& out1) {
      out0 = 0.f;
      out1 = 0.f;
      auto att = 1.f;

      switch (_state) {
        case State::idle: return;
        case State::stopping:
          //att = Hann<kWindowSlope>::curve[_stop_counter];
          if (--_stop_counter == 0) {
            _hard_stop();
            return;
          }
          break;
        default:
          auto stop_position = _length - _margin;
          for (auto& w: _wins) {
            if (!w.is_active()) continue;
            if (w.is_done()) {
              bool should_stop = false;
              auto play_head = _speed_mode == SpeedMode::tape ? w.play_head() : w.steady_playhead();
              switch (_direction) {
                case Direction::fwd: should_stop = play_head >= stop_position; break;
                case Direction::rev: should_stop = play_head <= _margin; break;
                default: break;
              }
              if (should_stop) { 
                stop();
              }
              else {
                _activate(play_head);
              }
              break;
            }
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
        att *= _env.process(_envelope_increment);
        out0 *= att;
        out1 *= att;
      }
    }

    bool is_playing() {
      return _state != State::idle;
    }

    void set_on_will_stop(std::function<void()>&& on_will_stop) { _on_will_stop = on_will_stop; }

    void set_speed_mode(const SpeedMode mode) { _speed_mode = mode; }

    void set_speed_offset(const float value) { _playhead_increment_offset = value; }

    void set_playhead_increment(const float value) { 
      _playhead_increment = value; 
      _margin = static_cast<size_t>((kWindowSize + 1) * _playhead_increment);
    }

    void set_playhead_shift(const float shift) { _playhead_shift = shift; }

    void set_envelope_increment(const float value) { _envelope_increment = value; }

    void set_reverse(const bool value) { 
      auto direction = value ? Direction::rev : Direction::fwd; 
      if (direction != _direction) {
        _direction = direction;
        _env.inverse_phase();
        if (!value && _state == State::stopping) {
          _state = State::playing;
        }
      }
    }

    void set_start(const size_t value) { _start = value; }

    void set_start_offset(const int32_t value) { _start_offset = value; }

    void set_body(const size_t length, const float shape) {
      _length = length;
      _env.set_shape(shape, length);
    }

private:
    NOCOPY(Slice)

    bool _activate(float playhead) {
      for (auto& w: _wins) {
          if (!w.is_active()) {
              //Initially incrementing one sample at a time in either deirection
              auto increment = _direction == Direction::rev ? -1.f : 1.f;
              
              if (_playhead_shift != 0) {
                // Upon start the first window starts with zero...
                if (playhead != 0) {
                  //... afterwards every window gets shifted by delta
                  playhead += _playhead_shift * increment;
                }
              }
              
              increment *= _playhead_increment + _playhead_increment_offset;

              w.activate(playhead, increment, _start + _start_offset, _length);
              return true;
          }
      }
      return false;
    }

    void _hard_stop() {
      _state = State::idle;
      _env.reset();
      for (auto& w: _wins) w.deactivate();
    }

    enum class State {
      idle,
      playing,
      stopping
    };

    enum class Direction {
      none,
      fwd,
      rev
    };

    ADEnvelope _env;
    Buffer* _buffer;
    std::array<Window, 3> _wins;
    std::function<void()> _on_will_stop;

    float _playhead_shift;
    float _playhead_increment;
    float _playhead_increment_offset;
    float _envelope_increment;
    size_t _margin;
    size_t _start;
    int32_t _start_offset;
    size_t _length;
    size_t _stop_counter;
    Direction _direction;
    SpeedMode _speed_mode;
    State _state;
};

};

#endif
