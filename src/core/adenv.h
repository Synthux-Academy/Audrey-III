#pragma once

#include <cmath>
#include "../nocopy.h"

namespace spotykach {

class ADEnvelope {
public:
  ADEnvelope();
  ~ADEnvelope() {};

  void set_shape(float shape, const size_t length);
  
  void trigger();

  void adjust_phase() { _phase = _length - _phase; }

  float process(const float increment);

  void reset();

private:
  NOCOPY(ADEnvelope)

  static constexpr float kCurve = .15f;
  static constexpr float kCurveCof = 128.f * kCurve * kCurve;

  enum class Stage {
    idle,
    attack,
    sustain,
    decay
  };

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
  float _t_attack_kof;
  float _t_decay_kof;
  float _t_sustain_kof;
  float _t_attack;
  float _t_sustain;
  float _t_decay;
  float _phase;
  size_t _length;
  Stage _stage;
};

};
