#pragma once

#include <cstdlib>
#include <array>
#include <stdint.h>

#include "xfade.h"
#include "config.h"
#include "nocopy.h"

namespace spotykach {

class BufferWindow {
public:
    BufferWindow();
    ~BufferWindow() {};

    void init(float **buf, size_t length);

    void read(float frame, float& out0, float& out1);
    
    void set_recording(const bool is_rec_on);
    bool is_recording() const { return _state != State::idle; }
    void set_write_mix(const float mix) { _write_mix.SetStage(mix); } 
    void write(const float in0, const float in1);
    void cut();
    void reset(const bool shift);

    float norm_offset() const { return _offset * _buffer_size_kof; }
    float norm_size() const { return _length * _buffer_size_kof; }
    size_t length() const { return _length; }
    size_t read_head() const { return _read_head; }
    bool is_empty() const { return _length == 0; }

private:
    NOCOPY(BufferWindow)

    void _read(size_t frame, float& out0, float& out1);

    enum class State: uint8_t {
        idle,
        fadein,
        sustain,
        fadeout
    };

    const std::array<float, kSliceSlope>& _fade_curve;

    XFade   _write_mix;

    float** _buffer;
    size_t  _buffer_length;
    float   _buffer_size_kof;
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
