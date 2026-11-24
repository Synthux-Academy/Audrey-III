#include "core.midi.h"
#include "config.h"
#include <algorithm>

using namespace synthux::audrey;
using namespace daisy;

CoreMIDI::CoreMIDI(Hardware& hw, Core& core):
_hw   { hw },
_core { core }
{}

bool is_processable_event(daisy::MidiEvent& event) {
    return event.type == MidiMessageType::SystemRealTime 
    || kMIDIChannel == kMIDIChannelAll
    || event.channel == kMIDIChannel;
}

bool CoreMIDI::process()
{
    auto has_clock = false;
    
    _hw.midi_uart.Listen();
    while(_hw.midi_uart.HasEvents()) {
        auto event = _hw.midi_uart.PopEvent();
        if (is_processable_event(event)) {
            has_clock = _process_event(event) || has_clock;
        }
    }

    #ifndef DEBUG
    _hw.midi_usb.Listen();
    while(_hw.midi_usb.HasEvents()) {
        auto event = _hw.midi_usb.PopEvent();
        if (is_processable_event(event)) {
            has_clock = _process_event(event) || has_clock;
        }
    }
    #endif

    // Modified libDaisy MIDI handlers require explicit call to transmit
    // enqueued messages instead of blocking every time a message is sent
    _hw.midi_uart.TransmitEnqueuedMessages();
    #ifndef DEBUG
    _hw.midi_usb.TransmitEnqueuedMessages();
    #endif

    return has_clock;
}

bool CoreMIDI::_process_event(daisy::MidiEvent& event)
{
    switch(event.type)
    {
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
