#include "core.midi.h"
#include "transfer/protocol.h"
#include <algorithm>
#include "hw/integrated/rest_mode.h"

using namespace synthux::audrey;
using namespace daisy;

CoreMIDI::CoreMIDI(Hardware& hw, Core& core):
_hw   { hw },
_core { core }
{}

bool CoreMIDI::_is_processable(const daisy::MidiEvent& event) const
{
    if (event.type == MidiMessageType::SystemRealTime || event.type == MidiMessageType::SystemCommon) return true;
    // The _channel itself is volatile, so this minimizes fresh reads
    const auto channel = _channel;
    return channel == 0 || event.channel == channel - 1; // libDaisy's channel is 0-based
}

CoreMIDI::SysRealtime CoreMIDI::process()
{
    SysRealtime realtime;
    
    _hw.midi_uart.Listen();
    while(_hw.midi_uart.HasEvents()) {
        auto event = _hw.midi_uart.PopEvent();
        rest::GetActivity().Note(rest::Source::Midi); // TIM5 tick: the only writer
        if (_is_processable(event)) {
            _process_event(event, false, realtime);
        }
    }

    #ifndef DEBUG
    if (_usb_enabled) {
        _hw.midi_usb.Listen();
        while(_hw.midi_usb.HasEvents()) {
            auto event = _hw.midi_usb.PopEvent();
            // SysEx isn't playing: an open manual tab saying hello every 2 s (the
            // manual link) mustn't keep Audrey from resting
            if (event.type != MidiMessageType::SystemCommon || event.sc_type != SystemCommonType::SystemExclusive) {
                rest::GetActivity().Note(rest::Source::Midi);
            }
            if (_is_processable(event)) {
                _process_event(event, true, realtime);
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

    return realtime;
}

void CoreMIDI::_process_event(daisy::MidiEvent& event, const bool is_usb, SysRealtime& realtime)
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
            // Any other SysEx from USB: the manual link's (it ignores what isn't its own)
            else if (is_usb && event.sc_type == SystemCommonType::SystemExclusive && _on_usb_sysex) {
                _on_usb_sysex(event.sysex_data, event.sysex_message_len);
            }
        } break;
        case MidiMessageType::SystemRealTime: {
            if (event.srt_type == SystemRealTimeType::TimingClock) {
                realtime.pulses++;
            }
            else if (event.srt_type == SystemRealTimeType::Start) {
                // The next pulse is the master's first beat. Pulses before
                // the Start belong to the old run, which restarts anyway.
                realtime.start  = true;
                realtime.pulses = 0;
            }
        } break;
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
            if (_on_cc) _on_cc(e.control_number, std::min<uint8_t>(e.value, 127));
        } break;
        case MidiMessageType::ChannelMode: {
            // CC 120-127 (All Sound Off, All Notes Off, ...) go to the CC callback
            // like any CC. The controller number comes from data[0], not cm_type:
            // libDaisy keeps ChannelMode as the running status, so a CC sent with
            // running status after one arrives as ChannelMode too, with a stale
            // cm_type but its own number in data[0].
            if (_on_cc) _on_cc(event.data[0], std::min<uint8_t>(event.data[1], 127));
        } break;
        case MidiMessageType::PolyphonicKeyPressure: {
            auto e = event.AsPolyphonicKeyPressure();
            if (_on_poly_aftertouch) _on_poly_aftertouch(e.note, std::min<uint8_t>(e.pressure, 127));
        } break;
        case MidiMessageType::PitchBend: {
            if (_on_pitch_bend) _on_pitch_bend(event.AsPitchBend().value);
        } break;
        case MidiMessageType::ChannelPressure: {
            auto e = event.AsChannelPressure();
            if (_on_cc) _on_cc(CC::FakeAftertouch, std::min<uint8_t>(e.pressure, 127));
        } break;

        default: break;
    };
}
