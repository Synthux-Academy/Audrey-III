#pragma once

#ifndef BUFFER_H
#define BUFFER_H

#include <cstdlib>
#include <stdint.h>
#include "buffer.window.h"
#include "../nocopy.h"

namespace spotykach {

class Buffer {
  public:
    Buffer();
    ~Buffer() {};
  
    void init(float** buf, size_t length, float** dly_buf, size_t dly_buf_length);

    void read(size_t frame, float& out0, float& out1, const bool free);
    void write(const float in0, const float in1);
    void clear();

    void set_level(const float level) { _win.set_level(level); }

    void shift_window();
    void set_recording(const bool is_rec_on, const bool to_dly_buffer = false);
    bool is_recording() const { return _win.is_recording() || _dly_win.is_recording(); }

    void set_is_flex_length(const bool val) { _win.set_is_flex_length(val); }
    size_t recorded_length() { return _recorded_length; }
    size_t length() { return _win.length(); }
    
    void wrap();

    float _attenuation(const size_t position);

  private:
    NOCOPY(Buffer)

    BufferWindow _win;
    BufferWindow _dly_win;

    float** _buffer;
    size_t  _buffer_length;
    size_t _recorded_length;
    bool _is_flex_length;
    bool _write_main_window;
};
};

#endif
