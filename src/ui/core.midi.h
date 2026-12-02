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

    // MIDI system real-time messages received in one process() call
    struct SysRealtime {
        bool     start  = false; // a Start (FA) arrived
        uint32_t pulses = 0;     // Timing Clocks (F8), only those after the last Start if there was one
    };
    SysRealtime process();

    // 0 = all, 1..16 (Settings::Data::midi_channel). Channel messages on other
    // channels are dropped; system messages always pass.
    void set_channel(const uint8_t channel) { _channel = channel; }

    // USB transfer mode (src/transfer/usb.transfer.*) /////////////////
    // Off while the port is CDC: process() then leaves USB MIDI alone
    void set_usb_enabled(const bool on) { _usb_enabled = on; }
    // The SysEx enter request arrived over USB MIDI (set in tick(), taken in the main loop)
    bool take_transfer_request()
    {
        auto is_requested = _transfer_requested;
        _transfer_requested = false;
        return is_requested;
    }
    // The reply to the enter request goes out from the next process()
    void reply_transfer(const uint8_t status) { _transfer_reply = status; }
    bool is_transfer_reply_pending() const { return _transfer_reply >= 0; }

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
    bool _is_processable(const daisy::MidiEvent&) const;
    void _process_event(daisy::MidiEvent&, const bool is_usb, SysRealtime& realtime);

    std::function<void(const uint8_t note, const uint8_t velocity)> _on_note_on;
    std::function<void(const uint8_t note)> _on_note_off;
    std::function<void(const uint8_t control_number, const float value)> _on_cc;

    Hardware& _hw;
    Core&     _core;

    volatile uint8_t _channel { 0 };
    volatile bool    _usb_enabled { true };
    volatile bool    _transfer_requested { false };
    volatile int16_t _transfer_reply { -1 };
};

};
};
