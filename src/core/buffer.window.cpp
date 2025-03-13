#include "buffer.window.h"
#include <cstring>

using namespace spotykach;

BufferWindow::BufferWindow():
_buffer         { nullptr },
_buffer_length  { 0 },
_offset         { 0 },
_length         { 0 },
_write_head     { 0 },
_read_head      { 0 },
_env_position   { 0 },
_is_cut         { false },
_is_recording   { false }
{}

void BufferWindow::init(float **buf, size_t length) {
    _buffer = buf;
    _buffer_length = length;
};

void BufferWindow::set_recording(const bool is_rec_on) {
    if (!_is_recording && is_rec_on) {
        _write_head = _read_head;
    }
    else if (_is_recording && !is_rec_on) {
        _is_cut = _length > 0;
    }
    _is_recording = is_rec_on;
};

void BufferWindow::reset(const bool shift) {
    if (shift) {
        _offset += _length;
        while (_offset >= _buffer_length) {
            _offset -= _buffer_length;
        }
    }
    else {
        _offset = 0;
        auto size = sizeof(float) * _buffer_length;
        std::memset(_buffer[0], 0, size);
        std::memset(_buffer[1], 0, size);
    }
    _write_head = 0;
    _read_head = 0;
    _length = 0;
    _is_cut = false;
    _is_recording = false;
};

void BufferWindow::read(size_t frame, float& out0, float& out1) {
    while (frame >= _length) frame -= _length;
    while (frame < 0) frame += _length;

    auto offset_frame = frame + _offset;
    while (offset_frame > _buffer_length) offset_frame -= _buffer_length;

    out0 = _buffer[0][offset_frame];
    out1 = _buffer[1][offset_frame];
    
    _read_head = frame;
};

size_t BufferWindow::write(const float in0, const float in1) {
    auto offset_write_head = _write_head + _offset;
    auto recorded_length = offset_write_head;
    while (offset_write_head >= _buffer_length) offset_write_head -= _buffer_length;

    //Write buffer
    _buffer[0][offset_write_head] = in0;
    _buffer[1][offset_write_head] = in1;
    
    //Advance write head
    _write_head ++;
    if (_is_cut) {
        if (_write_head == _length) {
            _write_head = 0;
        }
    }
    else {
        _length = _write_head;
    }

    return recorded_length;
};

void BufferWindow::set_is_flex_length(const bool val) { 
    _is_flex_length = val; 
    if (_is_flex_length) _is_cut = false;
}
