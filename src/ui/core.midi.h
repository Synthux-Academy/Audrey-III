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

    void process();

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
    void set_on_start(std::function<void()> on_start)
    {
        _on_start = on_start;
    }
    void set_on_stop(std::function<void()> on_stop)
    {
        _on_stop = on_stop;
    }
    void set_on_clock(std::function<void()> on_clock)
    {
        _on_clock = on_clock;
    }

private:
    void _process_event(daisy::MidiEvent&);
    void _process_realtime(daisy::MidiEvent&);
    void _process_note_on(daisy::NoteOnEvent&);
    void _process_note_off(daisy::NoteOffEvent&);
    void _process_cc(daisy::ControlChangeEvent&);

    std::function<void(const uint8_t note, const uint8_t velocity)> _on_note_on;
    std::function<void(const uint8_t note)> _on_note_off;
    std::function<void(const uint8_t control_number, const float value)> _on_cc;
    std::function<void()> _on_start;
    std::function<void()> _on_stop;
    std::function<void()> _on_clock;

    Hardware& _hw;
    Core&     _core;
};

};
};
