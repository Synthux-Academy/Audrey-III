#include "buffer.h"
#include <cstring>
#include <algorithm>
#include "../expose.h"

using namespace spotykach;

void Buffer::init(float **buf_a, float **buf_b, const size_t length) {
    _win_a.init(buf_a, length);
    _win_b.init(buf_b, length);
    _win_b.set_is_flex_length(true);

    clear();
};

void Buffer::shift_window() {
    _win_a.reset(true);
    _win_b.reset(true);
}

void Buffer::set_recording(const bool is_rec_on) {
    _write_main_window = true;
    if (!is_rec_on) {
        _win_a.set_recording(false);
        _win_b.set_recording(false);
    }
    else if (_write_main_window) _win_a.set_recording(true);
    else _win_b.set_recording(true);
    
};

void Buffer::read(size_t frame, float& out0, float& out1) {
    float win_out[2];
    _win_a.read(frame, win_out[0], win_out[1]);
    out0 += win_out[0];
    out1 += win_out[1];
    // _win_b.read(frame, win_out[0], win_out[1]);
    // out0 += win_out[0];
    // out1 += win_out[1];
};

void Buffer::write(const float in0, const float in1) {
    if (_win_a.is_recording()) {
        _win_a.write(in0, in1);
    }
    if (_win_b.is_recording()) {
        _win_b.write(in0, in1);
    }
};

void Buffer::wrap() {
    _write_main_window = !_write_main_window;
    _win_a.set_recording(_write_main_window);
    _win_b.set_recording(!_write_main_window);
    
}

void Buffer::clear() {
    _win_a.reset(false);
    _win_b.reset(false);
};
