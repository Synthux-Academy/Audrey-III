#pragma once

#include <cstdlib>
#include <stdint.h>
#include "buffer.window.h"
#include "nocopy.h"
#include "config.h"

namespace spotykach {

class Buffer {
  public:
    Buffer() = default;
    ~Buffer() = default;
  
    void init(float **buf, const size_t length);

    void read(const float frame, float& out0, float& out1);
    void write(const float in0, const float in1);
    void clear();

    void set_write_mix(const float mix) { _win.set_write_mix(mix); }

    void shift_window();
    void set_recording(const bool is_rec_on);
    bool is_recording() const { return _win.is_recording(); }

    float norm_window_offset() const { return _win.norm_offset(); }
    float norm_window_size() const { return _win.norm_size(); }
    size_t window_size() const { return _win.length(); }
    
    void cut() { _win.cut(); }
    bool is_empty() const { return _win.is_empty(); }

    size_t read_head() const { return _win.read_head(); }

  private:
    NOCOPY(Buffer)

    BufferWindow _win;

    bool _is_flex_length;
    bool _write_main_window;
};
};
