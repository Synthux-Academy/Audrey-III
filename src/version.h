#pragma once

#include <cstdint>

namespace synthux {
namespace audrey {

// Firmware version. Raise it with every release: the GitHub release is tagged
// v<major>.<minor>.<patch>. The interactive manual reads it over USB (the manual
// link, specs/ui/controls.md) and offers an update when a newer release is out.
struct FirmwareVersion {
    uint8_t major;
    uint8_t minor;
    uint8_t patch;
};

static constexpr FirmwareVersion kFirmwareVersion { 1, 0, 0 };

};
};
