#pragma once

#include "hw/hardware.h"
#include "nocopy.h"

namespace synthux {
namespace audrey {

class Settings {
public:
    static constexpr uint8_t kDataVersion = 5;

    Settings() = default;
    ~Settings() = default;

    struct Data {
        Data() = default;
        ~Data() = default;

        uint8_t version = 1;

        bool operator != (const Data& other) const { return true; }
    };

    // The board has no QSPI flash: nothing is stored. Data is empty today, so
    // nothing is lost; give it a home in internal flash if it ever holds settings.
    void init(Hardware&) {}
    inline bool is_user_defined() { return false; }
    inline Data& data() { return _data; }
    void read() {}
    bool write() { return false; }

private:
    NOCOPY(Settings)
    Data _data;
};

};
};