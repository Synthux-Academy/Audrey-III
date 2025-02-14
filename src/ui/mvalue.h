#pragma once

#include <stdint.h>
#include <algorithm>
#include "../nocopy.h"

namespace spotykach {

class MValue {
public:
  MValue();
  ~MValue() {}

float process(uint16_t value, const bool active);

float value() const { return _norm_value; }

void set(const uint16_t value) {
  _is_tracking = false;
  _is_active = false;
  _value = value;
  _norm_value = _normalize(_value);
}

private:
  NOCOPY(MValue)

  bool _set_active(const bool active, const uint16_t value);

  float _normalize(const int16_t value) { 
    //value / 255
    return std::clamp(static_cast<float>(value) * 0.003921568628f, 0.f, 1.f); 
  } 

  float _norm_value;
  uint16_t _value;
  bool _is_active;
  bool _is_tracking;
};

};
