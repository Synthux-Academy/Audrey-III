#include "buffer.h"
#include <cstring>
#include <algorithm>
#include "expose.h"

using namespace spotykach;

void Buffer::init(float **buf, const size_t length) {
    _win.init(buf, length);

    clear();
};

void Buffer::shift_window() {
    _win.reset(true);
}

void Buffer::set_recording(const bool is_rec_on) {
    _win.set_recording(is_rec_on);
};

void Buffer::read(const float frame, float& out0, float& out1) {
    float win_out[2];
    _win.read(frame, win_out[0], win_out[1]);
    out0 += win_out[0];
    out1 += win_out[1];
};

void Buffer::write(const float in0, const float in1) {
    if (_win.is_recording()) {
        _win.write(in0, in1);
    }
};

void Buffer::clear() {
    _win.reset(false);
};
