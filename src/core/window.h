#pragma once

#ifndef WINDOW_H
#define WINDOW_H

#include <algorithm>
#include "hann.h"
#include "config.h"
#include "../nocopy.h"
#include "../expose.h"

namespace spotykach {

class Window {
public:
    Window():
    _start        { 0 },
    _playhead     { 0 },
    _increment    { 0 },
    _loop_start   { 0 },
    _loop_length  { 0 },
    _iterator     { 0 },
    _is_active    { false }
    {}

    void activate(float start, float increment, size_t loop_start, size_t loop_length, bool reverse) {
        _start = start;
        _playhead = start;
        _loop_start = loop_start;
        _loop_length = loop_length;
        _increment = increment;
        _iterator = 0;
        _is_reverse = reverse;
        _is_active = true;
    }

    bool is_active() { 
      return _is_active; 
    }

    void deactivate() {
      _is_active = false;
      _iterator = 0;
    }

    bool is_done() {  
      return _iterator == kSlopeOutStart;  
    }

    float play_head() { 
      return _playhead; 
    }
    float steady_playhead() {
      if (_increment > 0) {
        return _start + static_cast<float>(_iterator);
      }
      else {
        return _start - static_cast<float>(_iterator);
      }
    }

    void process(Buffer* buf, float& out0, float& out1) {
        //Reverse playhead if needed
        auto playhead = _is_reverse ? static_cast<float>(_loop_length) - _playhead : _playhead;

        // Take integer part of the playhead
        auto int_ph = static_cast<int32_t>(playhead);
        // Take fractional part
        auto frac_ph = playhead - int_ph;
        
        // Take interpolation points
        auto ph_m1 = int_ph - 1;
        if (ph_m1 < 0) ph_m1 += _loop_length;
        auto ph_p1 = int_ph + 1;
        auto ph_p2 = int_ph + 2;

        // auto next_ph = _is_reverse ? int_ph - 1 : int_ph + 1;

        // Read the buffer
        auto a0_m1 = 0.f;
        auto a1_m1 = 0.f;
        auto a0 = 0.f;
        auto a1 = 0.f;
        auto a0_p1 = 0.f;
        auto a1_p1 = 0.f;
        auto a0_p2 = 0.f;
        auto a1_p2 = 0.f;
        buf->read(ph_m1 + _loop_start, a0_m1, a1_m1);
        buf->read(int_ph + _loop_start, a0, a1);
        buf->read(ph_p1 + _loop_start, a0_p1, a1_p1);
        buf->read(ph_p2 + _loop_start, a0_p2, a1_p2);
        
        auto c0_0 = a0;
        auto c0_1 = a1;
        auto c1_0 = .5f * (a0_p1 - a0_m1);
        auto c1_1 = .5f * (a1_p1 - a1_m1);
        auto c2_0 = a0_m1 - 2.5f * a0 + 2.f * a0_p1 - .5f * a0_p2;
        auto c2_1 = a1_m1 - 2.5f * a1 + 2.f * a1_p1 - .5f * a1_p2;
        auto c3_0 = .5f * (a0_p2 - a0_m1) + 1.5f * (a0 - a0_p1);
        auto c3_1 = .5f * (a1_p2 - a1_m1) + 1.5f * (a1 - a1_p1);

        // Apply window envelope
        auto att = _attenuation();

        // Interpolate
        out0 = (((c3_0 * frac_ph + c2_0) * frac_ph + c1_0) * frac_ph + c0_0) * att;
        out1 = (((c3_1 * frac_ph + c2_1) * frac_ph + c1_1) * frac_ph + c0_1) * att;

        _playhead += _increment;
        if (++_iterator == kWindowSize) _is_active = false;
    }
  
private:
    NOCOPY(Window)

    float _attenuation() {
      auto curve = Hann<kWindowSlope>::curve;
      if (_iterator < kWindowSlope) {
        // return static_cast<float>(_iterator) / static_cast<float>(kWindowSlope - 1);
        return curve[_iterator];
      }
      else if (_iterator > kSlopeOutStart) {
        // return static_cast<float>(kWindowSize - _iterator - 1) / static_cast<float>(kWindowSlope - 1);
        return curve[kWindowSize - _iterator - 1];
      }
      else return 1.f;
    }
    
    static constexpr size_t kSlopeOutStart { kWindowSize - kWindowSlope };

    float _start;
    float _playhead;
    float _increment;
    size_t _loop_start;
    size_t _loop_length;
    size_t _iterator;
    bool _is_active;
    bool _is_reverse;
};
};

#endif