#include "usb.transfer.h"

#include "hw/core/core_board.h"

using namespace synthux::audrey;
using namespace daisy;

USBTransfer::USBTransfer(Hardware& hw, CoreUI& ui, Settings& settings):
_hw       { hw },
_ui       { ui },
_settings { settings }
{}

void USBTransfer::init()
{
    _service.init(_settings, [this](const Settings::Data& now, const Settings::Data& before) {
        _ui.apply_settings(now, before);
    });
}

void USBTransfer::process()
{
    if (!_is_active) {
        if (_ui.midi().take_transfer_request()) _enter();
        return;
    }
    _service.process();
    if (_service.should_exit()) _exit();
}

/*
The waits block the main loop (plates, LEDs) for about 0.35 s on the way in and 0.2 s
on the way out; the audio and the tick keep running.
*/
void USBTransfer::_enter()
{
    auto& midi = _ui.midi();

    // The reply goes out from the tick (CoreMIDI::process), wait for it to leave
    midi.reply_transfer(static_cast<uint8_t>(transfer::EnterStatus::ok));
    const auto start = System::GetNow();
    while (midi.is_transfer_reply_pending() && System::GetNow() - start < 100) {}
    // Gives the page time to close its MIDI ports before the device leaves USB
    System::Delay(150);

    // The tick interrupts the main loop and never runs alongside it: from here on it
    // leaves USB MIDI alone
    midi.set_usb_enabled(false);
    _hw.StopUsbMidi();
    System::Delay(200); // so the host notices the disconnect
    _service.begin();
    // The port has no VBUS pin: each UsbHandle::Init needs this again
    core_board::UsbInternalNoVbus();
    _is_active = true;
}

void USBTransfer::_exit()
{
    _service.end();
    System::Delay(200); // so the host notices the disconnect
    _hw.StartUsbMidi();
    _ui.midi().set_usb_enabled(true);
    _is_active = false;
}
