#pragma once
#include "nocopy.h"

namespace synthux {

// The square law crossfade
// Adopted from Will. C. Pirkle "Designing Software Synthesizer Plugins in C++".
class XFade {
public:
  XFade():
    _stage  { 0.f },
    _lhs    { 1.f },
    _rhs    { 0.f } 
    {}

  void process(const float lhs0, const float lhs1, const float rhs0, const float rhs1, float& out0, float& out1) {
    out0 = lhs0 * _lhs + rhs0 * _rhs;
    out1 = lhs1 * _lhs + rhs1 * _rhs;
  }

  void set_stage(const float value) {
    _stage = value;
    auto sq = value * value;
    _lhs = std::clamp(1.f - sq, 0.f, 1.f);
    _rhs = std::clamp(2.f * value - sq, 0.f, 1.f);
  }

  float stage() const {
    return _stage;
  }

private:
  NOCOPY(XFade)

  float _stage;
  float _lhs;
  float _rhs;
};

};
