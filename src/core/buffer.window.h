#pragma once

#ifndef BUFFER_WINDOW_H
#define BUFFER_WINDOW_H

#include <cstdlib>
#include <stdint.h>
#include "../nocopy.h"

namespace spotykach {

class BufferWindow {
public:
    BufferWindow();
    ~BufferWindow() {};

    void init(float **buf, size_t length);

    void prepare();

    void read(size_t frame, float& out0, float& out1);
    
    size_t write(const float in0, const float in1);

    void set_level(const float level) { _rec_level = level; }
    
    size_t length() { return _length; }

    void reset(const bool shift);

    void set_recording(const bool is_rec_on);
    bool is_recording() const { return _state != State::idle; }

    void set_is_flex_length(const bool val);

    bool is_readable(const size_t frame);

private:
    NOCOPY(BufferWindow)

    float _attenuation(const size_t position);

    enum class State: uint8_t {
      idle,
      fadein,
      fadeout,
      sustain
    };

    float** _buffer;
    size_t  _buffer_length;
    size_t  _offset;
    size_t  _length;
    size_t  _target_length;
    int32_t  _write_head;
    size_t  _read_head;
    size_t  _env_position;
    float   _rec_level;
    State   _state;
    bool    _is_cut;
    bool    _is_flex_length;
};

};

#endif
