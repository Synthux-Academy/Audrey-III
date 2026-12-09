#include "settings.h"

#include <cstring>
#include "usb_transfer/protocol.h"

using namespace synthux::audrey;
using usb_transfer::crc32;
using usb_transfer::get_u32;
using usb_transfer::put_u32;

// Data //////////////////////////////////////////////////////////////

/*
Blob, 80 bytes:
 0 layout version (3), 1 mode count (1..3), 2 current mode, 3 MIDI channel (0 all,
 1..16), 4 clock sync, 5 pitch bend range (0..12 semitones), 6..7 reserved,
 8, 32, 56: modes 0..2, 24 bytes each:
   0 scale count, 1 default scale, 2 sensitivity, 3 body tracking, 4 input ducking,
   5 pump size (0 1 bar, 1 1/2, 2 1/4; was reserved, so older records read as 1 bar), 6..23 scales (3 x 6; slots past the scale count are 0).
Modes past the mode count are all 0.
Layout 2 is the same with byte 5 reserved: it reads with the default bend range, so
records stored before 3 keep their settings.
*/
static constexpr size_t kModeScalesAt = 6;

Settings::Data Settings::Data::factory()
{
    Data d;
    d.midi_channel = kMIDIChannel == kMIDIChannelAll ? kChannelAll : kMIDIChannel + 1;
    d.clock_sync = kUseMIDIClockWhenAvailable;
    return d;
}

bool Settings::Mode::is_valid() const
{
    if (scale_count < 1 || scale_count > kMaxScales) return false;
    if (default_scale >= scale_count) return false;
    if (sensitivity >= kNumSensitivities) return false;
    if (pump_size >= kNumPumpSizes) return false;
    for (size_t s = 0; s < scale_count; s++) {
        for (auto note: scales[s]) {
            if (note < kMinNote || note > kMaxNote) return false;
        }
    }
    return true;
}

bool Settings::Data::is_valid() const
{
    if (mode_count < 1 || mode_count > kMaxModes) return false;
    if (current_mode >= mode_count) return false;
    if (midi_channel > 16) return false;
    if (bend_range > kMaxBendRange) return false;
    for (size_t m = 0; m < mode_count; m++) {
        if (!modes[m].is_valid()) return false;
    }
    return true;
}

static void pack_mode(const Settings::Mode& mode, uint8_t* out)
{
    out[0] = mode.scale_count;
    out[1] = mode.default_scale;
    out[2] = mode.sensitivity;
    out[3] = mode.body_tracking ? 1 : 0;
    out[4] = mode.input_ducking ? 1 : 0;
    out[5] = mode.pump_size;
    for (size_t s = 0; s < mode.scale_count && s < Settings::kMaxScales; s++) {
        std::memcpy(&out[kModeScalesAt + s * Settings::kScaleNotes], mode.scales[s].data(), Settings::kScaleNotes);
    }
}

static bool unpack_mode(const uint8_t* in, Settings::Mode& out)
{
    if (in[3] > 1 || in[4] > 1) return false;
    Settings::Mode mode;
    mode.scale_count = in[0];
    mode.default_scale = in[1];
    mode.sensitivity = in[2];
    mode.body_tracking = in[3] == 1;
    mode.input_ducking = in[4] == 1;
    mode.pump_size = in[5];
    if (mode.scale_count < 1 || mode.scale_count > Settings::kMaxScales) return false;
    for (size_t s = 0; s < Settings::kMaxScales; s++) {
        const auto* src = &in[kModeScalesAt + s * Settings::kScaleNotes];
        if (s < mode.scale_count) {
            std::memcpy(mode.scales[s].data(), src, Settings::kScaleNotes);
        }
        else {
            for (size_t n = 0; n < Settings::kScaleNotes; n++) if (src[n]) return false;
            mode.scales[s].fill(0);
        }
    }
    if (!mode.is_valid()) return false;
    out = mode;
    return true;
}

void Settings::Data::pack(uint8_t* out) const
{
    std::memset(out, 0, kSize);
    out[0] = kLayoutVersion;
    out[1] = mode_count;
    out[2] = current_mode;
    out[3] = midi_channel;
    out[4] = clock_sync ? 1 : 0;
    out[5] = bend_range;
    for (size_t m = 0; m < mode_count && m < kMaxModes; m++) {
        pack_mode(modes[m], &out[kHeaderSize + m * kModeSize]);
    }
}

bool Settings::Data::unpack(const uint8_t* in, Data& out)
{
    const auto is_old = in[0] == kOldLayoutVersion;
    if (in[0] != kLayoutVersion && !is_old) return false;
    if (in[4] > 1 || (is_old && in[5]) || in[6] || in[7]) return false;
    Data d;
    d.mode_count = in[1];
    d.current_mode = in[2];
    d.midi_channel = in[3];
    d.clock_sync = in[4] == 1;
    d.bend_range = is_old ? kDefaultBendRange : in[5];
    if (d.mode_count < 1 || d.mode_count > kMaxModes) return false;
    for (size_t m = 0; m < kMaxModes; m++) {
        const auto* src = &in[kHeaderSize + m * kModeSize];
        if (m < d.mode_count) {
            if (!unpack_mode(src, d.modes[m])) return false;
        }
        else {
            for (size_t i = 0; i < kModeSize; i++) if (src[i]) return false;
        }
    }
    if (!d.is_valid()) return false;
    out = d;
    return true;
}

// Scale slots past the count don't count: they're 0 in a blob
bool Settings::Mode::operator==(const Mode& other) const
{
    uint8_t a[Data::kModeSize] {}, b[Data::kModeSize] {};
    pack_mode(*this, a);
    pack_mode(other, b);
    return std::memcmp(a, b, Data::kModeSize) == 0;
}

// Modes past the count don't count either
bool Settings::Data::operator==(const Data& other) const
{
    uint8_t a[kSize], b[kSize];
    pack(a);
    other.pack(b);
    return std::memcmp(a, b, kSize) == 0;
}

// Record log /////////////////////////////////////////////////////////

/*
Record, 96 bytes: magic u32, sequence u32, blob (80), reserved (4, 0), CRC-32 of
bytes 0..91. Erased flash reads 0xFF.
*/
static constexpr size_t kRecordBlobAt = 8;
static constexpr size_t kRecordCrcAt  = 92;
static_assert(kRecordBlobAt + Settings::Data::kSize <= kRecordCrcAt);
static_assert(Settings::kRecordSize % Settings::Flash::kWordSize == 0);

static bool is_blank(const uint8_t* bytes, size_t size)
{
    for (size_t i = 0; i < size; i++) if (bytes[i] != 0xFF) return false;
    return true;
}

static uint32_t slot_offset(uint8_t sector, size_t slot)
{
    return sector * Settings::Flash::kSectorSize + slot * Settings::kRecordSize;
}

void Settings::init(Flash* flash, uint32_t (*now_ms)())
{
    _flash = flash;
    _now_ms = now_ms;
}

void Settings::read()
{
    _data = Data::factory();
    _active = 0;
    _next_slot = 0;
    _seq = 0;
    _dirty.fill(false);
    if (!_flash) return;

    bool found = false;
    std::array<int32_t, Flash::kNumSectors> last_used;
    last_used.fill(-1);
    uint8_t record[kRecordSize];

    for (uint8_t sector = 0; sector < Flash::kNumSectors; sector++) {
        for (size_t slot = 0; slot < kSlotsPerSector; slot++) {
            if (!_flash->read(slot_offset(sector, slot), record, kRecordSize)) {
                last_used[sector] = slot; // unreadable: not blank, never reused
                continue;
            }
            if (is_blank(record, kRecordSize)) continue;
            last_used[sector] = slot;

            if (get_u32(record) != kRecordMagic) continue;
            if (get_u32(&record[kRecordCrcAt]) != crc32(record, kRecordCrcAt)) continue;
            Data d;
            if (!Data::unpack(&record[kRecordBlobAt], d)) continue;
            const auto seq = get_u32(&record[4]);
            if (found && seq <= _seq) continue;
            found = true;
            _seq = seq;
            _data = d;
            _active = sector;
        }
    }

    _next_slot = last_used[_active] + 1;
    // Anything in the other sector is old (or there's no record at all): erase it
    for (uint8_t sector = 0; sector < Flash::kNumSectors; sector++) {
        if (sector != _active && last_used[sector] >= 0) _dirty[sector] = true;
    }
}

Settings::Result Settings::save(const Data& data)
{
    if (!data.is_valid()) return Result::invalid;
    _data = data;
    _pending_save = false; // this record carries the current mode too
    if (!_flash) return Result::storage_error;

    _seq++;
    if (_next_slot < kSlotsPerSector) {
        const auto slot = _next_slot++;
        return _write_record(_active, slot) ? Result::ok : Result::storage_error;
    }

    // Sector full: the record goes to the start of the other one, then the full one is
    // erased. Until the new record is complete, the old one is still there.
    const uint8_t other = (_active + 1) % Flash::kNumSectors;
    if (_dirty[other] && _erasing != other) {
        if (!_wait_erase()) return Result::storage_error;
        _flash->start_erase(other);
        _erasing = other;
    }
    if (!_wait_erase()) return Result::storage_error;
    if (_dirty[other]) return Result::storage_error; // the erase failed

    const auto ok = _write_record(other, 0);
    if (!ok) {
        _dirty[other] = true;
        return Result::storage_error;
    }
    _dirty[_active] = true;
    _active = other;
    _next_slot = 1;
    _start_pending_erase();
    return Result::ok;
}

void Settings::set_current_mode(const uint8_t mode)
{
    if (mode >= _data.mode_count || mode == _data.current_mode) return;
    _data.current_mode = mode;
    _pending_save = true;
    _pending_since = _now_ms ? _now_ms() : 0;
}

void Settings::process()
{
    if (!_flash) return;
    if (_erasing >= 0) {
        if (_flash->is_erasing()) return;
        if (_flash->erase_ok()) _dirty[_erasing] = false;
        _erasing = -1;
        return; // a failed erase is tried again on the next pass
    }
    // A mode switch, once the modes have stopped changing. With no erase running, save()
    // only blocks for a sector switch's erase, which isn't running either: it was
    // started (and finished) after the previous switch. A failed write is retried later.
    if (_pending_save && _now_ms() - _pending_since >= kModeSaveDelayMs) {
        const auto target = (_next_slot < kSlotsPerSector) ? _active : (_active + 1) % Flash::kNumSectors;
        if (!_dirty[target]) {
            if (save(_data) != Result::ok) {
                _pending_save = true;
                _pending_since = _now_ms();
            }
            return;
        }
    }
    _start_pending_erase();
}

void Settings::_start_pending_erase()
{
    if (_erasing >= 0) return;
    for (uint8_t sector = 0; sector < Flash::kNumSectors; sector++) {
        if (sector != _active && _dirty[sector]) {
            _flash->start_erase(sector);
            _erasing = sector;
            return;
        }
    }
}

// Programming and reading bank 2 wait for its erase anyway; this bounds the wait
bool Settings::_wait_erase()
{
    if (_erasing < 0) return true;
    const auto start = _now_ms();
    while (_flash->is_erasing()) {
        if (_now_ms() - start > kEraseWaitMs) return false;
    }
    if (_flash->erase_ok()) _dirty[_erasing] = false;
    _erasing = -1;
    return true;
}

bool Settings::_write_record(const uint8_t sector, const size_t slot)
{
    // Programming the same bank as a running erase isn't possible
    if (!_wait_erase()) return false;

    uint8_t record[kRecordSize];
    std::memset(record, 0, kRecordSize);
    put_u32(record, kRecordMagic);
    put_u32(&record[4], _seq);
    _data.pack(&record[kRecordBlobAt]);
    put_u32(&record[kRecordCrcAt], crc32(record, kRecordCrcAt));

    const auto offset = slot_offset(sector, slot);
    if (!_flash->program(offset, record, kRecordSize)) return false;
    uint8_t back[kRecordSize];
    return _flash->read(offset, back, kRecordSize) && std::memcmp(back, record, kRecordSize) == 0;
}
