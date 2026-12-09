#pragma once

#include <cstdint>
#include <cstddef>
#include <array>

#include "config.h"
#include "nocopy.h"

namespace synthux {
namespace audrey {

/*
User settings, edited from a web page over USB (src/transfer) and kept in internal
flash as a log of records (specs/settings.md). Free of hardware: the flash comes in
through Settings::Flash, so the host tests run it on RAM.

1 to 3 modes, each a preset of the musical settings (scales, pressure, body tracking,
input ducking, pump size), switched with Tap + plate 6; MIDI channel, clock sync and the
pitch bend range are global.
*/
class Settings {
public:
    static constexpr size_t  kMaxScales    = 3;
    static constexpr size_t  kScaleNotes   = 6; // one per note plate, plate 6 first
    static constexpr uint8_t kMinNote      = 16; // the engine's range (static_assert in core.ui.cpp)
    static constexpr uint8_t kMaxNote      = 72;
    static constexpr uint8_t kNumSensitivities = 3; // low, mid, high
    static constexpr uint8_t kNumPumpSizes = 3; // 1 bar, 1/2, 1/4
    static constexpr uint8_t kChannelAll   = 0; // the setting's "all"; 1..16 otherwise
    static constexpr uint8_t kDefaultBendRange = 2;  // semitones either way
    static constexpr uint8_t kMaxBendRange     = 12; // 0 ignores the wheel
    static constexpr size_t  kMaxModes     = 3;

    using Scale = std::array<uint8_t, kScaleNotes>;

    // Factory scales, plate 6 to plate 1, low to high: pentatonic, root + 4 steps +
    // the octave root, from C1, as the web page's editor writes them (web/audrey-transfer
    // TEMPLATES). Slot 0 is the power-up one.
    static constexpr std::array<Scale, kMaxScales> kFactoryScales = {{
        { 24, 27, 29, 31, 34, 36 }, // C minor pentatonic
        { 24, 26, 27, 31, 33, 36 }, // C kumoi: minor 3rd, major 6th (dorian colour)
        { 24, 26, 28, 31, 34, 36 }, // C dominant pentatonic: major 3rd, minor 7th (mixolydian colour)
    }};

    // One mode: what's loaded when Audrey switches to it (or starts in it)
    struct Mode {
        uint8_t scale_count   = kMaxScales;
        uint8_t default_scale = 0;
        uint8_t sensitivity   = 1;
        bool    body_tracking = true;  // state of Tap + plate 1
        bool    input_ducking = false; // state of Tap + input knob
        uint8_t pump_size     = 0;     // auto pump every 1 bar, 1/2, 1/4 (kNumPumpSizes)
        std::array<Scale, kMaxScales> scales = kFactoryScales;

        bool is_valid() const;
        bool operator==(const Mode& other) const;
        bool operator!=(const Mode& other) const { return !(*this == other); }
    };

    struct Data {
        static constexpr size_t  kModeSize      = 24;
        static constexpr size_t  kHeaderSize    = 8;
        static constexpr size_t  kSize          = kHeaderSize + kMaxModes * kModeSize; // packed, as stored and sent
        static constexpr uint8_t kLayoutVersion = 3;
        // Layout 2 (no bend range) still reads, with the default range
        static constexpr uint8_t kOldLayoutVersion = 2;

        uint8_t mode_count   = 1;
        uint8_t current_mode = 0; // the one playing; Audrey starts in it
        uint8_t midi_channel = kChannelAll; // 0 = all, 1..16
        bool    clock_sync   = true;
        uint8_t bend_range   = kDefaultBendRange; // pitch bend, semitones either way, 0..kMaxBendRange
        std::array<Mode, kMaxModes> modes {};

        const Mode& mode() const { return modes[current_mode]; }

        static Data factory();
        bool is_valid() const;
        void pack(uint8_t* out) const;
        // false if the bytes aren't a valid blob of this layout
        static bool unpack(const uint8_t* in, Data& out);

        bool operator==(const Data& other) const;
        bool operator!=(const Data& other) const { return !(*this == other); }
    };

    /*
    Two 128 KB sectors of flash, written in 32-byte flash words, each once between erases.
    Offsets are from the start of the first sector.
    */
    class Flash {
    public:
        static constexpr size_t kSectorSize = 128 * 1024;
        static constexpr size_t kNumSectors = 2;
        static constexpr size_t kWordSize   = 32;

        virtual ~Flash() = default;
        // false if the read hit an ECC error (a word whose programming was cut short)
        virtual bool read(uint32_t offset, void* out, size_t size) = 0;
        // Whole flash words at a word boundary; false on a programming error
        virtual bool program(uint32_t offset, const void* data, size_t size) = 0;
        virtual void start_erase(uint8_t sector) = 0;
        // Erase still running. Once it stops, erase_ok() tells how it went.
        virtual bool is_erasing() = 0;
        virtual bool erase_ok() = 0;
    };

    enum class Result: uint8_t { ok, invalid, storage_error };

    static constexpr size_t   kRecordSize     = 96; // three flash words
    static constexpr size_t   kSlotsPerSector = Flash::kSectorSize / kRecordSize;
    static constexpr uint32_t kRecordMagic    = 0x54535541; // "AUST"
    static constexpr uint32_t kEraseWaitMs    = 6000;
    // A mode switch is stored this long after the last one, so cycling through the modes
    // writes one record
    static constexpr uint32_t kModeSaveDelayMs = 3000;

    Settings() = default;
    ~Settings() = default;

    // now_ms: a millisecond clock, for the erase wait in save()
    void init(Flash* flash, uint32_t (*now_ms)());
    // Start-up: the newest valid record, or factory settings
    void read();
    const Data& data() const { return _data; }

    /*
    Stores new settings as a record and reads it back. Blocks while a sector erase is
    running (at most a few seconds, rare). On storage_error the settings in RAM are the
    new ones anyway; invalid changes nothing.
    */
    Result save(const Data&);
    /*
    Switches the current mode (Tap + plate 6). It's in use at once and stored by
    process() kModeSaveDelayMs later, never blocking: an erase in progress delays it.
    */
    void set_current_mode(uint8_t mode);
    // Main loop: stores a mode switch, runs a pending sector erase in the background
    void process();
    bool has_pending_save() const { return _pending_save; }

    // For tests and diagnostics
    uint8_t  active_sector() const { return _active; }
    size_t   next_slot() const { return _next_slot; }
    uint32_t sequence() const { return _seq; }

private:
    NOCOPY(Settings)

    bool _write_record(uint8_t sector, size_t slot);
    bool _wait_erase();
    void _start_pending_erase();

    Flash*   _flash = nullptr;
    uint32_t (*_now_ms)() = nullptr;
    Data     _data;
    uint8_t  _active = 0;
    size_t   _next_slot = 0;
    uint32_t _seq = 0;
    std::array<bool, Flash::kNumSectors> _dirty {}; // needs an erase before it's written
    int8_t   _erasing = -1; // sector being erased
    bool     _pending_save = false; // a mode switch not stored yet
    uint32_t _pending_since = 0;
};

};
};
