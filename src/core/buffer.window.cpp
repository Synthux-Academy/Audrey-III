#include "buffer.window.h"
#include <cstring>
#include "hann.h"

using namespace spotykach;

BufferWindow::BufferWindow():
_fade_curve     { Hann<kSliceSlope>::curve },
_buffer         { nullptr },
_buffer_length  { 0 },
_offset         { 0 },
_length         { 0 },
_write_head     { 0 },
_read_head      { 0 },
_fade_counter   { 0 },
_state          { State::idle },
_is_cut         { false }
{}

void BufferWindow::init(float **buf, size_t length) {
    _buffer = buf;
    _buffer_length = length;
};

void BufferWindow::set_recording(const bool is_rec_on) {
    switch (_state) {
        case State::idle: 
            if (is_rec_on) {
                _write_head = _read_head - std::min(size_t(1), _read_head);
                _state = State::fadein;
            }
            break;
        
        case State::fadeout: break;
        
        default:
            if (!is_rec_on) _state = State::fadeout;
    }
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
    _state = State::idle;
};

void BufferWindow::wrap() {         
    _write_head = 0;
    _wrap_counter = kSliceSlope - 1;
}

void BufferWindow::read(size_t frame, float& out0, float& out1) {
    while (frame >= _length) frame -= _length;
    while (frame < 0) frame += _length;

    auto offset_frame = frame + _offset;
    while (offset_frame > _buffer_length) offset_frame -= _buffer_length;

    out0 = _buffer[0][offset_frame];
    out1 = _buffer[1][offset_frame];
    
    _read_head = frame;
};

void BufferWindow::write(const float in0, const float in1) {
    auto att = 1.f;
    switch (_state) {
        case State::idle: return;
        case State::sustain: break;
        case State::fadein:
            att = _fade_curve[_fade_counter];
            if (++_fade_counter == kSliceSlope - 1) _state = State::sustain;
            break;

        case State::fadeout:
            att = _fade_curve[_fade_counter];
            if (--_fade_counter == 0) {
                _is_cut = true;
                _state = State::idle;
            }
                
            break;
    }
    auto offset_write_head = _write_head + _offset;
    while (offset_write_head >= _buffer_length) offset_write_head -= _buffer_length;

    //Write buffer
    auto att_inv = std::clamp(1.f - att, 0.f, 1.f);
    _buffer[0][offset_write_head] = in0 * att + _buffer[0][offset_write_head] * att_inv;
    _buffer[1][offset_write_head] = in1 * att + _buffer[1][offset_write_head] * att_inv;
    
    if (_wrap_counter > 0) {
        auto mirror_head = offset_write_head + _length - 1;
        while (mirror_head >= _buffer_length) mirror_head -= _buffer_length;
        _buffer[0][mirror_head] = in0;
        _buffer[1][mirror_head] = in1;
        _wrap_counter --;
    }

    //Advance write head
    _write_head ++;
    if (_is_cut) {
        if (_write_head == _length) _write_head = 0;
    }
    else {
        _length = _write_head;
    }
};
