#pragma once

#include "daisysp.h"

namespace spotykach {

class Click {
public:
  Click();
  ~Click() = default;

  void init(const float sample_rate);

  float process();

  void trigger() { _trigger = true; }

  void reset() {
    _counter = _kBeat_counts;
  }

private:
  daisysp::Adsr _env;
  daisysp::Oscillator _osc;
  size_t _counter = _kBeat_counts;
  bool _trigger;
  static constexpr size_t _kBeat_counts = 3;
};
};
