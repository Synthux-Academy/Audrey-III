#pragma once

#include <array>
#include <bitset>
#include <functional>
#include "buffer.h"
#include "vox.h"
#include "event.h"
#include "nocopy.h"

namespace spotykach {

class Generator {

friend class Deck;
friend class Drifter;

public:
  enum Param {
    Start,
    Speed,
    Count
  };

  static constexpr uint8_t kVoxCount = 4;

  Generator();
  ~Generator() = default;

  uint8_t ref;

  void set_ticks_to_go(const int val) {
    for (auto& v: _voxs) v.ticks_to_go = val;
  }

  void init(Buffer*, size_t* slice_points);

  // float start() { return static_cast<float>(_start); }
  void pitch_speed_mod_in(const float value);
  
  void set_shape(const float);

  void set_pitch(const float);

  bool set_speed(float);
  void apply_speed() { set_speed(_norm_pitch_speed); }

  void slice();
  void auto_slice(const size_t slice_size, const size_t slice_count);
  void clear_slices();
  void set_snap_to_slice(const bool value) { _snap_to_slice = value; }

  float increment() const { return _increment; }

  bool is_speed_mode(const SpeedMode mode) const { return _speed_mode == mode; }
  void set_speed_mode(const SpeedMode);

  void stop(uint8_t slice_idx);
  void set_on_vox_stop(std::function<void(const uint8_t)>&&);

  void process(float& out0, float& out1);

protected:
  // If set to false (default), start is applied 
  // once at the beginning of the slice
  void set_cont_start_mod(const bool val) { _cont_start_mod = val; };

  float start() const { return _input_start; }
  void set_start(float);
  void set_vox_start(const float, const uint8_t idx);
  void set_start_offset(const float);
  void set_vox_start_offset(const float, const uint8_t idx);

  float size() const { return _input_size; }
  void set_size(float);
  void set_vox_size(const float, const uint8_t idx);
  void set_size_offset(const float);
  void set_vox_size_offset(const float, const uint8_t idx);

  bool is_reverse() const { return _reverse; }
  void set_reverse(const bool);

  void apply_pitch() { set_pitch(_norm_pitch_speed); }
  void trigger(const uint8_t vox_idx, const Event* event);

  float playhead_at(const uint8_t idx) const { return _voxs[idx].playhead(); }
  float envelope_at(const uint8_t idx) const { return _voxs[idx].envelope(); }

private:
  NOCOPY(Generator)

  size_t _abs_start(const uint8_t);
  size_t _abs_size(const uint8_t);
  size_t _snap(const float norm_value);

  Buffer* _buffer;
  std::array<Vox, kVoxCount> _voxs;

  float _input_start;
  bool _cont_start_mod;
  std::array<float, kVoxCount> _norm_start;
  std::array<float, kVoxCount> _norm_start_offset;

  float _input_size;
  std::array<float, kVoxCount> _norm_size;
  std::array<float, kVoxCount> _norm_size_offset;

  size_t* _slice_points;
  size_t  _slice_size;
  size_t  _auto_slice_points_count;
  uint8_t _slice_points_count;
  bool    _is_auto_slice;
  bool    _snap_to_slice;

  
  float _norm_pitch_speed;

  float _increment;
  float _target_increment;

  float _speed;
  float _speed_mod_offset;

  SpeedMode _speed_mode;

  bool _reverse;
};
};
