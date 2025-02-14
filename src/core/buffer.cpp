#include "buffer.h"
#include <cstring>
#include <algorithm>
#include "../expose.h"

using namespace spotykach;

Buffer::Buffer(): 
_buffer             { nullptr },
_buffer_length      { 0 },
_recorded_length    { 0 }
{}

void Buffer::init(float **buf, size_t length, float **dly_buf, size_t dly_buf_length) {
    _buffer = buf;
    _buffer_length = length;
    
    _win.init(buf, length);

    std::memset(dly_buf[0], 0, sizeof(float) * dly_buf_length);
    std::memset(dly_buf[1], 0, sizeof(float) * dly_buf_length);
    _dly_win.init(dly_buf, dly_buf_length);
    _dly_win.set_is_flex_length(true);

    clear();
};

void Buffer::shift_window() {
    _win.reset(true);
}

void Buffer::set_recording(const bool is_rec_on, const bool to_dly_buffer) {
    _write_main_window = !to_dly_buffer;
    if (!is_rec_on) {
        _win.set_recording(false);
        _dly_win.set_recording(false);
    }
    else if (_write_main_window) _win.set_recording(true);
    else _dly_win.set_recording(true);
    
};

void Buffer::read(size_t frame, float& out0, float& out1, const bool free) {
    if (free) {
        while (frame > _recorded_length) frame -= _recorded_length;
        out0 = _buffer[0][frame];
        out1 = _buffer[1][frame];
    }
    else {
        float win_out[2];
        if (_win.is_readable(frame)) {
            _win.read(frame, win_out[0], win_out[1]);
            out0 += win_out[0];
            out1 += win_out[1];
        }
        if (_dly_win.is_readable(frame)) {
            _dly_win.read(frame, win_out[0], win_out[1]);
            out0 += win_out[0];
            out1 += win_out[1];
        }
    }
};

void Buffer::write(const float in0, const float in1) {
    if (_win.is_recording()) {
        auto recorded_length = _win.write(in0, in1);
        _recorded_length = std::min(recorded_length, _buffer_length);
    }
    if (_dly_win.is_recording()) {
        _dly_win.write(in0, in1);
    }
};

void Buffer::wrap() {
    _write_main_window = !_write_main_window;
    _win.set_recording(_write_main_window);
    _dly_win.set_recording(!_write_main_window);
    
}

void Buffer::clear() {
    std::memset(_buffer[0], 0, sizeof(float) * _buffer_length);
    std::memset(_buffer[1], 0, sizeof(float) * _buffer_length);
    _win.reset(false);
    _dly_win.reset(false);
    _recorded_length = 0;
};
