#include "generator.h"
#include "config.h"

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
  for (auto& s: _slices) {
    s.init(buffer, cnt);
    cnt ++;
  }
  _norm_start.fill(0);
  _norm_start_offset.fill(0);
  _norm_size.fill(kSliceMinSize);
  _norm_size_offset.fill(0);
};

void Generator::set_on_slice_stop(std::function<void(const uint8_t)>&& on_slice_stop) 
{
  for (auto& s: _slices) s.set_on_stop(std::move(on_slice_stop));
}

void Generator::set_start(const float norm) 
{
  _norm_start.fill(norm);
  if (!_discrete_param) {
    auto start = norm * _buffer->length();
    if (_snap_to_slice) _snap(start);
    for (auto& s: _slices) s.set_start(start);
  }
};
void Generator::set_vox_start(const float start, const uint8_t idx) 
{
  _norm_start[idx] = start;
  if (!_discrete_param) {
    _slices[idx].set_start(start * _buffer->length());
  }
};
void Generator::set_start_offset(const float value)
{
  _norm_start_offset.fill(value);
};
void Generator::set_vox_start_offset(const float value, const uint8_t idx) 
{
  _norm_start_offset[idx] = value;
};

void Generator::set_size(float norm) 
{
  if (!_snap_to_slice) norm *= norm;
  _norm_size.fill(norm);

  if (!_discrete_param) {
    auto size = static_cast<size_t>(norm * _buffer->length()); 
    for (auto& s: _slices) s.set_size(std::max(size, kSliceMinSize));
  }
}
void Generator::set_vox_size(const float size, const uint8_t idx) 
{
  _norm_size[idx] = size;
}
void Generator::set_size_offset(const float offset) 
{
  _norm_size_offset.fill(offset); 
}
void Generator::set_vox_size_offset(const float offset, const uint8_t idx)
{
  _norm_size_offset[idx] = offset;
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
  for (auto& s: _slices) s.set_shape(norm);
}

void Generator::set_speed_mode(const SpeedMode mode) 
{
  _speed_mode = mode;
  for (auto& s: _slices) s.set_speed_mode(mode);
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
bool Generator::set_speed(const float speed) 
{
  switch (_speed_mode) {
    case SpeedMode::Tape: {
      _norm_pitch_speed = speed;
      _target_increment = mapped_value(speed);
      for (auto& s: _slices) { s.set_playhead_shift(0.f); }
      return std::abs(_target_increment - 1.f) < .002f;
    }

    case SpeedMode::Digital: {
        auto shift = speed < 0.02 ? -kWindowHalf : kWindowSize * speed - kWindowHalf;
        auto envelope_increment = 2.f * speed;
        for (auto& s: _slices) {
          s.set_playhead_shift(shift);
          s.set_envelope_increment(envelope_increment);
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
  for (auto& s: _slices) {
    s.set_reverse(value);
  }
};

void Generator::trigger(const uint8_t vox_idx, const Event* event) 
{
  auto& s = _slices[vox_idx];

  // TODO: define override order, something like knob-over-cv-over-MIDI-over-event.
  if (event->p1_on) { _norm_start[vox_idx] = event->p1; }
  s.set_start(_abs_start(vox_idx));

  if (event->p2_on) { _norm_size[vox_idx] = event->p2; }
  s.set_size(_abs_size(vox_idx));

  _increment = _target_increment;

  s.set_playhead_increment(_increment);
  s.set_envelope_increment(_increment);
  s.set_playhead_increment_offset(_speed_mod_offset);
  
  s.trigger(event->sustain);
};

size_t Generator::_abs_start(const uint8_t idx) 
{
  auto norm_start = _norm_start[idx] + _norm_start_offset[idx];
  norm_start = std::max(norm_start, 0.f);
  auto start = _snap_to_slice ? _snap(norm_start) : norm_start * _buffer->length();
  return start;
}

size_t Generator::_abs_size(const uint8_t idx)
{
  auto size = static_cast<int32_t>((_norm_size[idx] + _norm_size_offset[idx]) * _buffer->length());
  size = std::max(size, (int32_t)kSliceMinSize);
  return size;
}

size_t Generator::_snap(const float norm_value) 
{
  if (_is_auto_slice) {
    auto idx = static_cast<size_t>(_auto_slice_points_count * norm_value);
    return _slice_size * idx;
  }
  else {
    auto point = static_cast<uint8_t>(norm_value * (_slice_points_count - 1));
    return _slice_points[point];
  }
}

void Generator::stop(uint8_t slice_idx) 
{
  auto& s = _slices[slice_idx];
  if (s.is_playing()) s.stop();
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
  for (auto& s: _slices) {
    if (set_increment && !_discrete_param) {
      s.set_playhead_increment(_increment);
      s.set_envelope_increment(_increment);
    }

    if (s.is_playing()) {
      s.process(s_out0, s_out1);
      out0 += s_out0;
      out1 += s_out1;
    }
  }
};
