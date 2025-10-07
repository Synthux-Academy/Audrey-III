#pragma once

#include <array>
#include <functional>

#include "window.h"
#include "buffer.h"  
#include "adenv.h"
#include "xfade.h"
#include "config.h"
#include "nocopy.h"

namespace spotykach {

enum class SpeedMode: uint8_t {
  Tape, //speed and pitch at once
  Digital //speed and pitch independent
};

class Vox {
public:
  Vox();
  ~Vox() = default;

  void init(Buffer* buffer, const uint8_t vox_idx);

  uint8_t idx() { return _vox_idx; }

  void trigger(const bool sustain = false);

  void stop();

  void process(float& out0, float& out1);

  bool is_playing() const { return _state != State::idle; }

  float playhead() const;

  float envelope() const;

  void set_on_stop(std::function<void(const uint8_t)>&& on_stop) { _on_stop = on_stop; }

  void set_speed_mode(const SpeedMode mode) { _speed_mode = mode; }

  void set_playhead_increment(const float value);

  void set_playhead_increment_offset(const float value) { _playhead_increment_offset = value; }

  void set_playhead_shift(const float shift) { _playhead_shift = shift; }

  void set_envelope_increment(const float value) { _envelope_increment = value; }

  void set_reverse(const bool value);

  void set_start(const float value) { _start = value; }
  
  void set_size(const int32_t size);

  void set_shape(const float shape);

  void set_pan(const float pan);

private:
    NOCOPY(Vox)

    void _activate(float playhead, const bool is_first = false);

    void _do_trigger();

    void _set_decay_start();

    void _decay();

    void _stop();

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
