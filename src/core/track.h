#pragma once

#include <inttypes.h>
#include <array>
#include <functional>
#include "event.h"
#include "../nocopy.h"

namespace spotykach {

class Track {
public:
    static constexpr uint16_t kSliceLength = 16;
    static constexpr uint16_t kSlicesCount = 8;
    static constexpr uint16_t kLength = kSlicesCount * kSliceLength;

    Track();
    ~Track() = default;

    void init(Event* buf);

    void tick();
    Event* event() const { return _current_event; }
    
    void add_event(const Event*);
    void add_p1(const float);
    void add_p2(const float);
    void add_p3(const float);
    void add_p4(const float);
    
    void set_recording(const bool value);
    bool is_recording() const { return _is_recording || _is_pending; };
    
    void set_clearing(const bool value) { _is_clearing = value; }
    bool is_empty() const { return _is_empty; }
    void clear();
    void stop();
    void rewind();

private:
    NOCOPY(Track)

    void _clear(uint16_t slot) { _slice[slot]->on = false; }
    void _make_slice();
    void _advance_write_slot();
    void _advance_read_slot();

    static constexpr uint16_t kTicksPerSlot = 2;
    static constexpr uint16_t kNone = 0xffff;

    std::array<Event*, kSliceLength> _slice;

    Event* _buffer;
    Event* _current_event;

    uint16_t _tick_counter;

    uint16_t _write_slot;
    uint16_t _read_slot;
    uint16_t _slice_slot;
    uint16_t _last_hit_slot;

    uint16_t _rec_counter;
    uint16_t _rec_start;
    uint16_t _rec_end;

    bool _is_pending;
    bool _is_recording;
    bool _is_clearing;
    bool _is_empty;
};

};
