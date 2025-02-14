#include "mvalue.h"
#include <math.h>

using namespace spotykach;

MValue::MValue(): 
_norm_value   { 0.f },
_value        { 0 },
_is_active    { false },
_is_tracking  { false }
{};

float MValue::process(uint16_t value, const bool active) {
  if (!_set_active(active, value)) return _norm_value;
  if (!_is_tracking && value != _value) return _norm_value;
  _is_tracking = true;
  _value = value;
  _norm_value = _normalize(_value);
  return _norm_value;
};

bool MValue::_set_active(const bool active, const uint16_t value) {
  if (_is_active && !active) {
    _is_tracking = false;
  }
  _is_active = active;
  return active;
};
