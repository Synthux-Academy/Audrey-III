// Copyright 2026 bleeptools
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in
// all copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
// THE SOFTWARE.
//
// See http://creativecommons.org/licenses/MIT/ for more information.
//
// -----------------------------------------------------------------------------

#pragma once

#include <math.h>
#include <stdint.h>

namespace bleeptools {

enum class Every: uint8_t {
  _4th  = 1,
  _8th  = 2,
  _16th = 4,
  _32th = 8
};

class Divider {
public:
  Divider(size_t ppqn, Every resolution = Every::_16th);

  void set_swing(const float frac_swing) {
      // For 48 ppqn. Conversion to actual ppqn is
      // considered in _swing_kof ////////////////
      // |  0  |  1  |  2  |  3  |  4  |  5  |
      // | 50% | 54% | 58% | 62% | 66% | 70% |
      if (_swing_on) _swing = static_cast<size_t>(std::round(frac_swing * _swing_kof));
  }

  void set_triplets_on(const bool on) { _triplets_on = on; }

  bool tick();

  void reset();

private:
    float _swing_kof;
    size_t _swing;
    size_t _pulses_per_bar;
    size_t _pulses_per_trigger;
    size_t _triggers_per_bar;
    size_t _iterator;
    size_t _trigger_count;
    size_t _next_trigger;
    size_t _odd_count;
    size_t _odd_count_max;
    bool _is_odd;
    bool _swing_on;
    bool _triplets_on;
};

};
