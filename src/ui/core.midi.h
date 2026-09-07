#pragma once

#include <functional>
#include <daisy_seed.h>
#include "core/core.h"
#include "hw/hardware.h"

namespace synthux {
namespace audrey {

class CoreMIDI {
public:
    CoreMIDI(Hardware&, Core&);
    ~CoreMIDI() = default;

    bool process(); // returns true if there's clock

    void set_on_note_on(std::function<void(const uint8_t note, const uint8_t velocity)> on_note_on)
    {
        _on_note_on = on_note_on;
    }
    void set_on_note_off(std::function<void(const uint8_t note)> on_note_off)
    {
        _on_note_off = on_note_off;
    }
    void set_on_cc(std::function<void(const uint8_t control_number, const float value)> on_cc)
    {
        _on_cc = on_cc;
    }

private:
    bool _process_event(daisy::MidiEvent&);
    bool _process_realtime(daisy::MidiEvent&);
    void _process_note_on(daisy::NoteOnEvent&);
    void _process_note_off(daisy::NoteOffEvent&);
    void _process_cc(daisy::ControlChangeEvent&);

    std::function<void(const uint8_t note, const uint8_t velocity)> _on_note_on;
    std::function<void(const uint8_t note)> _on_note_off;
    std::function<void(const uint8_t control_number, const float value)> _on_cc;

    Hardware& _hw;
    Core&     _core;
};

};
};
