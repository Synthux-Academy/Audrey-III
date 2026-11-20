#include "manual.link.h"
#include "version.h"

using namespace daisy;
using namespace synthux::audrey;

namespace {

// SysEx framing: F0 <kMfr> 'S' 'X' <kProduct> <command> <data> F7. 0x7D is MIDI's
// non-commercial ID, a placeholder until Synthux registers its own: change it here
// and in the manual's link module together.
constexpr uint8_t kMfr      = 0x7D;
constexpr uint8_t kSx0      = 'S';
constexpr uint8_t kSx1      = 'X';
constexpr uint8_t kProduct  = 0x01; // Audrey III
constexpr uint8_t kProtocol = 1;

// Page to Audrey
constexpr uint8_t kCmdHello      = 0x01;
constexpr uint8_t kCmdBye        = 0x02;
constexpr uint8_t kCmdUpdateMode = 0x10; // followed by 'U' 'P' 'D'
// Audrey to page
constexpr uint8_t kCmdState      = 0x20; // protocol, firmware major, minor, patch
constexpr uint8_t kCmdChanges    = 0x21; // (id, value high 7 bits, value low 7 bits)...

// Identity reply: family 0x0001 (Synthux instruments), member 0x0003 (Audrey III)
constexpr uint8_t kFamily[2] = { 0x01, 0x00 };
constexpr uint8_t kMember[2] = { 0x03, 0x00 };

constexpr uint32_t kReportMs  = 33;   // each control at most 30 times a second
constexpr uint32_t kTimeoutMs = 5000; // the page says hello every 2 s
// A knob or a pressure must move this much (of kMax) to be reported: the knobs on
// the multiplexer wander 2-3 steps of 4096 (12 of 16383) under memory traffic
constexpr uint16_t kNoiseSteps = 24;
// Changes per message: 3 bytes each, 103 bytes with the framing (the queue takes 130)
constexpr size_t kMaxPerMessage = 32;
constexpr size_t kHeaderLen     = 6; // F0, kMfr, 'S', 'X', kProduct, command

}

void ManualLink::on_sysex(const uint8_t* d, size_t n, uint32_t now_ms)
{
    // MIDI's identity request (universal non-real-time): 7E <device> 06 01
    if (n == 4 && d[0] == 0x7E && d[2] == 0x06 && d[3] == 0x01) {
        _send_identity();
        return;
    }
    if (n < 5 || d[0] != kMfr || d[1] != kSx0 || d[2] != kSx1 || d[3] != kProduct) return;

    switch (d[4]) {
        case kCmdHello:
            // Every hello gets the version and every value, so the page also knows
            // Audrey is still there
            _on = true;
            _send_all = true;
            _last_hello_ms = now_ms;
            break;
        case kCmdBye:
            _on = false;
            break;
        case kCmdUpdateMode:
            if (n == 8 && d[5] == 'U' && d[6] == 'P' && d[7] == 'D') _update_requested = true;
            break;
        default: break;
    }
}

bool ManualLink::report_due(uint32_t now_ms)
{
    if (!_on) return false;
    if (now_ms - _last_hello_ms > kTimeoutMs) {
        // The page went away without a goodbye (tab closed, cable pulled)
        _on = false;
        return false;
    }
    if (!_send_all && now_ms - _last_report_ms < kReportMs) return false;
    _last_report_ms = now_ms;
    return true;
}

void ManualLink::report(const Values& current)
{
    if (_send_all) _send_state();

    uint8_t msg[kHeaderLen + 3 * kMaxPerMessage + 1] = { 0xF0, kMfr, kSx0, kSx1, kProduct, kCmdChanges };
    size_t count = 0;
    const auto flush = [&]() {
        if (count == 0) return;
        msg[kHeaderLen + 3 * count] = 0xF7;
        _queue(msg, kHeaderLen + 3 * count + 1);
        count = 0;
    };

    for (uint8_t id = 0; id < kNumIds; id++) {
        if (!_is_used(id)) continue;
        const uint16_t v    = current[id] > kMax ? kMax : current[id];
        const uint16_t last = _sent[id];
        bool changed = v != last;
        if (changed && !_send_all && _is_continuous(id)) {
            // Small wander isn't reported; the ends always are, so a knob turned all
            // the way shows all the way
            const uint16_t diff = v > last ? v - last : last - v;
            changed = diff >= kNoiseSteps || v == 0 || v == kMax;
        }
        if (!changed && !_send_all) continue;

        _sent[id] = v;
        auto* e = &msg[kHeaderLen + 3 * count];
        e[0] = id;
        e[1] = static_cast<uint8_t>(v >> 7);
        e[2] = static_cast<uint8_t>(v & 0x7F);
        if (++count == kMaxPerMessage) flush();
    }
    flush();
    _send_all = false;
}

void ManualLink::_send_identity()
{
    const uint8_t msg[] = {
        0xF0, 0x7E, 0x7F, 0x06, 0x02, kMfr,
        kFamily[0], kFamily[1], kMember[0], kMember[1],
        kFirmwareVersion.major, kFirmwareVersion.minor, kFirmwareVersion.patch, 0x00,
        0xF7
    };
    _queue(msg, sizeof(msg));
}

void ManualLink::_send_state()
{
    const uint8_t msg[] = {
        0xF0, kMfr, kSx0, kSx1, kProduct, kCmdState,
        kProtocol, kFirmwareVersion.major, kFirmwareVersion.minor, kFirmwareVersion.patch,
        0xF7
    };
    _queue(msg, sizeof(msg));
}

void ManualLink::_queue(const uint8_t* data, size_t length)
{
    #ifndef DEBUG
    _usb.EnqueueMessage(MidiTxMessage(data, length));
    #else
    (void)data; (void)length; // DEBUG builds use the USB port for the log, not MIDI
    #endif
}

bool ManualLink::_is_used(uint8_t id)
{
    return id < kIdKnobs + 13
        || (id >= kIdPlateTouched && id <= kIdBackButton)
        || (id >= kIdScale && id <= kIdTempo);
}

bool ManualLink::_is_continuous(uint8_t id)
{
    return id < kIdKnobs + 13
        || (id >= kIdPlatePressure && id < kIdPlatePressure + 8)
        || id == kIdReverbTime || id == kIdPumpLength;
}
