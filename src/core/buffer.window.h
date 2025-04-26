#pragma once

#include <cstdlib>
#include <array>
#include <stdint.h>
#include "config.h"
#include "../nocopy.h"

namespace spotykach {

class BufferWindow {
public:
    BufferWindow();
    ~BufferWindow() {};

    void init(float **buf, size_t length);

    void prepare();

    void read(size_t frame, float& out0, float& out1);
    
    void write(const float in0, const float in1);
    
    size_t length() const { return _length; }

    bool is_empty() const { return _length == 0; }

    size_t read_head() const { return _read_head; }

    void wrap() { 
        _write_head = 0; 
        _wrap_counter = kSliceSlope - 1;
    }

    void reset(const bool shift);

    void set_recording(const bool is_rec_on);
    bool is_recording() const { return _state != State::idle; }

    void set_is_flex_length(const bool val);

private:
    NOCOPY(BufferWindow)

    enum class State: uint8_t {
        idle,
        fadein,
        sustain,
        fadeout
    };

    const std::array<float, kSliceSlope>& _fade_curve;

    float** _buffer;
    size_t  _buffer_length;
    size_t  _offset;
    size_t  _length;
    size_t  _target_length;
    size_t  _write_head;
    size_t  _read_head;
    size_t  _fade_counter;
    size_t  _wrap_counter;
    State   _state;
    bool    _is_cut;
};

};
