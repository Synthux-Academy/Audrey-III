#include "generator.h"
#include "config.h"

using namespace spotykach;

Generator::Generator():

_start            { 0.f },
_increment        { 1.f },
_target_increment { 1.f },
_norm_length      { 1.f },
_length           { Slice::kMinLength }, //100ms @48K
_norm_shape       { 0.f },
_start_mod_amnt   { 0.f },
_speed            { 1.f },
_speed_mod_amnt   { 0.f },
_speed_offset     { 0.f },
_retrig_offset    { 0 },
_start_offset     { 0 },
_speed_mode       { SpeedMode::tape },
_reverse          { false },
_fixed_length     { false },
_retrig           { _retrig },
_retrig_cnt       { _retrig_cnt }
{};

void Generator::init(Buffer* buffer) {
  _buffer = buffer;
  uint8_t cnt = 0;
  for (auto& s: _slices) {
    s.init(buffer, cnt);
    cnt ++;
  }
};

void Generator::set_on_slice_will_stop(std::function<void(const bool, const uint8_t, const uint8_t)>&& on_slice_stop) {
  for (auto& s: _slices) s.set_on_will_stop(std::move(on_slice_stop));
}

void Generator::set_layer_body(const uint8_t layer_idx, const float length, const float shape) {
  auto l = static_cast<size_t>(length * _buffer->length());
  for (auto& s: _slices) {
    if (s.layer_idx = layer_idx) {
      s.set_body(l, _norm_shape);
    }
  }
}

void Generator::set_body(const float length, const float shape) {
  _norm_length = length * length;
  _norm_shape = shape;
  process_body();
}

void Generator::process_body() {
  _length = static_cast<size_t>(_norm_length * _buffer->length());
  _length = std::max(_length, Slice::kMinLength);

  for (auto& s: _slices) s.set_body(_length, _norm_shape);
}

void Generator::set_start(const float value) {
  _change.set(Param::Start);
  _start = value * static_cast<float>(_buffer->length());
  if (!_discrete_param) {
    for (auto& s: _slices) s.set_start(_start);
  }
};

void Generator::set_start_mod_amnt(const float value) { 
  _start_mod_amnt = value;
};

void Generator::mod_in(const float value) {
  if (_start_mod_amnt < 0.05) _start_offset = 0;
  else _start_offset = static_cast<int32_t>(value * _start_mod_amnt * _buffer->length());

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
      _target_increment = mapped_value(speed);
      for (auto& s: _slices) { s.set_playhead_shift(0.f); }
      return std::abs(_target_increment - 1.f) < .005f;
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

void Generator::trigger(const uint8_t slice_idx, const Event* event, const uint8_t layer_idx) {
  auto offset = _get_start_offset();
  auto& s = _slices[slice_idx];
  
  if (_discrete_param) {
    s.set_start(_start);
    s.set_playhead_increment(_target_increment);
    s.set_envelope_increment(_target_increment);
  }
  
  if (event->p1_on) {
    s.set_start(event->p1 * static_cast<float>(_buffer->length()));
  }

  if (event->p2_on) {
    auto length = static_cast<size_t>(event->p2 * _buffer->length());
    s.set_body(length, _norm_shape);
  }
  
  s.set_speed_offset(_speed_offset);
  s.set_start_offset(offset);
  
  s.layer_idx = layer_idx;
  s.trigger(event->one_shot);
};

int32_t Generator::_get_start_offset() {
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
  auto offset_start = start + _start_offset;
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

  _increment += (_target_increment - _increment) * 0.0002083333333f; //100ms
  
  if (!_fixed_length && _buffer->length() == 0) return;
  
  auto s_out0 = 0.f;
  auto s_out1 = 0.f;
  for (auto& s: _slices) {
    if (!_discrete_param) {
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

bool Generator::test_and_drop(const Param p) { 
  bool r = _change.test(p);
  _change.reset(p); 
  return r;
}