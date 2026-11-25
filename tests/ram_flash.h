// Settings::Flash on RAM for the host tests, with the failures flash can have:
// a write cut off by a power loss, words that fail ECC, failing program or erase.
#pragma once
#include <cstring>
#include <vector>
#include <set>
#include <string>
#include <fstream>
#include "settings.h"

struct RamFlash: synthux::audrey::Settings::Flash {
    static constexpr size_t kSize = kNumSectors * kSectorSize;

    std::vector<uint8_t> mem = std::vector<uint8_t>(kSize, 0xFF);
    std::set<uint32_t> ecc_words; // word offsets whose reads fail ECC
    // Power loss: after this many more flash words, programming stops and the word being
    // written fails ECC. -1: never
    int  cut_after_words = -1;
    bool fail_program = false;
    bool corrupt_program = false; // reports success, but a bit came out wrong
    bool fail_erase = false;
    int  erase_polls = 3; // is_erasing() calls an erase takes
    int  erases = 0;

    int  _erase_left = 0;
    int  _erase_sector = -1;
    bool _erase_ok = true;
    bool powered = true;

    bool read(uint32_t offset, void* out, size_t size) override
    {
        if (_erase_sector >= 0) throw std::string("read during an erase");
        for (uint32_t w = offset / kWordSize * kWordSize; w < offset + size; w += kWordSize) {
            if (ecc_words.count(w)) return false;
        }
        std::memcpy(out, &mem[offset], size);
        return true;
    }

    bool program(uint32_t offset, const void* data, size_t size) override
    {
        if (_erase_sector >= 0) throw std::string("program during an erase");
        if (offset % kWordSize || size % kWordSize) throw std::string("unaligned program");
        if (fail_program) return false;
        auto* src = static_cast<const uint8_t*>(data);
        for (size_t off = 0; off < size; off += kWordSize) {
            if (!powered) return false;
            for (size_t i = 0; i < kWordSize; i++) {
                if (mem[offset + off + i] != 0xFF) throw std::string("programming a word twice");
            }
            if (cut_after_words == 0) {
                // Half the word made it, and its ECC doesn't match
                std::memcpy(&mem[offset + off], &src[off], kWordSize / 2);
                ecc_words.insert(offset + off);
                powered = false;
                return false;
            }
            if (cut_after_words > 0) cut_after_words--;
            std::memcpy(&mem[offset + off], &src[off], kWordSize);
            if (corrupt_program) mem[offset + off + 5] ^= 0x10;
        }
        return true;
    }

    void start_erase(uint8_t sector) override
    {
        if (_erase_sector >= 0) throw std::string("erase during an erase");
        _erase_sector = sector;
        _erase_left = erase_polls;
        erases++;
    }

    bool is_erasing() override
    {
        if (_erase_sector < 0) return false;
        if (_erase_left-- > 0) return true;
        _erase_ok = !fail_erase;
        if (_erase_ok) {
            const auto base = _erase_sector * kSectorSize;
            std::fill(mem.begin() + base, mem.begin() + base + kSectorSize, 0xFF);
            for (auto it = ecc_words.begin(); it != ecc_words.end();) {
                it = (*it >= base && *it < base + kSectorSize) ? ecc_words.erase(it) : std::next(it);
            }
        }
        _erase_sector = -1;
        return false;
    }

    bool erase_ok() override { return _erase_ok; }

    // A power cycle: an erase in progress is lost halfway (that sector is garbage)
    void power_cycle()
    {
        if (_erase_sector >= 0) {
            const auto base = _erase_sector * kSectorSize;
            for (size_t i = 0; i < kSectorSize; i += 2) mem[base + i] = 0x5A;
            _erase_sector = -1;
        }
        powered = true;
        cut_after_words = -1;
    }

    bool load(const std::string& path)
    {
        std::ifstream f(path, std::ios::binary);
        if (!f) return false;
        f.read(reinterpret_cast<char*>(mem.data()), kSize);
        return true;
    }
    void save(const std::string& path) const
    {
        std::ofstream f(path, std::ios::binary);
        f.write(reinterpret_cast<const char*>(mem.data()), kSize);
    }
};
