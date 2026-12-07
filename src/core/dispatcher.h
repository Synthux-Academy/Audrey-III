#pragma once
#include <array>
#include <functional>

#include "nocopy.h"

namespace synthux {

template<uint8_t max_vox_count>
class Dispatcher {
public:
  Dispatcher():
    _note_on_count   { 0 },
    _vox_count       { max_vox_count },
    _stashed_vox_idx { kNone } {
    for (uint8_t i = 0; i < _vox_count; i++) {
      _notes[i] = kNone;
      _queue[i] = i;
      _active[i] = false;
    }
  }

  void note_on(uint8_t note) {
    if (_vox_count == 1) {
        _notes[0] = note;
        _queue[0] = 0;
        if (!_active[0]) _note_on_count++;
        _active[0] = true;
        _on_note_on(0, note, false);
        return;
    }
    auto vox = _vox_for_note(note);
    _notes[vox.index] = note;
    // Count sounding voices, not note-ons: a stolen voice is already active
    // and its previous note never gets an explicit NoteOff, so re-counting it
    // would leak _note_on_count.
    if (!_active[vox.index]) _note_on_count++;
    _active[vox.index] = true;
    _on_note_on(vox.index, note, vox.retrigger);
  }

  void note_off(uint8_t note) {
    _release_note(note);
  }

  bool is_mono() {
    return _vox_count == 1;
  }

  void set_mono(const bool mono) {
    all_off();
    _stashed_vox_idx = kNone;
    _vox_count = mono ? 1 : max_vox_count;
  }

  void set_stashing(const bool on)
  {
    _is_stashing = on;
    if (!on) _stashed_vox_idx = kNone;
  }
  bool is_stashing() const { return _is_stashing; }

  bool is_note_on(const uint8_t note) {
    for (auto i = 0; i < _vox_count; i++) {
      if (_notes[i] == note && _active[i]) return true;
    }
    return false;
  }

  uint8_t note_count() const {
    return _note_on_count;
  }
  // Last note given to a voice; kept after the release until the voice is reused
  uint8_t note(uint8_t vox) const {
    return _notes[vox];
  }

  // Releases every held note. While stashing, the stash stays: the last voice
  // released (or the one already stashed) keeps droning, as when the notes are
  // let go one by one. set_stashing(false) drops it.
  void all_off() {
      for (auto i = 0; i < _vox_count; i++) {
          if (_active[i]) _release_note(_notes[i]);
      }
  }

  void set_on_note_on(std::function<void(uint8_t, uint8_t, bool)> on_note_on) {
    _on_note_on = on_note_on;
  }

  void set_on_note_off(std::function<void(uint8_t)> on_note_off) {
    _on_note_off = on_note_off;
  }

  // Called instead of the note-off when the last note's voice is stashed (keeps droning)
  void set_on_stash(std::function<void(uint8_t)> on_stash) {
    _on_stash = on_stash;
  }

private:
  NOCOPY(Dispatcher)

  struct Voice {
    uint8_t index;
    bool retrigger;
  };

  Voice _vox_for_note(uint8_t note) {
      Voice vox;
      uint8_t queue_idx = kNone;
      uint8_t i;
    
      vox.retrigger = false;

      // If there's stashed coice, i.e. one which remains droning
      // after the last note is off, take it.
      if (_is_stashing && _stashed_vox_idx != kNone) {
        for (i = 0; i < _vox_count; i++) {
          if (_queue[i] == _stashed_vox_idx) {
            queue_idx = i;
            _stashed_vox_idx = kNone;
            break;
          }
        }
      }

      // If one of the voice plays (or played) this note
      // this voice going to be chosen.
      if (queue_idx == kNone) {
        for (i = 0; i < _vox_count; i++) {
            if (_notes[_queue[i]] != note) continue;
            queue_idx = i;
            break;
        }
      }

      // If it's different note, look for the free one.
      if (queue_idx == kNone) {
        // Find free voice enumerating in the queue order
        for (i = 0; i < _vox_count; i++) {
          if (!_active[_queue[i]]) {
              queue_idx = i;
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

  void _release_note(uint8_t note) {
    uint8_t i;
    for (i = 0; i < _vox_count; i++) {
      // Require the voice to be active: _notes[i] keeps its value after a
      // release (so a re-press of the same note can reuse the voice), and a
      // stolen voice may still carry an overwritten note number. Matching an
      // inactive voice here would fire a spurious note-off and underflow
      // _note_on_count on a double NoteOff.
      if (_notes[i] == note && _active[i]) {
        _active[i] = false;
        _note_on_count --;
        if (_is_stashing && _note_on_count == 0) {
          _stashed_vox_idx = i;
          if (_on_stash) _on_stash(i);
        }
        else {
          _on_note_off(i);
        }
        break;
      }
    }
  }

  static constexpr uint8_t kNone = 0xff;

  std::function<void(uint8_t vox, uint8_t num, bool steal)> _on_note_on;
  std::function<void(uint8_t vox)> _on_note_off;
  std::function<void(uint8_t vox)> _on_stash;

  std::array<bool, max_vox_count> _active;
  std::array<uint8_t, max_vox_count> _notes;
  std::array<uint8_t, max_vox_count> _queue;
  
  
  uint8_t _note_on_count;
  uint8_t _vox_count;
  uint8_t _stashed_vox_idx;
  bool _is_stashing;
};
};
