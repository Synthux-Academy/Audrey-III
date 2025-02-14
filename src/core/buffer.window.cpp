#include "buffer.window.h"

#include "hann.h"
#include "slope.h"

#include "../expose.h"

using namespace spotykach;

BufferWindow::BufferWindow():
_buffer         { nullptr },
_buffer_length  { 0 },
_offset         { 0 },
_length         { 0 },
_write_head     { 0 },
_read_head      { 0 },
_env_position   { 0 },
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
                _write_head = 0;
                _env_position = 0;
                _state = State::fadein;  
            }
            break;


        default:
            if (!is_rec_on) {
                _state = State::fadeout;
            }
            break;
    }
};

void BufferWindow::reset(const bool shift) {
    if (shift) {
        _offset += _length;
        while (_offset >= _buffer_length) {
            _offset -= _buffer_length;
        }
    }
    else _offset = 0;
    _write_head = 0;
    _read_head = 0;
    _length = 0;
    _is_cut = false;
    _state = State::idle;
};

void BufferWindow::read(size_t frame, float& out0, float& out1) {
    if (!_is_flex_length) { 
        while (frame >= _length) frame -= _length;
    }
    else if (_length > kBufferSlope && frame >= _length) {
        out0 = 0;
        out1 = 0;
        return;
    }
    
    Expose::values().read = true;

    auto offset_frame = frame + _offset;
    while (offset_frame > _buffer_length) offset_frame -= _buffer_length;
    out0 = _buffer[0][offset_frame];
    out1 = _buffer[1][offset_frame];
    _read_head = frame;
};

size_t BufferWindow::write(const float in0, const float in1) {
    switch (_state) {
    case State::idle: 
        return 0;

    case State::fadein:
        if (_env_position == kBufferSlope - 1) { 
            _state = State::sustain;
        }
        else {
            _env_position ++;
        }
        break;

    case State::sustain: 
        break;

    case State::fadeout:
        if (_env_position == 0) {
            _state = State::idle;
            if (!_is_flex_length) _is_cut = true;
        }
        else {
            _env_position --;
        }
        break;
    }
    // Calculate fade in/out attenuation
    auto rec_attenuation = _attenuation(_env_position);
    
    auto offset_write_head = _write_head + _offset;
    auto recorded_length = offset_write_head;
    while (offset_write_head >= _buffer_length) offset_write_head -= _buffer_length;

    //Write buffer
    if (_is_cut) {
        _buffer[0][offset_write_head] += in0 * rec_attenuation;
        _buffer[1][offset_write_head] += in1 * rec_attenuation;
    }
    else {
        _buffer[0][offset_write_head] = in0 * rec_attenuation;
        _buffer[1][offset_write_head] = in0 * rec_attenuation;
    }
    
    //Advance write head
    _write_head ++;
    if (_is_cut && _write_head == _length) {
        _write_head = 0;
    }
    else {
        _length = _write_head;
    }

    return recorded_length;
};

float BufferWindow::_attenuation(const size_t position) {
    return static_cast<float>(position) / static_cast<float>(kBufferSlope - 1);
};

void BufferWindow::set_is_flex_length(const bool val) { 
    _is_flex_length = val; 
    if (_is_flex_length) _is_cut = false;
  }

bool BufferWindow::is_readable(const size_t frame) {
    switch (_state) {
      case State::idle: return true;
      case State::fadein: return frame > kBufferSlope;
      case State::fadeout: return frame < kBufferSlope;
      default: return false;
    }
};
