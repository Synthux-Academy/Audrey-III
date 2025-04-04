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
  
    void init(float **buf_a, float **buf_b, const size_t length);

    void read(size_t frame, float& out0, float& out1);
    void write(const float in0, const float in1);
    void clear();

    void shift_window();
    void set_recording(const bool is_rec_on);
    bool is_recording() const { return _win_a.is_recording() || _win_b.is_recording(); }

    void set_is_flex_length(const bool val) { _win_a.set_is_flex_length(val); }
    size_t length() { return _win_a.length(); }
    bool is_empty() const { return _win_a.is_empty() && _win_b.is_empty(); }
    
    void wrap();

  private:
    NOCOPY(Buffer)

    BufferWindow _win_a;
    BufferWindow _win_b;

    bool _is_flex_length;
    bool _write_main_window;
};
};
