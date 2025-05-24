#include "generator.h"
#include "config.h"

using namespace spotykach;

Generator::Generator():

_start            { 0.f },
_length           { kSliceMinSize },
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

void Generator::set_start(const float value, const bool snap) 
{
  auto start = value * _buffer->length();
  if (snap) __snap(start, _snap_step);
  _start = start;
  if (!_discrete_param) {
    for (auto& s: _slices) s.set_start(_start);
  }
};

void Generator::set_length(float norm, const bool snap) 
{
  if (!snap) norm *= norm;
  auto length = static_cast<size_t>(norm * _buffer->length()); 
  if (snap) __snap(length, _snap_step);
  for (auto& s: _slices) s.set_length(std::max(length, kSliceMinSize));
  _length = length;
}

void Generator::set_shape(const float norm) 
{
  for (auto& s: _slices) s.set_shape(norm);
}

void Generator::start_mod_in(const float value) 
{
  if (!_start_mod_on) return;
  auto v = value;
  if (ref == 1) {
    // v += 0.01179;
    Expose::values().pm_a = value;
  }
  else {
    // v += 0.01196;
    Expose::values().pm_b = value;
  }
  
  _start_mod_offset = v;
  if (std::abs(_start_mod_offset < 0.01)) {
    _start_mod_offset = 0.f;
  }
}

void Generator::set_speed_mode(const SpeedMode mode) 
{
  _speed_mode = mode;
  for (auto& s: _slices) s.set_speed_mode(mode);
}

//Map for pitch and speed
//Provides a shelf between 0.45 and 0.55 with
//smooth transition to the ranges left and right from it
//In 0...1, out 0...2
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
    if (ref == 1) {
      // _speed_mod_offset -= 0.00046;
      Expose::values().so_a = value;
    }
    else {
      // _speed_mod_offset += 0.01201;
      Expose::values().so_b = value;
    }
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

void Generator::trigger(const uint8_t vox_idx, const Event* event, const bool ignore_start) 
{
  auto& s = _slices[vox_idx];
  auto buf_length = _buffer->length();
  
  s.set_start(_start);
  s.set_playhead_increment(_target_increment);
  s.set_envelope_increment(_target_increment);
  
  if (event->p1_on) {
    s.set_start(event->p1 * static_cast<float>(buf_length));
  }

  if (event->p2_on) {
    auto length = static_cast<size_t>(event->p2 * buf_length);
    s.set_length(length);
  }

  // if (!ignore_start) s.set_start_offset(_start_offset());
  s.set_start_offset(_start_offset());
  s.set_playhead_increment_offset(_speed_mod_offset);
  
  s.trigger(event->sustain);
};

int32_t Generator::_start_offset() 
{
  auto mod_offset = _start_mod_offset * _buffer->length();
  __snap(mod_offset, _snap_step);
  return mod_offset;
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
