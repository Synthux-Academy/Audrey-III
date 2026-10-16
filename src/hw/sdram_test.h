#pragma once

#include <cstddef>
#include <cstdint>
#include "nocopy.h"

namespace synthux {

// Background SDRAM pattern test, for checking the FMC timing settings.
//
// Tests 4 MiB of SDRAM that nothing else uses: right after the allocation
// pool (.sdram_bss), at 0xC2000000 on the 64 MB chip. Call step() from the
// main loop; it does a small slice of work per call, so the audio and the UI
// keep running and the test sees the same bus traffic as the real firmware.
//
// One pass: write a pattern in a scrambled order, flush the D-cache, read it
// back in another scrambled order. Consecutive accesses are ~2 MB apart, so
// nearly every one opens a new SDRAM row, which is what RPDelay and RCDDelay
// govern. Odd passes write the bitwise inverse of even passes, so every bit
// is checked as both 0 and 1. Results go to the serial log after each pass.
class SdramTest {
public:
    SdramTest() = default;
    ~SdramTest() = default;

    void init();
    void step();

private:
    NOCOPY(SdramTest)

    enum class Phase { write, flush, read, idle };

    static constexpr size_t   kTestBytes  = 4 * 1024 * 1024;
    static constexpr size_t   kWords      = kTestBytes / sizeof(uint32_t);
    static constexpr uint32_t kMask       = kWords - 1;
    // Words written or read per step() call: about 1 ms of work
    static constexpr size_t   kStepWords  = 4096;
    static constexpr size_t   kFlushBytes = 64 * 1024;
    // Odd multipliers make (i * k) & kMask visit every word exactly once
    static constexpr uint32_t kWriteOrder = 0x9E3779B1;
    static constexpr uint32_t kReadOrder  = 0x85EBCA77;

    uint32_t _expected(uint32_t idx) const;
    void _end_pass();

    volatile uint32_t* _buf = nullptr;
    Phase    _phase      = Phase::idle;
    size_t   _pos        = 0;
    uint32_t _pass       = 0;
    uint32_t _pass_errors  = 0;
    uint32_t _total_errors = 0;
    // Bits that have ever read back wrong: points at a data line (D0-D31)
    uint32_t _bad_bits   = 0;
    uint32_t _start_ms   = 0;
};

};
