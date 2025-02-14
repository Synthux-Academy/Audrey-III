#pragma once

#ifndef HANN_H
#define HANN_H

#include <array>
#include <algorithm>

namespace spotykach {

template<size_t win_slope>
class Hann {
  private:
  static constexpr std::array<float, win_slope> hannCurve() {
    std::array<float, win_slope> slope { 0 };
    for (size_t i = 0; i < win_slope; i++) {
      auto sin = std::sin(PI2 * static_cast<float>(i) / static_cast<float>(win_slope - 1));
      slope[i] = std::clamp(sin * sin, 0.f, 1.f);
    }
    return slope;
  }

  public:
  static constexpr std::array<float, win_slope> curve { hannCurve() };
  static constexpr float PI2 = 3.1415927410125732421875f * .5f;
};

};

#endif