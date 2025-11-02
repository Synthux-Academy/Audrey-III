#include "buffer.window.h"
#include <cstring>
#include "hann.h"
#include "expose.h"
#include "daisysp.h"

using namespace spotykach;

BufferWindow::BufferWindow():
_fade_curve     { Hann<kRecordFade>::curve },
_buffer         { nullptr },
_buffer_length  { 0 },
_feedback       { 0.95 }, //-3dB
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
    _buffer_size_kof = 1.f / length;
};

void BufferWindow::set_recording(const bool is_rec_on) {
    switch (_state) {
        case State::idle: 
            if (is_rec_on) {
                _write_head = _read_head - std::min(size_t(1), _read_head);
                _state = State::fadein;
                _fade_counter = 0;
            }
            break;
        
        case State::fadeout: break;
        
        default:
            if (!is_rec_on) {
                _state = State::fadeout;
                //wrap around and fade out
                if (!_is_cut) _write_head = 0;
            }
    }
};

void BufferWindow::set_feedback(const float val) { 
    auto dbfs = 60.f * (val - 1.f);
    _feedback = daisysp::pow10f(dbfs * 0.05f);
}

void BufferWindow::cut()
{
    _is_cut = true;
    _write_head = 0;
}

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

void BufferWindow::read(float frame, float& out0, float& out1) {
    // Wrap negative
    while (frame < 0) frame += _length;

    // Take integer part of the frame
    auto int_fr = static_cast<size_t>(frame);

    // Take fractional part
    auto frac_fr = frame - int_fr;
    
    // Read the buffer
    auto a0_m1 = 0.f;
    auto a1_m1 = 0.f;
    if (int_fr > 0) {
        auto ph_m1 = int_fr - 1;
        _read(ph_m1, a0_m1, a1_m1);
        _read_head = int_fr - 1;
    }
    else {
        _read_head = int_fr;
    }
    auto ph_p1 = int_fr + 1;
    auto ph_p2 = int_fr + 2;

    auto a0 = 0.f;
    auto a1 = 0.f;
    auto a0_p1 = 0.f;
    auto a1_p1 = 0.f;
    auto a0_p2 = 0.f;
    auto a1_p2 = 0.f;
    
    _read(int_fr, a0, a1);
    _read(ph_p1, a0_p1, a1_p1);
    _read(ph_p2, a0_p2, a1_p2);
    
    auto c0_0 = a0;
    auto c0_1 = a1;
    auto c1_0 = .5f * (a0_p1 - a0_m1);
    auto c1_1 = .5f * (a1_p1 - a1_m1);
    auto c2_0 = a0_m1 - 2.5f * a0 + 2.f * a0_p1 - .5f * a0_p2;
    auto c2_1 = a1_m1 - 2.5f * a1 + 2.f * a1_p1 - .5f * a1_p2;
    auto c3_0 = .5f * (a0_p2 - a0_m1) + 1.5f * (a0 - a0_p1);
    auto c3_1 = .5f * (a1_p2 - a1_m1) + 1.5f * (a1 - a1_p1);

    // Interpolate
    out0 = (((c3_0 * frac_fr + c2_0) * frac_fr + c1_0) * frac_fr + c0_0);
    out1 = (((c3_1 * frac_fr + c2_1) * frac_fr + c1_1) * frac_fr + c0_1);
}

void BufferWindow::_read(size_t frame, float& out0, float& out1) {
    if (frame >= _length) {
        frame -= _length;
    }

    auto offset_frame = frame + _offset;
    while (offset_frame > _buffer_length) offset_frame -= _buffer_length;

    out0 = _buffer[0][offset_frame];
    out1 = _buffer[1][offset_frame];
    
    _read_head = frame; 
};

void BufferWindow::write(const float in0, const float in1) {
    auto fade = 1.f;
    switch (_state) {
        case State::idle: return;
        case State::sustain: break;
        case State::fadein:
            fade = _fade_curve[_fade_counter];
            if (++_fade_counter == kRecordFade - 1) _state = State::sustain;
            break;

        case State::fadeout:
            fade = _fade_curve[_fade_counter];
            if (--_fade_counter == 0) {
                _is_cut = true;
                _state = State::idle;
            }
                
            break;
    }
    auto offset_write_head = _write_head + _offset;
    while (offset_write_head >= _buffer_length) offset_write_head -= _buffer_length;

    auto fb = (!_is_cut && _state == State::fadeout) ? 1.f : _feedback;

    //Write buffer
    _buffer[0][offset_write_head] = in0 * fade + _buffer[0][offset_write_head] * fb;
    _buffer[1][offset_write_head] = in1 * fade + _buffer[1][offset_write_head] * fb;

    //Advance write head
    _write_head ++;
    if (_is_cut) {
        if (_write_head == _length) {
            _write_head = 0;
        }
    }
    else {
        _length = std::max(_length, _write_head);
    }
};
