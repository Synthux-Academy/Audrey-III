#pragma once

#include <array>
#include <bitset>
#include <functional>
#include "buffer.h"
#include "slice.h"
#include "event.h"
#include "nocopy.h"

namespace spotykach {

class Generator {

friend class Deck;

public:
  enum Param {
    Start,
    Speed,
    Count
  };

  static constexpr uint8_t kSlicesCount = 4;

  Generator();
  ~Generator() = default;

  uint8_t ref;

  void init(Buffer*);

  void set_start(const float, const bool snap = false);
  float start() { return static_cast<float>(_start); }
  void start_mod_in(const float);
  void set_start_mod_on(const bool on) 
  {
    _start_mod_on = on;
    if (!on) _start_mod_offset = 0.f;
  }
  
  void pitch_speed_mod_in(const float value);
  
  void set_shape(const float);

  void set_pitch(const float);

  bool set_speed(const float);
  void apply_speed() { set_speed(_norm_pitch_speed); }

  // If set to true, start, size and pitch are applied 
  // once at the beginning of the slice
  void set_discrete_param(const bool value) { _discrete_param = value; }

  float increment() const { return _increment; }

  bool is_speed_mode(const SpeedMode mode) const { return _speed_mode == mode; }
  void set_speed_mode(const SpeedMode);

  bool is_reverse() const { return _reverse; }
  void set_reverse(const bool);

  void stop(uint8_t slice_idx);
  void set_on_slice_stop(std::function<void(const uint8_t)>&&);

  void process(float& out0, float& out1);

protected:
  void set_length(float, const bool);
  void set_snap_step(const float value) { _snap_step = value; }
  void apply_pitch() { set_pitch(_norm_pitch_speed); }
  void trigger(const uint8_t vox_idx, const Event* event, const bool ignore_start);

private:
  NOCOPY(Generator)

  int32_t _start_offset();

  Buffer* _buffer;
  std::array<Slice, kSlicesCount> _slices;

  float _start;
  float _start_mod_offset;

  size_t _length;
  
  size_t _snap_step;

  float _norm_pitch_speed;

  float _increment;
  float _target_increment;

  float _speed;
  float _speed_mod_offset;

  SpeedMode _speed_mode;

  bool _reverse;
  bool _discrete_param;
  bool _start_mod_on;
};
};
