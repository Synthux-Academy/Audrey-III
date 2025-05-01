#pragma once

#include <array>
#include <bitset>
#include <functional>
#include "buffer.h"
#include "slice.h"
#include "event.h"
#include "../nocopy.h"

namespace spotykach {

class Generator {
public:
  enum Param {
    Start,
    Speed,
    Count
  };

  enum class ModDestination: uint8_t {
    start,
    size,
    both
  };

  static constexpr uint8_t kSlicesCount = 4;

  Generator();
  ~Generator() = default;

  uint8_t ref;

  void init(Buffer*);

  void set_start(const float, const bool snap = false);
  float start() { return static_cast<float>(_start); }

  void set_start_mod_amnt(const float);

  void set_snap_step(const float value) { _snap_step = value; }

  void pos_size_mod_in(const float);
  void pitch_speed_mod_in(const float value) { 
    _speed_mod_offset = value; 
    if (ref == 1) {
      // Expose::values().so_a = value;
      _speed_mod_offset += 0.00978;
    }
    else {
      _speed_mod_offset += 0.01354;
      // Expose::values().so_b = value;
    }
  }
  void set_pos_size_mod_destination(const ModDestination val) { _pos_size_mod_dest = val; }

  uint8_t shift() const { return _shift; };
  void set_shift(const uint8_t);
  
  void set_length(const float, const bool);
  
  void set_shape(const float);

  void set_pitch(const float);
  void apply_pitch() { set_pitch(_norm_pitch_speed); }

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

  void trigger(const uint8_t vox_idx, const Event* event);

  void stop(uint8_t slice_idx);
  void set_on_slice_will_stop(std::function<void(const bool, const uint8_t)>&&);

  void process(float& out0, float& out1);

private:
  NOCOPY(Generator)

  int32_t _get_start_offset();
  void _resolve_length(const bool snap = false);

  Buffer* _buffer;
  std::array<Slice, kSlicesCount> _slices;

  float _start;
  float _start_mod_offset;

  float _norm_length;
  float _length_mod_offset;
  size_t _length;

  size_t _snap_step;

  float _norm_pitch_speed;

  float _increment;
  float _target_increment;

  float _speed;
  float _speed_mod_offset;

  int32_t _shift_offset;
  int32_t _start_offset;

  ModDestination _pos_size_mod_dest;

  SpeedMode _speed_mode;

  uint8_t _shift;
  uint8_t _shift_cnt;

  bool _reverse;
  bool _discrete_param;
};
};
