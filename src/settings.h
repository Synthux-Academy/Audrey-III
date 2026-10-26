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

#ifdef AUDREY_BOARD_CORE
    // Audrey Core has no QSPI flash: nothing is stored. Data is empty today, so
    // nothing is lost; give it a home in internal flash if it ever holds settings.
    void init(Hardware&) {}
    inline bool is_user_defined() { return false; }
    inline Data& data() { return _data; }
    void read() {}
    bool write() { return false; }

private:
    NOCOPY(Settings)
    Data _data;
#else
    void init(Hardware& hw) {
        _storage.Init(hw.seed.qspi, _data, storage_version);
    }

    inline bool is_user_defined() 
    {
        return static_cast<int>(_storage.GetState()) == 2; //USER
    }

    inline Data& data() { 
        return _data; 
    }

    void read() 
    {
        _data = _storage.GetSettings();
    }

    bool write() 
    {
        _storage.Save(_data);
        read();
        return is_user_defined();
    }


private:
    NOCOPY(Settings)

    static constexpr char slug[4] = "cal";
    static constexpr uint8_t storage_version = 1;
    daisy::PersistentStorage<Data, slug, storage_version> _storage;
    Data _data;
#endif
};

};
};