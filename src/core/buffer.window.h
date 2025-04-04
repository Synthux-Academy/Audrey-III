#pragma once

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
    
    size_t length() const { return _length; }

    bool is_empty() const { return _length == 0; }

    void reset(const bool shift);

    void set_recording(const bool is_rec_on);
    bool is_recording() const { return _is_recording; }

    void set_is_flex_length(const bool val);

private:
    NOCOPY(BufferWindow)

    float** _buffer;
    size_t  _buffer_length;
    size_t  _offset;
    size_t  _length;
    size_t  _target_length;
    size_t  _write_head;
    size_t  _read_head;
    size_t  _env_position;
    bool    _is_cut;
    bool    _is_flex_length;
    bool    _is_recording;
};

};
