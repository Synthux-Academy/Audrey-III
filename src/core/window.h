#pragma once

#include <algorithm>
#include <bitset>
#include "hann.h"
#include "config.h"
#include "nocopy.h"
#include "buffer.h"

namespace spotykach {

class Window {
public:
    Window():
    _fade_curve   { Hann<kWindowSlope>::curve },
    _short_fade_curve { Hann<kWindowShortSlope>::curve },
    _start        { 0.f },
    _playhead     { 0.f },
    _increment    { 1.f },
    _loop_start   { 0.f },
    _loop_length  { 0 },
    _iterator     { 0 },
    _is_active    { false },
    _is_reverse   { false }
    {}

    void activate(float start, float increment, float loop_start, float loop_length) {
        _start = start;
        _playhead = start;
        _steady_playhead = start;
        _loop_start = loop_start;
        _loop_length = loop_length;
        _increment = increment;
        _iterator = 0;
        _is_active = true;
    }

    bool is_active() const { 
      return _is_active; 
    }

    void deactivate() {
      _is_active = false;
      _iterator = 0;
    }

    void set_reverse(const bool reverse)
    {
      if (reverse != _is_reverse) {
        _playhead = _loop_length - _playhead;
        _steady_playhead = _loop_length - _steady_playhead;
        _is_reverse = reverse;
      }
    }

    void set_is_first(const bool val) {
      _is_first = val;
    }

    bool is_done() const {  
      return _iterator == kSlopeOutStart;  
    }

    float play_head() const { 
      return _playhead; 
    }

    float readhead() const {
      return _readhead;
    }
    
    float steady_playhead() {
        return _steady_playhead;
    }

    void set_increment(const float val) {
      _increment = val;
    }

    void process(Buffer* buf, float& out0, float& out1) {
        //Reverse playhead if needed
        _readhead = _is_reverse ? _loop_length - _playhead : _playhead;
        _readhead += _loop_start; 
        
        // Read buffer
        buf->read(_readhead, out0, out1);

        // Window envelope
        auto att = _attenuation();
        out0 *= att;
        out1 *= att;

        // Advance playhead
        _playhead += _increment;
        _steady_playhead ++;
        if (++_iterator == kWindowSize) _is_active = false;
    }
  
private:
    NOCOPY(Window)

    float _attenuation() {
      if (_iterator < kWindowSlope) {
        return _is_first ? 1.f : _fade_curve[_iterator]; //use fade-in of the slice
      }
      
      if (_iterator > kSlopeOutStart) {
        return _fade_curve[kWindowSize - _iterator - 1];
      }
      
      return 1.f;
    }
    
    static constexpr size_t kSlopeOutStart { kWindowSize - kWindowSlope };
    static constexpr size_t kShortSlopeOutStart { kWindowSize - kWindowShortSlope };

    const std::array<float, kWindowSlope>& _fade_curve;
    const std::array<float, kWindowShortSlope>& _short_fade_curve;

    float _start;
    float _playhead;
    float _readhead;
    float _increment;
    float _loop_start;
    float _loop_length;
    int32_t _steady_playhead;
    size_t _iterator;
    bool _is_first;
    bool _is_active;
    bool _is_reverse;
};
};
