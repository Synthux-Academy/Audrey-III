#pragma once
#include "nocopy.h"

namespace spotykach {

class MValue {
public:
  MValue();
  ~MValue() {}

float process(const float value, const bool active);

float value() const { return _value; }

void set(const float value) {
  _is_tracking = false;
  _is_active = false;
  _value = value;
}

float _p_value;
bool _is_tracking;
bool _is_active;

private:
  NOCOPY(MValue)

  bool _set_active(const bool active);

  static constexpr float kTreshold = 0.02;

  float _init_value;
  float _value;
  
  
};

};
