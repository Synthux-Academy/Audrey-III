#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <daisy_seed.h>

namespace synthux {
namespace audrey {

// The manual link: the interactive manual (synthux.academy/audrey/manual) talks to
// Audrey over USB MIDI with SysEx, protocol v1 (specs/ui/controls.md, "Manual link").
//
// The page says hello (and again every 2 s). Audrey answers every hello with its
// firmware version and the value of every control, then reports what changes, each
// control at most 30 times a second, until the page says goodbye or stops saying
// hello for 5 s. Nothing is sent before a hello, so music software never gets these
// messages. USB only, never the MIDI jack. It also answers MIDI's standard identity
// request with the firmware version, and the page's update-mode request.
//
// Everything here runs at tick rate (TIM5), where CoreMIDI parses and sends.
class ManualLink {
public:
    // Control ids (specs/ui/controls.md). Values are 0..kMax, or small counts.
    static constexpr uint8_t kIdKnobs         = 0;  // 13, in Hardware::AnalogControlId order
    static constexpr uint8_t kIdPlateTouched  = 16; // 8, plate 1-8: 0 or 1
    static constexpr uint8_t kIdPlatePressure = 24; // 8, plate 1-8
    static constexpr uint8_t kIdTap           = 32; // 0 or 1: the button down, not the ⇧ layer
    static constexpr uint8_t kIdBackButton    = 33; // 0 or 1
    static constexpr uint8_t kIdScale         = 40; // scale slot 0..2 (whatever scale the settings put there)
    static constexpr uint8_t kIdOctave        = 41; // 0..4 for -2..+2
    static constexpr uint8_t kIdDrone         = 42; // 0 or 1
    static constexpr uint8_t kIdAutoPump      = 43; // 0 or 1
    static constexpr uint8_t kIdSensitivity   = 44; // 0 low, 1 mid, 2 high
    static constexpr uint8_t kIdDucking       = 45; // 0 or 1
    static constexpr uint8_t kIdBodyTrack     = 46; // 0 or 1
    static constexpr uint8_t kIdReverbTime    = 47; // Tap + Abyss, over its range
    static constexpr uint8_t kIdPumpLength    = 48; // Tap + Pump, over its range
    static constexpr uint8_t kIdTempo         = 49; // BPM x 10
    static constexpr uint8_t kNumIds          = 50;

    static constexpr uint16_t kMax = 16383; // 14 bits, sent as two 7-bit bytes

    using Values = std::array<uint16_t, kNumIds>;

    explicit ManualLink(daisy::MidiUsbHandler& usb): _usb { usb } {}

    // A SysEx message from USB, without its F0 and F7
    void on_sysex(const uint8_t* data, size_t length, uint32_t now_ms);

    // True when reports are due; CoreUI then fills the values and calls report()
    bool report_due(uint32_t now_ms);
    // Queues what changed since the last report (everything after a hello)
    void report(const Values& current);

    bool is_on() const { return _on; }
    // The page asked for update mode: the app does what the 3 s back-button hold does
    bool update_mode_requested() const { return _update_requested; }

private:
    void _send_identity();
    void _send_state();
    void _queue(const uint8_t* data, size_t length);
    static bool _is_used(uint8_t id);
    static bool _is_continuous(uint8_t id);

    daisy::MidiUsbHandler& _usb;
    Values   _sent {};
    bool     _on = false;
    bool     _send_all = false;
    volatile bool _update_requested = false;
    uint32_t _last_hello_ms = 0;
    uint32_t _last_report_ms = 0;
};

};
};
