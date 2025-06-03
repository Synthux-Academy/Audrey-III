#pragma once

#include "daisysp.h"
#include <array>
#include <algorithm>

namespace spotykach {

template<size_t half_range>
class SpeedMap {
public:
  void init() {
    _map.fill(0);
    for (size_t st = 0; st < _map.size(); st++) {
        auto power = static_cast<float>(st - half_range) / 12.f;
        _map[st] = std::pow(2.f, power); // speed = 2^(pitch/12)
    }
  };

  uint8_t range() const {
    return _map.size();
  }

  float bipolar_pitch2speed(float pitch) const {
    pitch += half_range;

    auto int_pitch = static_cast<size_t>(pitch);

    if (int_pitch < 0) return _map.front();
    if (int_pitch >= _map.size()) return _map.back();

    auto frac_pitch = pitch - int_pitch;
    if (frac_pitch == 0) { return _map[pitch]; }

    auto next_pitch = int_pitch + 1;
    if (next_pitch >= _map.size()) next_pitch = _map.back();

    return _map[int_pitch] + frac_pitch * (_map[next_pitch] - _map[int_pitch]);
  };

  float bipolar_pitch2delta(float pitch) const {
    return bipolar_pitch2speed(pitch) - 1.f;
  }

  float norm2speed(float norm_value) const {
    auto pitch = static_cast<uint8_t>(daisysp::fmap(norm_value, half_range - 12.f, half_range + 12.f));
    return _map[pitch];
  }

private:
  std::array<float, 2 * half_range + 1> _map; //semitones -5...+5 octaves and zero.
};

};
