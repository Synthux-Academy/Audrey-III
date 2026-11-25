#pragma once

#include "hw/hardware.h"
#include "ui/core.ui.h"
#include "settings.h"
#include "service.h"
#include "nocopy.h"

namespace synthux {
namespace audrey {

/*
USB transfer mode (specs/settings.md): when the web page asks over SysEx, switches the
internal USB port from MIDI to CDC, serves the settings commands and switches back.
Audrey keeps playing meanwhile; only USB MIDI is gone. Main loop only; not in DEBUG
builds, whose log uses the same port.
*/
class USBTransfer {
  public:
    USBTransfer(Hardware&, CoreUI&, Settings&);
    ~USBTransfer() = default;

    void init();
    bool is_active() const { return _is_active; }
    // Enters transfer mode if asked, serves the host while in it, leaves when done
    void process();

  private:
    NOCOPY(USBTransfer)

    void _enter();
    void _exit();

    Hardware& _hw;
    CoreUI&   _ui;
    Settings& _settings;

    transfer::Service _service;
    bool _is_active = false;
};

};
};
