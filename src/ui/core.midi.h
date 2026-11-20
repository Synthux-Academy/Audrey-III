#pragma once

#include <functional>
#include <daisy_seed.h>
#include "core/core.h"
#include "hw/hardware.h"

namespace synthux {
namespace audrey {

class CoreMIDI {
public:
    // Control changes, see specs/ui/controls.md#midi. Channel pressure comes
    // through the CC callback as FakeAftertouch.
    enum CC: uint8_t {
        Pump            = 3,   // trigger, any value
        OutputLevel     = 7,
        EchoRepeats     = 12,
        EchoSpeed       = 13,  // free time; ends a division
        EchoDivision    = 14,  // kEchoDivisions zones
        Tune            = 20,
        TuneSemitones   = 21,  // -12..+12, 64 = 0
        InputLevel      = 22,
        InputDucking    = 23,  // off / on
        PumpAmount      = 24,
        PumpLength      = 25,
        PumpInterval    = 26,  // 1/4, 1/2, 1 bar
        Body            = 70,
        Feedback        = 71,
        Decay           = 72,
        LowPass         = 74,
        HighPass        = 81,
        BodyTracking    = 85,  // off / on
        Drone           = 86,  // off / on
        AutoPump        = 87,  // off / on
        Mode            = 88,  // mode 1, 2, 3
        ReverbDecay     = 90,
        ReverbSend      = 91,
        EchoSend        = 92,
        AllSoundOff     = 120,
        AllNotesOff     = 123,
        FakeAftertouch  = 0xff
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
    bool usb_enabled() const { return _usb_enabled; }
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
    // Poly aftertouch, in process() (the timer interrupt), pressure 0..127
    void set_on_poly_aftertouch(std::function<void(const uint8_t note, const uint8_t pressure)> on_poly_aftertouch)
    {
        _on_poly_aftertouch = on_poly_aftertouch;
    }
    // Pitch bend, in process() (the timer interrupt), -8192..8191
    void set_on_pitch_bend(std::function<void(const int16_t value)> on_pitch_bend)
    {
        _on_pitch_bend = on_pitch_bend;
    }
    // Called in process() (the timer interrupt) with the raw value, 0..127
    void set_on_cc(std::function<void(const uint8_t control_number, const uint8_t value)> on_cc)
    {
        _on_cc = on_cc;
    }
    // SysEx from USB only (the manual link), without its F0 and F7
    void set_on_usb_sysex(std::function<void(const uint8_t* data, const size_t length)> on_usb_sysex)
    {
        _on_usb_sysex = on_usb_sysex;
    }

private:
    bool _is_processable(const daisy::MidiEvent&) const;
    void _process_event(daisy::MidiEvent&, const bool is_usb, SysRealtime& realtime);

    std::function<void(const uint8_t note, const uint8_t velocity)> _on_note_on;
    std::function<void(const uint8_t note)> _on_note_off;
    std::function<void(const uint8_t control_number, const uint8_t value)> _on_cc;
    std::function<void(const uint8_t note, const uint8_t pressure)> _on_poly_aftertouch;
    std::function<void(const int16_t value)> _on_pitch_bend;
    std::function<void(const uint8_t* data, const size_t length)> _on_usb_sysex;

    Hardware& _hw;
    Core&     _core;

    volatile uint8_t _channel { 0 };
    volatile bool    _usb_enabled { true };
    volatile bool    _transfer_requested { false };
    volatile int16_t _transfer_reply { -1 };
};

};
};
