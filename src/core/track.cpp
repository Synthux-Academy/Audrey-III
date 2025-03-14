#include "track.h"
#include <cstring>
#include "../expose.h"

using namespace spotykach;

Track::Track():
_buffer          { nullptr },
_current_event   { nullptr },
_tick_counter    { 0 },
_slot            { 0 },
_current_slot    { 0 },
_last_hit_slot   { kNone },
_slice_counter   { 0 },
_rec_counter     { 0 },
_rec_start       { kNone },
_rec_end         { kNone },
_buffer_read_pos { 0 }, 
_is_pending      { false },
_is_recording    { false },
_is_clearing     { false },
_is_empty        { true }
{};


void Track::init(Event* buf) {
    _buffer = buf;
    clear();
};

void Track::tick() {
    // Remember current slot
    auto slot = _slot;
    // The slot is advanced every two ticks,
    // and one tick before actual onset position.
    if (++_tick_counter == 2) {
        _tick_counter = 0;
        // Advance and wrap the current slot.
        if (++_slot == _slice.size()) {
            if (!_is_recording) _make_slice();
            if (++_slice_counter == kSlicesCount) _slice_counter = 0;
            _slot = 0;
        }
        _advance_current_slot();
        // Clear slot if in clearing mode.
        if (_is_clearing) _clear(_current_slot);
    }

    if (_is_recording) _rec_counter++;

    // If the slot was not advanced
    // it means we're at the onset possion,
    // and if this position is not empty
    // in the slice array - the drum should be triggered.
    // A check against _last_hit_slot is
    // to prevent double triggering during recording.Whts
    if (slot == _slot && _slice[_slot]->on && _slot != _last_hit_slot) {
        _current_event = _slice[_slot];
    }
    else {
        _current_event = nullptr;
    }
    // Reset last hit slot.
    _last_hit_slot = kNone;
};

void Track::set_recording(const bool value) {
    if (_is_recording && !value) {
        auto contignuous_slot = _current_slot;
        if (_rec_end == kNone) {
            _rec_end = contignuous_slot;
            if (_rec_counter > kLength) _rec_start = contignuous_slot - 1;
        }
        //Fill the remainder of the slice
        auto remainder = kSliceLength - _slot;
        if (remainder > 0) {
            uint16_t s = 0;
            _buffer_read_pos = _rec_start;
            while (s < remainder) {
                _slice[_slot + s] = (_buffer + _buffer_read_pos);
                _advance_read_pos();
                s++;
            }
        }

        _is_recording = false;
    }

    if (!_is_recording && value) {
        _is_pending = true;
        _rec_counter = 0;
    }
    else if (!value) {
        _is_pending = false;
    }
};

void Track::add_event(const Event *event) {
    auto contignuous_slot = _current_slot;
    
    if (_is_pending) {
        if (_rec_start == kNone) {
            _rec_start = contignuous_slot;
        }
        _is_recording = true;
        _is_pending = false;
    }

    if (_is_recording) {
        auto e = (_buffer + contignuous_slot);
        e->on = event->on;
        e->one_shot = event->one_shot;
        _last_hit_slot = _slot;
        _is_empty = false;
    }
};

void Track::add_p1(const float value) {
    if (!is_recording()) return;
    // auto contignuous_slot = _current_slot;
    // auto e = (_buffer + contignuous_slot);
    auto e = _slice[_slot];
    e->p1 = value;
    e->p1_on = true;
}

void Track::add_p2(const float value) {
    if (!is_recording()) return;
    // auto contignuous_slot = _current_slot;
    // auto e = (_buffer + contignuous_slot);
    auto e = _slice[_slot];
    e->p2 = value;
    e->p2_on = true;
}

void Track::add_p3(const float value) {
    if (!is_recording()) return;
    // auto contignuous_slot = _current_slot;
    // auto e = (_buffer + contignuous_slot);
    auto e = _slice[_slot];
    e->p3 = value;
    e->p3_on = true;
}

void Track::add_p3(const float value) {
    if (!is_recording()) return;
    // auto contignuous_slot = _current_slot;
    // auto e = (_buffer + contignuous_slot);
    auto e = _slice[_slot];
    e->p4 = value;
    e->p4_on = true;
}

void Track::rewind() {
  _slot = 0;
  _tick_counter = 0;
  _slice_counter = 0;
  _current_event = nullptr;
};

void Track::clear() {
    rewind();
    std::memset(_buffer, 0, sizeof(Event) * kLength);
    _is_empty = true;
}

void Track::_make_slice() {
    for (uint16_t i = 0; i < kSliceLength; i++) {
        _slice[i] = (_buffer + _buffer_read_pos);
        _advance_read_pos();
    }
};

void Track::_advance_read_pos() {
    _buffer_read_pos ++;
    if (_buffer_read_pos == kLength) _buffer_read_pos = 0;
    else if (_buffer_read_pos == _rec_end) _buffer_read_pos = _rec_start;
};


void Track::_advance_current_slot() {
    if (_current_slot == kLength) _current_slot = 0;
    else if (_current_slot == _rec_end) _current_slot = _rec_start;
    else _current_slot ++;
}