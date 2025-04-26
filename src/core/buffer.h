#pragma once

#include <cstdlib>
#include <stdint.h>
#include "buffer.window.h"
#include "../nocopy.h"

namespace spotykach {

class Buffer {
  public:
    Buffer() = default;
    ~Buffer() = default;
  
    void init(float **buf, const size_t length);

    void read(size_t frame, float& out0, float& out1);
    void write(const float in0, const float in1);
    void clear();

    void shift_window();
    void set_recording(const bool is_rec_on);
    bool is_recording() const { return _win.is_recording(); }

    void set_is_flex_length(const bool val) { _win.set_is_flex_length(val); }
    size_t length() { return _win.length(); }
    bool is_empty() const { return _win.is_empty(); }

    size_t read_head() const { return _win.read_head(); }

    void wrap() { _win.wrap(); }

  private:
    NOCOPY(Buffer)

    BufferWindow _win;

    bool _is_flex_length;
    bool _write_main_window;
};
};
