#pragma once

#include "settings.h"

namespace synthux {
namespace audrey {

/*
Settings::Flash on internal flash bank 2, sectors 0 and 1 (0x08100000, 256 KB), which
neither the app (bank 1 from 0x08020000) nor the Audrey bootloader (bank 1 only) uses.

By register rather than through the HAL: libdaisy.a is built for the single-bank
STM32H750, whose HAL has no bank 2. Bank 2 has its own read/write path, so programming
and erasing it doesn't stall code running from bank 1 or ITCM; reading bank 2 while it
erases does stall, so Settings never reads during an erase.

A flash word whose programming was cut short (power lost) can fail ECC, and reading it
raises a bus fault. Reads go through a guarded load: the BusFault handler here marks
the read failed and skips the load instead of locking up, so a torn record can't stop
the instrument from starting.
*/
class SettingsFlash: public Settings::Flash {
public:
    static constexpr uint32_t kBase = 0x08100000;

    bool read(uint32_t offset, void* out, size_t size) override;
    bool program(uint32_t offset, const void* data, size_t size) override;
    void start_erase(uint8_t sector) override;
    bool is_erasing() override;
    bool erase_ok() override { return _erase_ok; }

private:
    bool _erasing = false;
    bool _erase_ok = true;
};

};
};
