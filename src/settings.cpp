#include "settings.h"

#include <cstring>
#include "usb_transfer/protocol.h"

using namespace synthux::audrey;
using usb_transfer::crc32;
using usb_transfer::get_u32;
using usb_transfer::put_u32;

// Data //////////////////////////////////////////////////////////////

/*
Blob, 32 bytes:
 0 layout version, 1 scale count, 2 default scale, 3 MIDI channel (0 all, 1..16),
 4 sensitivity, 5 clock sync, 6 body tracking, 7 input ducking (protocol 1.1; reserved
 and 0 before, which is "off", their factory value), 8..25 scales (3 x 6), 26..31
 reserved. Slots past the scale count are 0.
*/
static constexpr size_t kScalesAt = 8;

Settings::Data Settings::Data::factory()
{
    Data d;
    d.midi_channel = kMIDIChannel == kMIDIChannelAll ? kChannelAll : kMIDIChannel + 1;
    d.clock_sync = kUseMIDIClockWhenAvailable;
    return d;
}

bool Settings::Data::is_valid() const
{
    if (scale_count < 1 || scale_count > kMaxScales) return false;
    if (default_scale >= scale_count) return false;
    if (midi_channel > 16) return false;
    if (sensitivity >= kNumSensitivities) return false;
    for (size_t s = 0; s < scale_count; s++) {
        for (auto note: scales[s]) {
            if (note < kMinNote || note > kMaxNote) return false;
        }
    }
    return true;
}

void Settings::Data::pack(uint8_t* out) const
{
    std::memset(out, 0, kSize);
    out[0] = kLayoutVersion;
    out[1] = scale_count;
    out[2] = default_scale;
    out[3] = midi_channel;
    out[4] = sensitivity;
    out[5] = clock_sync ? 1 : 0;
    out[6] = body_tracking ? 1 : 0;
    out[7] = input_ducking ? 1 : 0;
    for (size_t s = 0; s < scale_count && s < kMaxScales; s++) {
        std::memcpy(&out[kScalesAt + s * kScaleNotes], scales[s].data(), kScaleNotes);
    }
}

bool Settings::Data::unpack(const uint8_t* in, Data& out)
{
    if (in[0] != kLayoutVersion || in[5] > 1 || in[6] > 1 || in[7] > 1) return false;
    for (size_t i = kScalesAt + kMaxScales * kScaleNotes; i < kSize; i++) if (in[i]) return false;

    Data d;
    d.scale_count = in[1];
    d.default_scale = in[2];
    d.midi_channel = in[3];
    d.sensitivity = in[4];
    d.clock_sync = in[5] == 1;
    d.body_tracking = in[6] == 1;
    d.input_ducking = in[7] == 1;
    if (d.scale_count < 1 || d.scale_count > kMaxScales) return false;
    for (size_t s = 0; s < kMaxScales; s++) {
        const auto* src = &in[kScalesAt + s * kScaleNotes];
        if (s < d.scale_count) {
            std::memcpy(d.scales[s].data(), src, kScaleNotes);
        }
        else {
            for (size_t n = 0; n < kScaleNotes; n++) if (src[n]) return false;
            d.scales[s].fill(0);
        }
    }
    if (!d.is_valid()) return false;
    out = d;
    return true;
}

// Slots past the count don't count: they're 0 in a blob, factory notes in a default Data
bool Settings::Data::operator==(const Data& other) const
{
    uint8_t a[kSize], b[kSize];
    pack(a);
    other.pack(b);
    return std::memcmp(a, b, kSize) == 0;
}

// Record log /////////////////////////////////////////////////////////

/*
Record, 64 bytes: magic u32, sequence u32, blob (32), reserved (20, 0), CRC-32 of
bytes 0..59. Erased flash reads 0xFF.
*/
static constexpr size_t kRecordBlobAt = 8;
static constexpr size_t kRecordCrcAt  = 60;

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

Settings::Result Settings::restore(const uint8_t mask)
{
    if (mask == 0 || (mask & ~kGroupAll)) return Result::invalid;
    const auto factory = Data::factory();
    auto d = _data;
    if (mask & kGroupScales) {
        d.scale_count = factory.scale_count;
        d.default_scale = factory.default_scale;
        d.scales = factory.scales;
    }
    if (mask & kGroupMidiChannel) d.midi_channel = factory.midi_channel;
    if (mask & kGroupPressure) d.sensitivity = factory.sensitivity;
    if (mask & kGroupClockSync) d.clock_sync = factory.clock_sync;
    if (mask & kGroupBodyTracking) d.body_tracking = factory.body_tracking;
    if (mask & kGroupInputDucking) d.input_ducking = factory.input_ducking;
    return save(d);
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
