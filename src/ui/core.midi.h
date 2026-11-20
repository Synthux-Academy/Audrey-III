#pragma once

#include <functional>
#include <daisy_seed.h>
#include "core/core.h"
#include "hw/hardware.h"

namespace synthux {
namespace audrey {

class CoreMIDI {
public:
    enum CC: uint8_t {
        FakeAftertouch  = 0xff,
        Pump            = 3
    };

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
    // SysEx from USB only (the manual link), without its F0 and F7
    void set_on_usb_sysex(std::function<void(const uint8_t* data, const size_t length)> on_usb_sysex)
    {
        _on_usb_sysex = on_usb_sysex;
    }

private:
    bool _process_event(daisy::MidiEvent&);

    std::function<void(const uint8_t note, const uint8_t velocity)> _on_note_on;
    std::function<void(const uint8_t note)> _on_note_off;
    std::function<void(const uint8_t control_number, const float value)> _on_cc;
    std::function<void(const uint8_t* data, const size_t length)> _on_usb_sysex;

    Hardware& _hw;
    Core&     _core;
};

};
};
