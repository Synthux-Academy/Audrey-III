#pragma once

#include <array>
#include <functional>

#include "window.h"
#include "buffer.h"  
#include "adenv.h"
#include "xfade.h"
#include "config.h"
#include "nocopy.h"
#include "expose.h"

namespace spotykach {

enum class SpeedMode: uint8_t {
  Tape, //speed and pitch at once
  Digital //speed and pitch independent
};

class Vox {
  public:
    Vox():
    _buffer             { nullptr },
    _on_stop            { nullptr },
    _fade_curve         { Hann<kSliceSlope>::curve },
    _att                { 1.f },
    _playhead_shift     { 0.f },
    _playhead_increment { 1.f },
    _start              { 0.f },
    _size               { kSliceMinSize },
    _slope_counter      { 0 },
    _speed_mode         { SpeedMode::Tape },
    _state              { State::idle },
    _is_reverse         { false },
    _is_sustain         { false }
    {};

    void init(Buffer* buffer, const uint8_t vox_idx) {
        _buffer = buffer;
        _vox_idx = vox_idx;
        _xfade.SetStage(.5f);
    }

    uint8_t idx() { return _vox_idx; }

    void trigger(const bool sustain = false) {
      _is_sustain = sustain;

      if (_state == State::idle) {
        _do_trigger();
      }
      else {
        _is_pending = true;
        _decay();
      }
    }

    void stop() {
        _decay();
    }

    void _decay() {
      if (_state != State::decay && _state != State::idle) {
        _state = State::decay;
      }
    }

    void process(float& out0, float& out1) {
      out0 = 0.f;
      out1 = 0.f;
      _att = _fade_curve[_slope_counter];
      switch (_state) {
        case State::idle: return;
        case State::attack:
          if (++_slope_counter == kSliceSlope - 1) {
            _state = State::sustain;
          }
          break;

        case State::decay:
          if (--_slope_counter <= 0) {
            _stop();
            return;
          }
          break;

        case State::sustain:
          for (auto& w: _wins) {
            if (!w.is_active()) continue;
            
            auto play_head = _speed_mode == SpeedMode::Tape ? w.play_head() : w.steady_playhead();
            if (!_is_sustain && play_head >= _decay_start) { 
              _decay();
              _notify_stop = true;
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
        _att *= _env.process(_envelope_increment);
        out0 *= _att;
        out1 *= _att;
        // _xfade.Process(out0, 0, 0, out1, out0, out1);
      }
    }

    bool is_playing() const
    {
      return _state != State::idle;
    }

    float playhead() const
    { 
      for (auto& w : _wins) {
        if (w.is_active()) return w.readhead();
      } 
      return 0.f;
    }

    float envelope() const
    {
      return is_playing() ? _att : -1.f;
    }

    void set_on_stop(std::function<void(const uint8_t)>&& on_stop) { _on_stop = on_stop; }

    void set_speed_mode(const SpeedMode mode) { _speed_mode = mode; }

    void set_playhead_increment(const float value) 
    { 
      for (auto& w: _wins) w.set_increment(value);
      _playhead_increment = value; 
      _window_margin = kWindowSize * _playhead_increment;
      _set_decay_start();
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
        for (auto& w: _wins) w.set_reverse(_is_reverse);
      }
    }

    void set_start(const float value) 
    { 
      _start = value; 
    }

    void set_size(const int32_t size) 
    {
      if (_last_window) return;
      _size = size;
      _env.set_length(size);
      _set_decay_start();
    }

    void set_shape(const float shape) 
    {
      _env.set_shape(shape);
    }

    void set_pan(const float pan)
    {
      _xfade.SetStage(pan);
    }

private:
    NOCOPY(Vox)

    void _activate(float playhead, const bool is_first = false) 
    {
      for (auto& w: _wins) {
          if (!w.is_active()) {
              std::bitset<Window::Position::options> position;
              if (is_first) {
                position.set(Window::Position::start);
              }
              if (playhead >= static_cast<float>(_size) - _window_margin) {
                position.set(Window::Position::end);
                _last_window = true;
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
                _start, 
                _size);
              
              return;
          }
      }
    }

    void _do_trigger() 
    {
      _slope_counter = 0;
      _activate(0, true);
      _env.trigger();
      _state = State::attack;
    }

    void _set_decay_start() {
      auto decay_length = kSliceSlope * _playhead_increment;
      if (decay_length < _size) {
        _decay_start = _size - kSliceSlope * _playhead_increment;
      }
    }

    void _stop() 
    {
      if (_notify_stop && _on_stop != nullptr) {
        _on_stop(_vox_idx);
      }
      _notify_stop = false;
      _state = State::idle;
      _last_window = false;
      _env.reset();
      _xfade.SetStage(.5f);
      for (auto& w: _wins) w.deactivate();
      if (_is_pending) {
        _do_trigger();
        _is_pending = false;
      }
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
    XFade _xfade;
    Buffer* _buffer;
    std::array<Window, 2> _wins;
    std::function<void(const uint8_t)> _on_stop;
    const std::array<float, kSliceSlope>& _fade_curve;

    float _att;
    float _playhead_shift;
    float _playhead_increment;
    float _playhead_increment_offset;
    float _envelope_increment;
    float _window_margin;
    float _start;
    float _start_offset;
    int32_t _size;
    int32_t _size_offset;
    float _decay_start;
    int32_t _slope_counter;
    SpeedMode _speed_mode;
    State _state;
    uint8_t _vox_idx;
    bool _is_reverse;
    bool _is_sustain;
    bool _is_pending;
    bool _notify_stop;
    bool _last_window;
};

};
