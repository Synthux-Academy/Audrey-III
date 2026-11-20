#pragma once

#include <cstdint>
#include "config.h"

namespace synthux {
namespace audrey {

// Firmware version as numbers, read from kVersion in config.h ("1.0.0"), so there is one place
// to raise it: the GitHub release is tagged v<major>.<minor>.<patch>. The interactive manual reads
// it over USB (the manual link, specs/ui/controls.md) and offers an update when a newer release
// is out; USB transfer mode sends the text itself.
struct FirmwareVersion {
    uint8_t major;
    uint8_t minor;
    uint8_t patch;
};

namespace version_detail {
// The n-th dot-separated number of s (0 if it's missing)
constexpr uint8_t part(const char* s, int n)
{
    while (n > 0 && *s) {
        if (*s == '.') n--;
        s++;
    }
    unsigned v = 0;
    while (*s >= '0' && *s <= '9') v = v * 10 + static_cast<unsigned>(*s++ - '0');
    return static_cast<uint8_t>(v);
}
}

static constexpr FirmwareVersion kFirmwareVersion {
    version_detail::part(kVersion, 0),
    version_detail::part(kVersion, 1),
    version_detail::part(kVersion, 2),
};

};
};
