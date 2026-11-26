#pragma once

#include <stdint.h>
#include <stddef.h>
#include "usb_transfer/protocol.h"
#include "usb_transfer/sysex.h"

/*
Audrey's part of the USB transfer protocol: settings only (specs/settings.md). The
frames, CRC, shared commands and statuses come from lib/usb-transfer.
*/
namespace synthux {
namespace audrey {
namespace transfer {

using usb_transfer::kHeaderSize;
using usb_transfer::frame_size;
using usb_transfer::kFirstDeviceStatus;

static constexpr uint8_t kProtoMajor = 1;
static constexpr uint8_t kProtoMinor = 1; // 1.1: body tracking and input ducking in the blob

static constexpr uint8_t kMagic[2] = { 'A', 'U' };
static constexpr auto kSysExSignature = usb_transfer::sysex::signature('A', 'U');

// Requests and replies are a few dozen bytes: no chunking
static constexpr size_t kMaxPayload = 64;
static constexpr size_t kMaxFrame = frame_size(kMaxPayload);

static constexpr size_t kVersionSize = 16; // HELLO: firmware version, NUL-padded ASCII

// Reply to the SysEx enter request
enum class EnterStatus: uint8_t {
    ok = 0,
};

enum class Command: uint8_t {
    hello       = static_cast<uint8_t>(usb_transfer::Command::hello),
    ping        = static_cast<uint8_t>(usb_transfer::Command::ping),
    get         = 0x10, // -> blob
    get_factory = 0x11, // -> factory blob
    set         = 0x12, // blob -> blob as stored
    restore     = 0x13, // mask u8 -> blob as stored
    exit        = static_cast<uint8_t>(usb_transfer::Command::exit),
};

enum class Status: uint8_t {
    ok          = static_cast<uint8_t>(usb_transfer::Status::ok),
    bad_frame   = static_cast<uint8_t>(usb_transfer::Status::bad_frame),
    unknown_cmd = static_cast<uint8_t>(usb_transfer::Status::unknown_cmd),
    bad_arg     = static_cast<uint8_t>(usb_transfer::Status::bad_arg),
    bad_state   = static_cast<uint8_t>(usb_transfer::Status::bad_state),
    invalid_settings = kFirstDeviceStatus, // a SET blob or RESTORE mask was rejected
    storage_error,                          // applied, but may not survive a power cycle
};

};
};
};
