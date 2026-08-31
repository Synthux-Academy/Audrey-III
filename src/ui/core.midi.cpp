#include "core.midi.h"
#include <algorithm>

using namespace synthux::audrey;
using namespace daisy;

CoreMIDI::CoreMIDI(Hardware& hw, Core& core):
_hw   { hw },
_core { core }
{}

void CoreMIDI::process()
{
    _hw.midi_uart.Listen();
    while(_hw.midi_uart.HasEvents())
    {
        auto event = _hw.midi_uart.PopEvent();
        _process_event(event);
    }

    #ifndef DEBUG
    _hw.midi_usb.Listen();
    while(_hw.midi_usb.HasEvents())
    {
        auto event = _hw.midi_usb.PopEvent();
        _process_event(event);
    }
    #endif

    // Modified libDaisy MIDI handlers require explicit call to transmit
    // enqueued messages instead of blocking every time a message is sent
    _hw.midi_uart.TransmitEnqueuedMessages();
    #ifndef DEBUG
    _hw.midi_usb.TransmitEnqueuedMessages();
    #endif
}

void CoreMIDI::_process_event(daisy::MidiEvent& event)
{
    switch(event.type)
    {
        case MidiMessageType::SystemRealTime: {
            _process_realtime(event);
            break;
        }

        case MidiMessageType::NoteOn: {
            auto e = event.AsNoteOn();
            _process_note_on(e);
            break;
        }

        case MidiMessageType::NoteOff: {
            auto e = event.AsNoteOff();
            _process_note_off(e);
            break;
        }

        case MidiMessageType::ControlChange: {
            auto e = event.AsControlChange();
            _process_cc(e);
            break;
        }

        default: break;
    }
}

void CoreMIDI::_process_realtime(daisy::MidiEvent& event)
{
    switch(event.srt_type)
    {
        case SystemRealTimeType::TimingClock: {
            if (_on_clock) _on_clock();
            break;
        }

        case SystemRealTimeType::Start:
        case SystemRealTimeType::Continue: {
            if (_on_start) _on_start();
            break;
        }

        case SystemRealTimeType::Stop: {
            if (_on_stop) _on_stop();
            break;
        }

        default: break;
    }
}

void CoreMIDI::_process_note_on(daisy::NoteOnEvent& note_on)
{
    if (_on_note_on) _on_note_on(note_on.note, note_on.velocity);
}

void CoreMIDI::_process_note_off(daisy::NoteOffEvent& note_off)
{
    if (_on_note_off) _on_note_off(note_off.note);
}

void CoreMIDI::_process_cc(daisy::ControlChangeEvent& event)
{
    if (_on_cc) _on_cc(event.control_number, std::clamp(event.value / 127.f, 0.f, 1.f));
}
