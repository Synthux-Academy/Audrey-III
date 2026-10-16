#include "sdram_test.h"

#include <algorithm>

#include "daisy_seed.h"
#include "infrasonic.utils.h"

using namespace synthux;
using namespace daisy;
using infrasonic::Log;

// End of .sdram_bss (the allocation pool), from the linker script
extern "C" uint8_t _esdram_bss[];

namespace {
    constexpr uintptr_t kSdramEnd = 0xC0000000 + 64 * 1024 * 1024;

    inline uint32_t hash(uint32_t x) {
        x ^= x >> 16; x *= 0x7FEB352D;
        x ^= x >> 15; x *= 0x846CA68B;
        x ^= x >> 16;
        return x;
    }
}

void SdramTest::init() {
    // Cache-line aligned, so the flush covers whole lines of our own
    const auto base = (reinterpret_cast<uintptr_t>(_esdram_bss) + 31) & ~uintptr_t(31);
    if (base + kTestBytes > kSdramEnd) {
        Log::PrintLine("SDRAM test: no free SDRAM after the pool, not running");
        return;
    }
    _buf = reinterpret_cast<volatile uint32_t*>(base);
    _phase = Phase::write;
    _start_ms = System::GetNow();
}

uint32_t SdramTest::_expected(uint32_t idx) const {
    const auto v = hash(idx ^ (_pass >> 1) * 0x9E3779B9);
    return (_pass & 1) ? ~v : v;
}

void SdramTest::step() {
    switch (_phase) {
    case Phase::write: {
        const auto end = std::min(_pos + kStepWords, kWords);
        for (; _pos < end; _pos++) {
            const auto idx = (_pos * kWriteOrder) & kMask;
            _buf[idx] = _expected(idx);
        }
        if (_pos == kWords) { _pos = 0; _phase = Phase::flush; }
        break;
    }
    case Phase::flush: {
        // Push any lines a write hit out to SDRAM and drop them, so the read
        // back comes from the chip, not the cache
        auto addr = reinterpret_cast<volatile uint8_t*>(_buf) + _pos;
        SCB_CleanInvalidateDCache_by_Addr(addr, kFlushBytes);
        _pos += kFlushBytes;
        if (_pos == kTestBytes) { _pos = 0; _phase = Phase::read; }
        break;
    }
    case Phase::read: {
        const auto end = std::min(_pos + kStepWords, kWords);
        for (; _pos < end; _pos++) {
            const auto idx = (_pos * kReadOrder) & kMask;
            const auto expected = _expected(idx);
            const auto got = _buf[idx];
            if (got != expected) {
                if (_pass_errors == 0) {
                    Log::PrintLine("SDRAM test: pass %lu first error at 0x%08lx: wrote 0x%08lx, read 0x%08lx",
                        _pass, reinterpret_cast<uintptr_t>(&_buf[idx]), expected, got);
                }
                _pass_errors++;
                _bad_bits |= got ^ expected;
            }
        }
        if (_pos == kWords) _end_pass();
        break;
    }
    case Phase::idle:
        break;
    }
}

void SdramTest::_end_pass() {
    _total_errors += _pass_errors;
    const auto secs = (System::GetNow() - _start_ms) / 1000;
    if (_total_errors == 0) {
        Log::PrintLine("SDRAM test: pass %lu OK, %lu s, no errors so far", _pass, secs);
    } else {
        Log::PrintLine("SDRAM test: pass %lu %lu errors, %lu s, %lu total, bad bits 0x%08lx",
            _pass, _pass_errors, secs, _total_errors, _bad_bits);
    }
    _pass++;
    _pass_errors = 0;
    _pos = 0;
    _phase = Phase::write;
}
