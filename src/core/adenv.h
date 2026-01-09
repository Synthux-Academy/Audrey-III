#pragma once

#include <daisysp.h>
#include <cmath>
#include "nocopy.h"


namespace spotykach {

class ADEnvelope {
public:
  ADEnvelope();
  ~ADEnvelope() {};

  size_t length() const { return _length; }
  void set_length(float norm);

  void set_shape(float);

  void set_decay(float norm);

  void set_loop(bool loop);
  bool get_loop() { return _loop; };

  void reverse();

  void trigger();

  void release();

  void decay();

  float process(const float increment);

  void reset();

  void set_s_curve(float k) { _s_k = k; };

private:
  NOCOPY(ADEnvelope)

  static constexpr float kCurve = .05f;
  static constexpr float kCurveCof = 128.f * kCurve * kCurve;

  void _make_shape();

  // Derived (not copied) from Stages by Emilie Gillet ///////
  // float _amp_attack(const float ph) {
  //   return ph / (1.f + kCurveCof * (1.f - ph));
  // }
  // float _amp_decay(const float ph) {
  //   return (1.f - ph) / (1.f + kCurveCof * ph);
  // }
  // float _ph_attack(const float amp) {
  //   return std::roundf(_t_attack * amp * (1 + kCurveCof) / (1 + amp * kCurveCof));
  // }
  // float _ph_decay(const float amp) {
  //   return std::roundf(_t_decay * (1 - amp) / (amp * kCurveCof + 1));
  // }
  ////////////////////////////////////////////////

  //envelope shape
  inline float _s_curve(float x) const {
    x = daisysp::fclamp(x, 0.f, 1.f);
    float a = powf(x,     _s_k);
    float b = powf(1.f-x, _s_k);
    return a / (a + b);
  }

  enum class State { Idle, Attack, Decay, Retrigger };

  float _length;
  float _shape;
  State _state = State::Idle;
  float _out;
  float _target_out;
  float _t_attack_kof;
  float _t_decay_kof;
  float _t_attack;
  float _t_decay;
  float _phase;
  bool  _smooth_shape;
  float _release_start;
  bool _loop = false;

  

  float _s_k = 2.f;

  
  
};

};
