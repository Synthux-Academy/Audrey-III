#pragma once
#include <array>
#include <functional>
#include <stdint.h>
#include "event.h"
#include "../nocopy.h"

namespace spotykach {

template<uint8_t max_vox_count>
class Dispatcher {
public:
    Dispatcher():
    _note_on_count  { 0 },
    _vox_count      { max_vox_count } 
    {
        for (uint8_t i = 0; i < _vox_count; i++) {
            _queue[i] = i;
            _active[i] = false;
        }
    }

    void event_on(const Event* event) {
        if (_vox_count == 1) {
            _events[0] = event;
            _queue[0] = 0;
            _note_on_count = 1;
            _on_event_on(0, event);
            return;
        }
        auto vox = _vox_for_event(event);
        _events[vox.index] = event;
        _active[vox.index] = true;
        _note_on_count++;
        _on_event_on(vox.index, event);
    }

    void event_off(const Event* event) {
        _release_event(event);
    }

    bool is_mono() {
        return _vox_count == 1;
    }

    void set_mono() {
        all_off();
        _vox_count = 1;
    }

    void set_poly() {
        all_off();
        _vox_count = max_vox_count;
    }

    bool is_note_on(const uint8_t note) {
        for (auto i = 0; i < _vox_count; i++) {
            if (_events[i] == note && _active[i]) return true;
        }
        return false;
    }

    uint8_t has_events() {
        return _note_on_count > 0;
    }

    void all_off() {
        for (auto i = 0; i < _vox_count; i++) {
            if (_active[i]) _release_event(_events[i]);
        }
    }

    void set_on_event_on(std::function<void(const uint8_t, const Event*)> on_event_on) {
        _on_event_on = on_event_on;
    }

    void set_on_event_off(std::function<void(const uint8_t)> on_event_off) {
        _on_event_off = on_event_off;
    }

private:
    NOCOPY(Dispatcher)

    struct Voice {
        uint8_t index;
        bool retrigger;
    };

    Voice _vox_for_event(const Event* event) {
        Voice vox;
        uint8_t queue_idx = kNone;
        uint8_t i;
        
        // If one of the voice plays (or played) this note
        // this voice going to be chosen.
        // for (i = 0; i < _vox_count; i++) {
        //     if (_events[_queue[i]] != event) continue;
        //     vox.retrigger = false;
        //     queue_idx = i;
        //     break;
        // }

        // If it's different note, look for the free one.
        if (queue_idx == kNone) {
            // Find free voice enumerating in the queue order
            for (i = 0; i < _vox_count; i++) {
                if (!_active[_queue[i]]) {
                    queue_idx = i;
                    vox.retrigger = true;
                    break;
                }
            }
        }

        // If there's no voice found in previous
        // steps, take the first in the queue
        if (queue_idx == kNone) {
            queue_idx = 0;
            vox.retrigger = true;
        }

        // Take the voice from the queue.
        vox.index = _queue[queue_idx];

        // Move the taken voice to the end of the queue.
        for (i = queue_idx; i < _vox_count - 1; i++) {
            _queue[i] = _queue[i+1];
        }
        _queue[i] = vox.index;

        //
        return vox;
    }

    void _release_event(const Event* event) {
        uint8_t i;
        for (i = 0; i < _vox_count; i++) {
        if (_events[i] == event) {
            _active[i] = false;
            _note_on_count --;
            _on_event_off(i);
            break;
        }
        }
    }

    static constexpr uint8_t kNone = 0xff;

    std::function<void(const uint8_t, const Event*)> _on_event_on;
    std::function<void(const uint8_t)> _on_event_off;

    std::array<bool, max_vox_count> _active;
    std::array<const Event*, max_vox_count> _events;
    std::array<uint8_t, max_vox_count> _queue;

    uint8_t _note_on_count;
    uint8_t _vox_count;

    };
};
