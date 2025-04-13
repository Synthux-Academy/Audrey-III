#pragma once

#include <cmath>
#include "../nocopy.h"

namespace spotykach {

class ADEnvelope {
public:
  ADEnvelope();
  ~ADEnvelope() {};

  void set_length(const size_t value) { _target_length = value; }

  void set_shape(const float shape) { _target_shape = shape; }
  
  void trigger();

  float process(const float increment);

  void reset();

private:
  NOCOPY(ADEnvelope)

  static constexpr float kCurve = .15f;
  static constexpr float kCurveCof = 128.f * kCurve * kCurve;

  void _make_shape();

  // Derived from Stages by Emilie Gillet ///////
  float _amp_attack(const float ph) {
    return ph / (1.f + kCurveCof * (1.f - ph));
  }
  float _amp_decay(const float ph) {
    return (1.f - ph) / (1.f + kCurveCof * ph);
  }
  float _ph_attack(const float amp) {
    return std::roundf(_t_attack * amp * (1 + kCurveCof) / (1 + amp * kCurveCof));
  }
  float _ph_decay(const float amp) {
    return std::roundf(_t_decay * (1 - amp) / (amp * kCurveCof + 1));
  }
  ////////////////////////////////////////////////
  
  float _out;
  float _shape;
  float _target_shape;
  float _t_attack_kof;
  float _t_decay_kof;
  float _t_attack;
  float _t_decay;
  float _decay_phase;
  float _phase;
  float _length;
  float _target_length;
  bool  _is_active;
};

};
