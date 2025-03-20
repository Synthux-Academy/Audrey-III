#include "generator.h"
#include "config.h"

using namespace spotykach;

Generator::Generator():
_length        { Slice::kMinLength }, //100ms @48K
_start         { 0 },
_retrig_offset { 0 },
_pos_offset    { 0 },
_pos_mod_amnt  { 0.f },
_speed         { 1.f },
_speed_mode    { SpeedMode::tape },
_reverse       { false },
_retrig        { _retrig },
_retrig_cnt    { _retrig_cnt }
{};

void Generator::init(Buffer* buffer) {
  _buffer = buffer;
  auto cnt = 0;

  for (auto& s: _slices) {
    s.init(buffer);
    s.ref = cnt+1;
    cnt ++;
  }
};

void Generator::set_on_slice_will_stop(std::function<void(const bool)>&& on_slice_stop) {
  for (auto& s: _slices) s.set_on_will_stop(std::move(on_slice_stop));
}

void Generator::set_body(const float length, const float shape) {
  _norm_length = length * length;
  _norm_shape = shape;
  process_body();
}

void Generator::process_body() {
  auto base = _fixed_length ? Slice::kMaxFixedLength : _buffer->length();
  _length = static_cast<size_t>(_norm_length * base);
  _length = std::max(_length, Slice::kMinLength);

  for (auto& s: _slices) s.set_body(_length, _norm_shape);
}

void Generator::set_position(const float value) {
  _change.set(Param::Start);
  _start = static_cast<size_t>(value * _buffer->length());
  for (auto& s: _slices) s.set_start(_start);
};

void Generator::set_pos_mod_amnt(const float value) { 
  _pos_mod_amnt = value;
};

void Generator::mod_in(const float value) {
  if (_pos_mod_amnt < 0.05) _pos_offset = 0;
  else _pos_offset = static_cast<int32_t>(value * _pos_mod_amnt * _buffer->length());

  if (_speed_mod_amnt < 0.05) _speed_offset = 0;
  else _speed_offset = std::clamp(value * _speed_mod_amnt, -1.f, 1.f);
}

void Generator::set_speed_mode(const SpeedMode mode) {
  _speed_mode = mode;
  for (auto& s: _slices) s.set_speed_mode(mode);
}

//Map for pitch and speed
//Provides a shelf between 0.45 and 0.55 with
//smooth transition to the ranges left and right from it
//In 0...1, out 0...2
float mapped_value(const float val) {
    if (val <= .45f) return 2.222222f * val;
    if (val >= .55f) return 2.222222f * val - 0.222222f;
    return 1.f;
}

// Only for digital mode, when speed and pitch are detached
void Generator::set_pitch(const float pitch) {
  if (_speed_mode == SpeedMode::digital) {
    auto increment = mapped_value(pitch);
    for (auto& s: _slices) s.set_playhead_increment(increment);
  }
}

// For tape mode it's both speed and pitch,
// for digital -> time stretching
bool Generator::set_speed(const float speed) {
  _change.set(Param::Speed);
  switch (_speed_mode) {
    case SpeedMode::tape: {
      _increment = mapped_value(speed);
      // _target_increment = increment;
      for (auto& s: _slices) {
        s.set_playhead_shift(0.f);
        s.set_playhead_increment(_increment);
      }
      return std::abs(_increment - 1.f) < .005f;
    }

    case SpeedMode::digital: {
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

void Generator::set_speed_mod_amnt(const float value) {
  _speed_mod_amnt = value;
}

void Generator::set_reverse(const bool value) {
  _reverse = value;
  for (auto& s: _slices) {
    s.set_reverse(value);
  }
};

void Generator::set_retrigger(uint8_t value) {
  _retrig = value;
  if (_retrig == 0) {
    _retrig_offset = 0;
    _retrig_cnt = 0;
  }
}

void Generator::trigger(const uint8_t slice_idx, const Event* event) {
  auto start = _start;
  int32_t offset = 0;
  if (event->p1_on) {
    start = static_cast<size_t>(event->p1);
  }
  else {
    offset = _start_offset();
  }

  auto& s = _slices[slice_idx];
  s.set_start(start);
  s.set_start_offset(offset);

  if (event->p2_on) {
    s.set_playhead_increment(event->p2);
    s.set_envelope_increment(event->p2);
  }
  else {
    s.set_playhead_increment(_increment);
    s.set_envelope_increment(_increment);
  }
  
  s.set_speed_offset(_speed_offset);
  s.trigger(event->one_shot);
};

int32_t Generator::_start_offset() {
  auto max_length = static_cast<int32_t>(_buffer->length());
  auto start = static_cast<int32_t>(_start);
  //Retrigger
  if (_retrig > 0) {
    if (++_retrig_cnt == _retrig) {
      _retrig_cnt = 0;
      _retrig_offset += _length;
    }
    //Wrap offset start
    auto retrig_start = start + _retrig_offset;
    while (retrig_start > max_length) retrig_start -= max_length;
    //Trim offset preventing overflow
    if (retrig_start > start) _retrig_offset = retrig_start - start;
    start = retrig_start;
  }

  //Start offset
  auto offset_start = start + _pos_offset;
  while (offset_start > max_length) offset_start -= max_length;
  while (offset_start < 0) offset_start += max_length;
  auto pos_offset = offset_start - start;
  return pos_offset + _retrig_offset;
}

void Generator::stop(uint8_t slice_idx) {
  auto& s = _slices[slice_idx];
  if (s.is_playing()) s.stop();
}

void Generator::process(float& out0, float& out1) {
  out0 = 0;
  out1 = 0;

  // _increment += (_target_increment - _increment) * 0.0002083333333f; //100ms
  
  if (!_fixed_length && _buffer->length() == 0) return;
  
  auto s_out0 = 0.f;
  auto s_out1 = 0.f;
  for (auto& s: _slices) {
    
    if (s.is_playing()) {
      s.process(s_out0, s_out1);
      out0 += s_out0;
      out1 += s_out1;
    }
  }
};

bool Generator::test_and_drop(const Param p) { 
  bool r = _change.test(p);
  _change.reset(p); 
  return r;
}