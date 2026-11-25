#include "core.midi.h"
#include "transfer/protocol.h"
#include <algorithm>

using namespace synthux::audrey;
using namespace daisy;

CoreMIDI::CoreMIDI(Hardware& hw, Core& core):
_hw   { hw },
_core { core }
{}

bool CoreMIDI::_is_processable(const daisy::MidiEvent& event) const
{
    if (event.type == MidiMessageType::SystemRealTime || event.type == MidiMessageType::SystemCommon) return true;
    const auto channel = _channel;
    return channel == 0 || event.channel == channel - 1; // libDaisy's channel is 0-based
}

bool CoreMIDI::process()
{
    auto has_clock = false;
    
    _hw.midi_uart.Listen();
    while(_hw.midi_uart.HasEvents()) {
        auto event = _hw.midi_uart.PopEvent();
        if (_is_processable(event)) {
            has_clock = _process_event(event, false) || has_clock;
        }
    }

    #ifndef DEBUG
    if (_usb_enabled) {
        _hw.midi_usb.Listen();
        while(_hw.midi_usb.HasEvents()) {
            auto event = _hw.midi_usb.PopEvent();
            if (_is_processable(event)) {
                has_clock = _process_event(event, true) || has_clock;
            }
        }
        if (_transfer_reply >= 0) {
            uint8_t reply[usb_transfer::sysex::kReplySize];
            auto size = usb_transfer::sysex::reply(transfer::kSysExSignature, static_cast<uint8_t>(_transfer_reply), reply);
            _hw.midi_usb.SendMessage(reply, size);
            _transfer_reply = -1;
        }
    }
    #endif

    // Modified libDaisy MIDI handlers require explicit call to transmit
    // enqueued messages instead of blocking every time a message is sent
    _hw.midi_uart.TransmitEnqueuedMessages();
    #ifndef DEBUG
    if (_usb_enabled) _hw.midi_usb.TransmitEnqueuedMessages();
    #endif

    return has_clock;
}

bool CoreMIDI::_process_event(daisy::MidiEvent& event, const bool is_usb)
{
    switch(event.type)
    {
        case MidiMessageType::SystemCommon: {
            // The web page's request to enter USB transfer mode; data comes without F0/F7.
            // Only over USB: the reply has to go back the same way.
            if (is_usb && event.sc_type == SystemCommonType::SystemExclusive
                && usb_transfer::sysex::is_enter(transfer::kSysExSignature, event.sysex_data, event.sysex_message_len)) {
                _transfer_requested = true;
            }
        } break;
        case MidiMessageType::SystemRealTime: {
            return event.srt_type == SystemRealTimeType::TimingClock;
        }
        case MidiMessageType::NoteOn: {
            auto e = event.AsNoteOn();
            if (_on_note_on) _on_note_on(e.note, e.velocity);
        } break;
        case MidiMessageType::NoteOff: {
            auto e = event.AsNoteOff();
            if (_on_note_off) _on_note_off(e.note);
        } break;
        case MidiMessageType::ControlChange: {
            auto e = event.AsControlChange();
            if (_on_cc) _on_cc(e.control_number, std::clamp(e.value / 127.f, 0.f, 1.f));
        } break;
        case MidiMessageType::ChannelPressure: {
            auto e = event.AsChannelPressure();
            if (_on_cc) _on_cc(CC::FakeAftertouch, std::clamp(e.pressure / 127.f, 0.f, 1.f));
        } break;

        default: break;
    };

    return false;
}
