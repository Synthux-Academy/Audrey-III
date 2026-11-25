#pragma once

#include <functional>
#include "usb_transfer/server.h"
#include "protocol.h"
#include "settings.h"
#include "nocopy.h"

namespace synthux {
namespace audrey {
namespace transfer {

/*
The settings commands on top of usb_transfer::Server (specs/settings.md). Free of
the rest of the firmware, so the host tests run it. Main loop only.
*/
class Service: public usb_transfer::Handler {
  public:
    // Called after SET or RESTORE with the new settings and the ones before
    using OnApply = std::function<void(const Settings::Data& now, const Settings::Data& before)>;

    Service() = default;
    ~Service() = default;

    void init(Settings&, OnApply);

    void begin() { _server.begin(); }
    void end() { _server.end(); }
    void process() { _server.process(); }
    bool should_exit() const { return _server.should_exit(); }

    // usb_transfer::Handler
    void hello(usb_transfer::Server&, const usb_transfer::Link::Frame&) override;
    bool handle(usb_transfer::Server&, const usb_transfer::Link::Frame&) override;

  private:
    NOCOPY(Service)

    void _reply_blob(const usb_transfer::Link::Frame&, const Settings::Data&, Status = Status::ok);
    void _apply(const usb_transfer::Link::Frame&, Settings::Result, const Settings::Data& before);

    usb_transfer::Server _server;
    Settings* _settings = nullptr;
    OnApply   _on_apply;
};

};
};
};
