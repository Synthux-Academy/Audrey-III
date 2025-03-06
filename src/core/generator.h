#pragma once

#ifndef GENERATOR_H
#define GENERATOR_H

#include <array>
#include <functional>
#include "buffer.h"
#include "slice.h"
#include "../nocopy.h"

namespace spotykach {

class Generator {
public:
  Generator();
  ~Generator() {};

  uint8_t ref;

  void init(Buffer*);

  void set_position(const float);

  void set_pos_mod_amnt(const float);
  
  void mod_in(const float);

  uint8_t retrigger() const { return _retrig; };
  void set_retrigger(const uint8_t);

  void set_body(const float length, const float shape);

  void process_body();

  void set_pitch(const float);

  bool set_speed(const float);

  bool is_speed_mode(const SpeedMode mode) const { return _speed_mode == mode; }
  void set_speed_mode(const SpeedMode);

  void set_speed_mod_amnt(const float);

  bool is_reverse() const { return _reverse; }

  void set_reverse(bool);

  void set_fixed_length(const bool val) { _fixed_length = val; }

  bool activate();

  void stop(const bool one);

  void set_on_slice_will_stop(std::function<void()>&&);

  void process(float& out0, float& out1);

private:
  NOCOPY(Generator)

  Buffer* _buffer;
  std::array<Slice, 4> _slices;
  size_t _length;
  size_t _position;
  int32_t _retrig_offset;
  int32_t _pos_offset;

  float _increment;
  float _target_increment;

  float _norm_length;
  float _norm_shape;
  float _pos_mod_amnt;
  float _speed;
  float _speed_mod_amnt;
  float _speed_offset;
  SpeedMode _speed_mode;

  bool _reverse;
  bool _fixed_length;
  uint8_t _retrig;
  uint8_t _retrig_cnt;
};
};

#endif
