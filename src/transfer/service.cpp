#include "service.h"

#include <cstring>
#include "config.h"

using namespace synthux::audrey;
using namespace synthux::audrey::transfer;
using usb_transfer::Server;
using usb_transfer::Link;

static uint8_t rx_buffer[kMaxFrame];
static uint8_t tx_buffer[kMaxFrame];

void Service::init(Settings& settings, OnApply on_apply)
{
    _settings = &settings;
    _on_apply = on_apply;
    Server::Config config;
    config.link = { Link::Port::internal, { kMagic[0], kMagic[1] }, rx_buffer, tx_buffer, sizeof(rx_buffer) };
    _server.init(config, this);
}

/*
HELLO body: status, proto major, proto minor, reserved, blob size u16, reserved (2),
firmware version (16, NUL-padded)
*/
void Service::hello(Server& server, const Link::Frame& frame)
{
    auto p = server.payload();
    std::memset(p, 0, 8 + kVersionSize);
    p[0] = static_cast<uint8_t>(Status::ok);
    p[1] = kProtoMajor;
    p[2] = kProtoMinor;
    usb_transfer::put_u16(&p[4], Settings::Data::kSize);
    std::strncpy(reinterpret_cast<char*>(&p[8]), kVersion, kVersionSize);
    server.send(frame, 8 + kVersionSize);
}

bool Service::handle(Server& server, const Link::Frame& frame)
{
    switch (static_cast<Command>(frame.type)) {
        case Command::get:
            _reply_blob(frame, _settings->data());
            return true;

        case Command::get_factory:
            _reply_blob(frame, Settings::Data::factory());
            return true;

        case Command::set: {
            Settings::Data data;
            if (frame.size != Settings::Data::kSize || !Settings::Data::unpack(frame.payload, data)) {
                server.reply(frame, Status::invalid_settings);
                return true;
            }
            const auto before = _settings->data();
            _apply(frame, _settings->save(data), before);
            return true;
        }

        case Command::restore: {
            if (frame.size != 1) {
                server.reply(frame, Status::bad_arg);
                return true;
            }
            const auto before = _settings->data();
            _apply(frame, _settings->restore(frame.payload[0]), before);
            return true;
        }

        default:
            return false;
    }
}

void Service::_apply(const Link::Frame& frame, const Settings::Result result, const Settings::Data& before)
{
    if (result == Settings::Result::invalid) {
        _server.reply(frame, Status::invalid_settings);
        return;
    }
    // In use either way; storage_error says it may not survive a power cycle
    if (_on_apply) _on_apply(_settings->data(), before);
    _reply_blob(frame, _settings->data(), result == Settings::Result::ok ? Status::ok : Status::storage_error);
}

// status, 3 reserved, blob
void Service::_reply_blob(const Link::Frame& frame, const Settings::Data& data, const Status status)
{
    auto p = _server.payload();
    p[0] = static_cast<uint8_t>(status);
    p[1] = p[2] = p[3] = 0;
    data.pack(&p[4]);
    _server.send(frame, 4 + Settings::Data::kSize);
}
