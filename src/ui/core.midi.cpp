#include "core.midi.h"
#include <algorithm>
#ifdef AUDREY_BOARD_INTEGRATED
#include "hw/integrated/rest_mode.h"
#endif

using namespace synthux::audrey;
using namespace daisy;

CoreMIDI::CoreMIDI(Hardware& hw, Core& core):
_hw   { hw },
_core { core }
{}

bool CoreMIDI::process()
{
    auto has_clock = false;
    _hw.midi_uart.Listen();
    while(_hw.midi_uart.HasEvents()) {
        auto event = _hw.midi_uart.PopEvent();
        #ifdef AUDREY_BOARD_INTEGRATED
        rest::GetActivity().Note(rest::Source::Midi); // TIM5 tick: the only writer
        #endif
        has_clock = _process_event(event) || has_clock;
    }

    #ifndef DEBUG
    _hw.midi_usb.Listen();
    while(_hw.midi_usb.HasEvents()) {
        auto event = _hw.midi_usb.PopEvent();
        if (event.type == MidiMessageType::SystemCommon && event.sc_type == SystemExclusive) {
            // The manual link isn't playing: an open manual tab saying hello every
            // 2 s mustn't keep Audrey from resting
            if (_on_usb_sysex) _on_usb_sysex(event.sysex_data, event.sysex_message_len);
            continue;
        }
        #ifdef AUDREY_BOARD_INTEGRATED
        rest::GetActivity().Note(rest::Source::Midi);
        #endif
        _process_event(event);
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
