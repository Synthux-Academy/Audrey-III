#pragma once

#ifndef GENERATOR_H
#define GENERATOR_H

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

  static constexpr uint8_t kSlicesCount = 8;

  Generator();
  ~Generator() = default;

  uint8_t ref;

  void init(Buffer*);

  void set_start(const float);
  float start() { return static_cast<float>(_start); }

  void set_start_mod_amnt(const float);
  
  void mod_in(const float);

  uint8_t retrigger() const { return _retrig; };
  void set_retrigger(const uint8_t);

  void set_layer_body(const uint8_t layer_idx, const float length, const float shape);
  void set_body(const float length, const float shape);

  void process_body();

  void set_pitch(const float);

  bool set_speed(const float);

  void set_discrete_param(const bool value) { _discrete_param = value; }

  float increment() { return _increment; }

  bool is_speed_mode(const SpeedMode mode) const { return _speed_mode == mode; }
  void set_speed_mode(const SpeedMode);

  void set_speed_mod_amnt(const float);

  bool is_reverse() const { return _reverse; }

  void set_reverse(bool);

  void set_fixed_length(const bool val) { _fixed_length = val; }

  bool test_and_drop(const Param);

  void trigger(const uint8_t slice_idx, const Event* event, const uint8_t layer_idx = 0);

  void stop(uint8_t slice_idx);

  void set_on_slice_will_stop(std::function<void(const bool, const uint8_t, const uint8_t)>&&);

  void process(float& out0, float& out1);

private:
  NOCOPY(Generator)

  int32_t _get_start_offset();

  Buffer* _buffer;
  std::array<Slice, kSlicesCount> _slices;

  std::bitset<Param::Count> _change;

  float _start;

  float _increment;
  float _target_increment;

  float _norm_length;
  size_t _length;

  float _norm_shape;
  float _start_mod_amnt;
  float _speed;
  float _speed_mod_amnt;
  float _speed_offset;

  int32_t _retrig_offset;
  int32_t _start_offset;

  SpeedMode _speed_mode;

  bool _reverse;
  bool _fixed_length;
  bool _discrete_param;
  uint8_t _retrig;
  uint8_t _retrig_cnt;
};
};

#endif
