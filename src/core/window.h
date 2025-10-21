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
    enum Position: uint8_t {
      start = 0,
      end   = 1,
      options
    };

    Window():
    _fade_curve   { Hann<kWindowSlope>::curve },
    _start        { 0.f },
    _playhead     { 0.f },
    _increment    { 1.f },
    _loop_start   { 0.f },
    _loop_length  { 0 },
    _iterator     { 0 },
    _is_active    { false },
    _is_reverse   { false }
    {}

    void activate(float start, float increment, float loop_start, size_t loop_length) {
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

    void set_reverse(const bool reverse, const size_t size)
    {
      if (reverse != _is_reverse) {
        _playhead = size - _playhead;
        _steady_playhead = size - _steady_playhead;
        _is_reverse = reverse;
      }
    }

    void set_position(const std::bitset<Position::options> p) {
      _position = p;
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
        _readhead = _is_reverse ? static_cast<float>(_loop_length) - _playhead : _playhead;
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
        return _position.test(Position::start) ? 1.f : _fade_curve[_iterator];
      }
      else if (_iterator > kSlopeOutStart) {
        return _position.test(Position::end) ? 1.f : _fade_curve[kWindowSize - _iterator - 1];
      }
      else return 1.f;
    }
    
    static constexpr size_t kSlopeOutStart { kWindowSize - kWindowSlope };

    const std::array<float, kWindowSlope>& _fade_curve;

    float _start;
    float _playhead;
    float _readhead;
    float _increment;
    float _loop_start;
    int32_t _steady_playhead;
    int32_t _loop_length;
    size_t _iterator;
    std::bitset<Position::options> _position;
    bool _is_active;
    bool _is_reverse;
};
};
