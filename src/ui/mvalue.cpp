#include "mvalue.h"
#include <math.h>

using namespace spotykach;

MValue::MValue(): 
_init_value   { 0.f },
_p_value { 0.1f },
_value        { 0.f },
_is_active    { false },
_is_tracking  { false }
{};

float MValue::process(const float value, const bool active) {
  _p_value = value;
  if (!_set_active(active)) return _value;
  if (!_is_tracking && abs(value - _value) > kTreshold) return _value;
  _is_tracking = true;
  _value = value;
  return _value;
};

bool MValue::_set_active(const bool active) {
    if (_is_active && !active) {
      _is_tracking = false;
    }
    _is_active = active;
    return active;
  }