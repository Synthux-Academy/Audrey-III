#include "generator.h"
#include "config.h"

using namespace spotykach;

Generator::Generator():
_snap_step        { 1 },
_increment        { 1.f },
_target_increment { 1.f },
_speed            { 1.f },
_speed_mode       { SpeedMode::Tape },
_reverse          { false }
{};

void Generator::init(Buffer* buffer) 
{
  _buffer = buffer;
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

template<typename T>
inline size_t __snap(T& value, const uint32_t step) {
  if (step > 0.f) {
    auto fraction = static_cast<int32_t>(value / step);
    return step * fraction; 
  }
  return value;
}

void Generator::set_start(const float norm, const bool snap) 
{
  _norm_start.fill(norm);
  if (!_discrete_param) {
    auto start = norm * _buffer->length();
    if (snap) __snap(start, _snap_step);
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

void Generator::set_size(float norm, const bool snap) 
{
  if (!snap) norm *= norm;
  _norm_size.fill(norm);

  if (!_discrete_param) {
    auto size = static_cast<size_t>(norm * _buffer->length()); 
    if (snap) __snap(size, _snap_step);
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
  auto buf_size = _buffer->length();
  
  _increment = _target_increment;

  s.set_start(_abs_start(vox_idx));

  s.set_size(_abs_size(vox_idx));

  s.set_playhead_increment(_target_increment);
  s.set_envelope_increment(_target_increment);
  s.set_playhead_increment_offset(_speed_mod_offset);
  
  // TODO: define override order, something like knob-over-cv-over-MIDI-over-event.
  if (event->p1_on) {
    s.set_start(event->p1 * static_cast<float>(buf_size));
  }

  if (event->p2_on) {
    auto size = static_cast<size_t>(event->p2 * buf_size);
    s.set_size(size);
  }
  
  s.trigger(event->sustain);
};

size_t Generator::_abs_start(const uint8_t idx) 
{
  auto start = static_cast<int32_t>((_norm_start[idx] + _norm_start_offset[idx]) * _buffer->length());
  start = std::max(start, 0l);
  __snap(start, _snap_step);
  return start;
}

size_t Generator::_abs_size(const uint8_t idx)
{
  auto size = static_cast<int32_t>((_norm_size[idx] + _norm_size_offset[idx]) * _buffer->length());
  size = std::max(size, (int32_t)kSliceMinSize);
  __snap(size, _snap_step);
  return size;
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
