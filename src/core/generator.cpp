#include "generator.h"
#include "config.h"
#include "expose.h"

using namespace spotykach;

Generator::Generator():
_is_auto_slice    { false },
_snap_to_slice    { false },
_increment        { 1.f },
_target_increment { 1.f },
_speed            { 1.f },
_speed_mode       { SpeedMode::Tape },
_reverse          { false }
{};

void Generator::init(Buffer* buffer, size_t* slice_points) 
{
  _buffer = buffer;
  _slice_points = slice_points;
  uint8_t cnt = 0;
  for (auto& v: _voxs) {
    v.init(buffer, cnt);
    cnt ++;
  }
  _norm_start.fill(0);
  _norm_start_offset.fill(0);
  _norm_size.fill(kSliceMinSize);
  _norm_size_offset.fill(0);
};

void Generator::set_on_vox_stop(std::function<void(const uint8_t)>&& on_vox_stop) 
{
  for (auto& v: _voxs) v.set_on_stop(std::move(on_vox_stop));
}

void Generator::set_start(float norm) 
{
  norm = std::clamp(norm, 0.f, 1.f);
  _norm_start.fill(norm);
  auto start = norm * _buffer->window_size();
  if (_snap_to_slice) {
    start = _snap(norm);
  }
  _input_start = start;
  for (auto& v: _voxs) {
    v.set_start(start);
  }
};
void Generator::set_vox_start(const float start, const uint8_t idx) 
{
  _norm_start[idx] = start;
  _voxs[idx].set_start(start * _buffer->window_size());
};
void Generator::set_start_offset(const float value)
{
  _norm_start_offset.fill(value);
  if (_cont_start_mod) {
    for (size_t i = 0; i < _voxs.size(); i++) {
      _voxs[i].set_start(_abs_start(i));
    }
  }
};
void Generator::set_vox_start_offset(const float value, const uint8_t idx) 
{
  _norm_start_offset[idx] = value;
  _voxs[idx].set_start(_abs_start(idx));
};

void Generator::set_size(float norm) 
{
  norm = std::clamp(norm, 0.f, 1.f);
  if (!_snap_to_slice) norm *= norm;
  _norm_size.fill(norm);

  auto size = static_cast<size_t>(norm * _buffer->window_size());
  size = std::max(size, kSliceMinSize);
  for (auto& v: _voxs) v.set_size(size);
  _input_size = size;
}
void Generator::set_vox_size(const float size, const uint8_t idx) 
{
  _norm_size[idx] = size;
}
void Generator::set_size_offset(const float offset) 
{
  _norm_size_offset.fill(offset);
  for (size_t i = 0; i < _voxs.size(); i++) {
    _voxs[i].set_size(_abs_size(i));
  }
}
void Generator::set_vox_size_offset(const float offset, const uint8_t idx)
{
  _norm_size_offset[idx] = offset;
  _voxs[idx].set_size(_abs_size(idx));
}

void Generator::slice() 
{
  if (_slice_points_count < kMaxSlicePointCount) {
    auto p = _slice_points + _slice_points_count;
    *p = _buffer->read_head();
    _slice_points_count ++;
  }
  _is_auto_slice = false;
}

void Generator::auto_slice(const size_t slice_size, const size_t slice_count)
{
  _slice_size = slice_size;
  _auto_slice_points_count = slice_count;
  _is_auto_slice = true;
}

void Generator::clear_slices()
{
  std::memset(_slice_points, 0, sizeof(size_t) * kMaxSlicePointCount);
  _is_auto_slice = true;
}

void Generator::set_shape(const float norm) 
{
  for (auto& v: _voxs) v.set_shape(norm);
}

void Generator::set_speed_mode(const SpeedMode mode) 
{
  _speed_mode = mode;
  for (auto& v: _voxs) v.set_speed_mode(mode);
}

//Map for pitch and speed
//Provides a shelf between 0.45 and 0.55 with
//smooth transition to the ranges left and right from it
//In 0...1, out 1...2
float mapped_value(const float val) 
{
    if (val <= .45f) return 2.222222f * val;
    if (val >= .55f) return 2.222222f * val - 0.222222f;
    return 1.f;
}

// Only for digital mode, when speed and pitch are detached
void Generator::set_pitch(const float pitch) 
{
  _norm_pitch_speed = pitch;
  if (_speed_mode == SpeedMode::Digital) {
    _target_increment = mapped_value(pitch);
  }
}

// For tape mode it's both speed and pitch,
// for digital -> time stretching
bool Generator::set_speed(float speed) 
{
  switch (_speed_mode) {
    case SpeedMode::Tape: {
      speed *= .5f;
      _norm_pitch_speed = speed;
      _target_increment = mapped_value(speed);
      for (auto& v: _voxs) { v.set_playhead_shift(0.f); }
      return std::abs(_target_increment - 1.f) < .002f;
    }

    case SpeedMode::Digital: {
        auto shift = 0.f;
        if (speed < 0.02) {
          shift = kWindowSlope - kWindowSize;
        }  
        else {
          shift = speed * (kWindowSize - kWindowSlope) - kWindowSize + kWindowSlope;
        }
        auto envelope_increment = speed;
        for (auto& v: _voxs) {
          v.set_playhead_shift(shift);
          v.set_envelope_increment(envelope_increment);
        }
        return 1.f;
    }

    default: 
        return 1.f;
  }
};

void Generator::pitch_speed_mod_in(const float value) { 
  _speed_mod_offset = value; 
  if (std::abs(_speed_mod_offset) < 0.01) {
    _speed_mod_offset = 0.f;
  }
}

void Generator::set_reverse(const bool value) 
{
  _reverse = value;
  for (auto& v: _voxs) {
    v.set_reverse(value);
  }
};

void Generator::trigger(const uint8_t vox_idx, const Event* event) 
{
  auto& v = _voxs[vox_idx];

  // TODO: define override order, something like knob-over-cv-over-MIDI-over-event.
  if (event->p1_on) { _norm_start[vox_idx] = event->p1; }
  if (!_cont_start_mod) v.set_start(_abs_start(vox_idx));

  if (event->p2_on) { _norm_size[vox_idx] = event->p2; }
  v.set_size(_abs_size(vox_idx));

  _increment = _target_increment;

  v.set_playhead_increment(_increment);
  v.set_envelope_increment(_increment);
  v.set_playhead_increment_offset(_speed_mod_offset);
  
  v.trigger(event->sustain);
};

size_t Generator::_abs_start(const uint8_t idx) 
{
  auto norm_start = _norm_start[idx] + _norm_start_offset[idx];
  norm_start = std::max(norm_start, 0.f);
  auto start = _snap_to_slice ? _snap(norm_start) : norm_start * _buffer->window_size();
  return start;
}

size_t Generator::_abs_size(const uint8_t idx)
{
  auto size = static_cast<int32_t>((_norm_size[idx] + _norm_size_offset[idx]) * _buffer->window_size());
  size = std::max(size, (int32_t)kSliceMinSize);
  return size;
}

size_t Generator::_snap(const float norm_value) 
{
  if (_is_auto_slice) {
    auto idx = static_cast<size_t>(std::round(_auto_slice_points_count * norm_value));
    return _slice_size * idx;
  }
  else {
    auto point = static_cast<uint8_t>(norm_value * (_slice_points_count - 1));
    return _slice_points[point];
  }
}

void Generator::stop(uint8_t vox_idx) 
{
  auto& v = _voxs[vox_idx];
  if (v.is_playing()) v.stop();
}

void Generator::process(float& out0, float& out1) 
{
  out0 = 0;
  out1 = 0;

  auto set_increment = false;
  if (std::fabs(_target_increment - _increment) > 0.002) {
    _increment += (_target_increment - _increment) * 0.0002083333333f; //100ms
    set_increment = true;
  }
  else {
    _increment = _target_increment;
  }
  
  if (_buffer->is_empty()) return;
  
  auto s_out0 = 0.f;
  auto s_out1 = 0.f;
  for (auto& v: _voxs) {
    if (set_increment) {
      v.set_playhead_increment(_increment);
      v.set_envelope_increment(_increment);
    }

    if (v.is_playing()) {
      v.process(s_out0, s_out1);
      out0 += s_out0;
      out1 += s_out1;
    }
  }
};
