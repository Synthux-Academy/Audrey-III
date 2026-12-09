// src/settings.cpp on the host: the blob and the record log in flash (RamFlash).
// Run through run.sh.
#include <cstdio>
#include <cstdlib>
#include <functional>
#include "ram_flash.h"
#include "usb_transfer/protocol.h"

using namespace synthux::audrey;
using Data = Settings::Data;
using Result = Settings::Result;

static uint32_t fake_ms = 0;
static uint32_t now_ms() { return fake_ms += 10; }

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); failures++; } } while (0)

static void test(const char* name, std::function<void()> body)
{
    const auto before = failures;
    try { body(); }
    catch (const std::string& e) { std::printf("  FAIL: flash misuse: %s\n", e.c_str()); failures++; }
    std::printf("%s %s\n", failures == before ? "ok  " : "FAIL", name);
}

static Settings::Mode user_mode(uint8_t seed)
{
    Settings::Mode m;
    m.scale_count = 1 + seed % 3;
    m.default_scale = m.scale_count - 1;
    m.sensitivity = seed % 3;
    m.body_tracking = seed % 3 == 1;
    m.input_ducking = seed % 5 != 0;
    m.pump_size = seed % 3;
    for (size_t s = 0; s < Settings::kMaxScales; s++)
        for (size_t n = 0; n < Settings::kScaleNotes; n++)
            m.scales[s][n] = 30 + (seed + s * 7 + n * 3) % 40;
    return m;
}

static Data user_data(uint8_t seed)
{
    Data d;
    d.mode_count = 2 + seed % 2;
    d.current_mode = seed % d.mode_count;
    d.midi_channel = 1 + seed % 16;
    d.clock_sync = seed % 2;
    d.bend_range = seed % (Settings::kMaxBendRange + 1);
    for (size_t m = 0; m < d.mode_count; m++) d.modes[m] = user_mode(seed + m * 11);
    return d;
}

// A fresh Settings on the same flash, as at power-up
static void boot(Settings& settings, RamFlash& flash)
{
    flash.power_cycle();
    settings.init(&flash, now_ms);
    settings.read();
}

static void settle(Settings& settings)
{
    for (int i = 0; i < 100; i++) settings.process();
}

int main()
{
    test("factory values: one mode, the built-in scales, minor pentatonic at power-up, mid, body tracking on, 1-bar pump, config.h's MIDI defaults, bend 2", [] {
        auto f = Data::factory();
        CHECK(f.mode_count == 1 && f.current_mode == 0);
        const auto& m = f.mode();
        CHECK(m.scale_count == 3);
        CHECK(m.default_scale == 0);
        CHECK(m.scales == Settings::kFactoryScales);
        CHECK(m.sensitivity == 1);
        CHECK(m.body_tracking && !m.input_ducking);
        CHECK(m.pump_size == 0); // 1 bar
        CHECK(f.midi_channel == (kMIDIChannel == kMIDIChannelAll ? 0 : kMIDIChannel + 1));
        CHECK(f.clock_sync == kUseMIDIClockWhenAvailable);
        CHECK(f.bend_range == 2);
        CHECK(f.is_valid());
    });

    test("blob: round trip, layout, unused modes and slots are 0", [] {
        auto d = user_data(4); // 2 modes, the first with 2 scales
        uint8_t blob[Data::kSize];
        d.pack(blob);
        CHECK(Data::kSize == 80);
        CHECK(blob[0] == 3 && blob[1] == 2 && blob[2] == d.current_mode && blob[3] == d.midi_channel && blob[4] == d.clock_sync);
        CHECK(blob[5] == d.bend_range && blob[6] == 0 && blob[7] == 0);
        const auto& m0 = d.modes[0];
        CHECK(blob[8] == m0.scale_count && blob[9] == m0.default_scale && blob[10] == m0.sensitivity);
        CHECK(blob[11] == m0.body_tracking && blob[12] == m0.input_ducking);
        CHECK(blob[14] == m0.scales[0][0] && blob[20] == m0.scales[1][0]);
        for (size_t i = 14 + 6 * m0.scale_count; i < 32; i++) CHECK(blob[i] == 0); // unused scale slots
        CHECK(blob[32] == d.modes[1].scale_count);
        for (size_t i = 56; i < Data::kSize; i++) CHECK(blob[i] == 0);            // the unused third mode
        Data back;
        CHECK(Data::unpack(blob, back));
        CHECK(back == d);
    });

    test("blob: invalid ones are rejected", [] {
        uint8_t good[Data::kSize];
        auto three = user_data(1); // 3 modes
        three.modes[0].scale_count = 3;
        three.pack(good);
        {
            Data d;
            CHECK(Data::unpack(good, d));
        }
        auto rejects = [&](size_t at, uint8_t value) {
            uint8_t b[Data::kSize];
            std::memcpy(b, good, sizeof b);
            b[at] = value;
            Data d;
            return !Data::unpack(b, d);
        };
        CHECK(rejects(0, 1));      // layout version
        CHECK(rejects(1, 0));      // no mode
        CHECK(rejects(1, 4));      // too many
        CHECK(rejects(2, 3));      // current mode past the count
        CHECK(rejects(3, 17));     // channel
        CHECK(rejects(4, 2));      // clock sync
        CHECK(rejects(5, 13));     // bend range past 12
        CHECK(rejects(6, 1));      // reserved
        CHECK(rejects(7, 1));      // reserved
        CHECK(rejects(8, 0));      // mode 0: no scale
        CHECK(rejects(8, 4));      // too many
        CHECK(rejects(9, 3));      // default scale past the count
        CHECK(rejects(10, 3));     // sensitivity
        CHECK(rejects(11, 2));     // body tracking
        CHECK(rejects(12, 2));     // input ducking
        CHECK(rejects(13, 3));     // pump size
        CHECK(rejects(14, 15));    // below the engine's range
        CHECK(rejects(31, 73));    // above it
        CHECK(rejects(56 + 10, 3)); // mode 2's sensitivity
        uint8_t two[Data::kSize];
        auto d = user_data(4); // 2 modes
        d.pack(two);
        two[60] = 1; // a byte in the unused third mode
        Data out;
        CHECK(!Data::unpack(two, out));
    });

    test("blank flash: factory settings, nothing written", [] {
        RamFlash flash;
        Settings settings;
        boot(settings, flash);
        CHECK(settings.data() == Data::factory());
        settle(settings);
        CHECK(flash.erases == 0);
    });

    test("save, then the newest record wins at power-up", [] {
        RamFlash flash;
        Settings settings;
        boot(settings, flash);
        for (uint8_t i = 0; i < 5; i++) CHECK(settings.save(user_data(i)) == Result::ok);
        CHECK(settings.next_slot() == 5);
        Settings again;
        boot(again, flash);
        CHECK(again.data() == user_data(4));
        CHECK(again.next_slot() == 5);
        CHECK(again.save(user_data(9)) == Result::ok);
        Settings third;
        boot(third, flash);
        CHECK(third.data() == user_data(9));
    });

    test("invalid settings change nothing", [] {
        RamFlash flash;
        Settings settings;
        boot(settings, flash);
        CHECK(settings.save(user_data(1)) == Result::ok);
        auto bad = user_data(2);
        bad.modes[1].default_scale = 3;
        CHECK(settings.save(bad) == Result::invalid);
        CHECK(settings.data() == user_data(1));
        CHECK(settings.next_slot() == 1);
    });

    test("a mode switch is in use at once and stored 3 s after the last one", [] {
        RamFlash flash;
        Settings settings;
        boot(settings, flash);
        auto d = user_data(1); // 3 modes
        d.current_mode = 0;
        settings.save(d);
        const auto slots = settings.next_slot();
        // Cycling through the modes quickly writes one record, for where it stopped
        settings.set_current_mode(1);
        CHECK(settings.data().current_mode == 1 && settings.has_pending_save());
        settings.process();
        settings.set_current_mode(2);
        settings.process();
        settings.set_current_mode(0);
        settings.set_current_mode(1);
        CHECK(settings.next_slot() == slots);
        for (int i = 0; i < 299; i++) settings.process(); // 10 ms per clock read: just under 3 s
        CHECK(settings.next_slot() == slots);
        for (int i = 0; i < 100; i++) settings.process();
        CHECK(settings.next_slot() == slots + 1 && !settings.has_pending_save());
        Settings again;
        boot(again, flash);
        CHECK(again.data().current_mode == 1);
        // No such mode, or the one already playing: nothing to store
        again.set_current_mode(3);
        again.set_current_mode(1);
        CHECK(!again.has_pending_save());
    });

    test("a mode switch lost to a power cut: the mode before comes back", [] {
        RamFlash flash;
        Settings settings;
        boot(settings, flash);
        auto d = user_data(1);
        d.current_mode = 2;
        settings.save(d);
        settings.set_current_mode(0);
        Settings again;
        boot(again, flash);
        CHECK(again.data().current_mode == 2);
    });

    test("a save from the page carries a pending mode switch", [] {
        RamFlash flash;
        Settings settings;
        boot(settings, flash);
        auto d = user_data(1);
        d.current_mode = 0;
        settings.save(d);
        settings.set_current_mode(2);
        auto edited = settings.data();
        edited.midi_channel = 9;
        CHECK(settings.save(edited) == Result::ok);
        CHECK(!settings.has_pending_save());
        Settings again;
        boot(again, flash);
        CHECK(again.data().current_mode == 2 && again.data().midi_channel == 9);
    });

    test("a mode switch never waits for an erase: it's stored after it", [] {
        RamFlash flash;
        flash.erase_polls = 300;
        Settings settings;
        boot(settings, flash);
        auto d = user_data(1);
        d.current_mode = 0;
        for (size_t i = 0; i <= Settings::kSlotsPerSector; i++) settings.save(d); // sector 1, sector 0 erasing
        CHECK(settings.active_sector() == 1);
        settings.set_current_mode(1);
        for (int i = 0; i < 200; i++) settings.process(); // erase still running
        CHECK(settings.has_pending_save());
        for (int i = 0; i < 500; i++) settings.process();
        CHECK(!settings.has_pending_save());
        Settings again;
        boot(again, flash);
        CHECK(again.data().current_mode == 1);
    });

    test("a full sector: the next record starts the other one, the full one is erased", [] {
        RamFlash flash;
        Settings settings;
        boot(settings, flash);
        for (size_t i = 0; i < Settings::kSlotsPerSector; i++) settings.save(user_data(i % 50));
        CHECK(settings.active_sector() == 0 && settings.next_slot() == Settings::kSlotsPerSector);
        CHECK(settings.save(user_data(77)) == Result::ok);
        CHECK(settings.active_sector() == 1 && settings.next_slot() == 1);
        settle(settings);
        CHECK(flash.erases == 1);
        for (size_t i = 0; i < Settings::Flash::kSectorSize; i++) if (flash.mem[i] != 0xFF) { CHECK(!"sector 0 erased"); break; }
        Settings again;
        boot(again, flash);
        CHECK(again.data() == user_data(77) && again.active_sector() == 1);
        // ...and back to sector 0 after another full sector
        for (size_t i = 1; i < Settings::kSlotsPerSector; i++) again.save(user_data(i % 50));
        CHECK(again.save(user_data(88)) == Result::ok);
        CHECK(again.active_sector() == 0);
        Settings third;
        boot(third, flash);
        CHECK(third.data() == user_data(88));
    });

    test("a save right after a switch waits for the erase", [] {
        RamFlash flash;
        flash.erase_polls = 50;
        Settings settings;
        boot(settings, flash);
        for (size_t i = 0; i <= Settings::kSlotsPerSector; i++) settings.save(user_data(i % 50));
        CHECK(settings.active_sector() == 1);
        CHECK(settings.save(user_data(99)) == Result::ok); // RamFlash throws on a program during an erase
        Settings again;
        boot(again, flash);
        CHECK(again.data() == user_data(99));
    });

    test("power lost while writing a record: the one before wins, its slot isn't reused", [] {
        for (int cut = 0; cut < 2; cut++) { // in the first or the second flash word
            RamFlash flash;
            Settings settings;
            boot(settings, flash);
            settings.save(user_data(1));
            settings.save(user_data(2));
            flash.cut_after_words = cut;
            CHECK(settings.save(user_data(3)) == Result::storage_error);
            CHECK(settings.data() == user_data(3)); // in use until the power goes
            Settings again;
            boot(again, flash);
            CHECK(again.data() == user_data(2));
            CHECK(again.next_slot() == 3);
            CHECK(again.save(user_data(4)) == Result::ok);
            Settings third;
            boot(third, flash);
            CHECK(third.data() == user_data(4));
        }
    });

    test("power lost while switching sectors: no record is lost", [] {
        // During the write to the new sector
        {
            RamFlash flash;
            Settings settings;
            boot(settings, flash);
            for (size_t i = 0; i < Settings::kSlotsPerSector; i++) settings.save(user_data(i % 50));
            const auto last = user_data((Settings::kSlotsPerSector - 1) % 50);
            flash.cut_after_words = 1;
            CHECK(settings.save(user_data(66)) == Result::storage_error);
            Settings again;
            boot(again, flash);
            CHECK(again.data() == last);
            settle(again); // the torn sector 1 is erased in the background...
            CHECK(again.save(user_data(67)) == Result::ok); // ...and taken for the next one
            CHECK(again.active_sector() == 1);
            Settings third;
            boot(third, flash);
            CHECK(third.data() == user_data(67));
        }
        // During the erase of the old sector
        {
            RamFlash flash;
            flash.erase_polls = 1000;
            Settings settings;
            boot(settings, flash);
            for (size_t i = 0; i <= Settings::kSlotsPerSector; i++) settings.save(user_data(i % 50));
            settings.process(); // the erase of sector 0 is running
            Settings again;
            boot(again, flash); // cut halfway: sector 0 is garbage
            CHECK(again.data() == user_data(Settings::kSlotsPerSector % 50));
            CHECK(again.active_sector() == 1);
            flash.erase_polls = 3;
            settle(again);
            CHECK(flash.mem[0] == 0xFF);
        }
    });

    test("unreadable and corrupt records are skipped", [] {
        RamFlash flash;
        Settings settings;
        boot(settings, flash);
        settings.save(user_data(1));
        settings.save(user_data(2));
        settings.save(user_data(3));
        flash.ecc_words.insert(2 * Settings::kRecordSize + 32); // the newest, second word
        flash.mem[1 * Settings::kRecordSize + 12] ^= 1;          // the one before, CRC breaks
        Settings again;
        boot(again, flash);
        CHECK(again.data() == user_data(1));
        CHECK(again.next_slot() == 3);
    });

    test("a program failure is reported, the settings are in use anyway", [] {
        RamFlash flash;
        Settings settings;
        boot(settings, flash);
        flash.fail_program = true;
        CHECK(settings.save(user_data(5)) == Result::storage_error);
        CHECK(settings.data() == user_data(5));
        flash.fail_program = false;
        CHECK(settings.save(user_data(6)) == Result::ok);
    });

    test("a program that reads back wrong is reported", [] {
        RamFlash flash;
        Settings settings;
        boot(settings, flash);
        flash.corrupt_program = true;
        CHECK(settings.save(user_data(5)) == Result::storage_error);
        flash.corrupt_program = false;
        CHECK(settings.save(user_data(6)) == Result::ok);
        Settings again;
        boot(again, flash);
        CHECK(again.data() == user_data(6));
    });

    test("both sectors full of valid records: the highest sequence wins, not the last one scanned", [] {
        RamFlash flash;
        Settings settings;
        boot(settings, flash);
        // Fill sector 0, then sector 1, then switch back to sector 0
        for (size_t i = 0; i < 2 * Settings::kSlotsPerSector; i++) {
            settings.save(user_data(i % 50));
            settle(settings);
        }
        CHECK(settings.active_sector() == 1);
        CHECK(settings.save(user_data(91)) == Result::ok);
        CHECK(settings.active_sector() == 0);
        // Power lost before the erase of sector 1 got anywhere: it's still full of
        // older records, scanned after sector 0
        RamFlash copy;
        copy.mem = flash.mem;
        Settings again;
        boot(again, copy);
        CHECK(again.data() == user_data(91));
        CHECK(again.active_sector() == 0 && again.next_slot() == 1);
    });

    test("a failed erase is retried", [] {
        RamFlash flash;
        Settings settings;
        boot(settings, flash);
        for (size_t i = 0; i <= Settings::kSlotsPerSector; i++) settings.save(user_data(i % 50));
        flash.fail_erase = true;
        settle(settings);
        CHECK(flash.mem[0] != 0xFF);
        flash.fail_erase = false;
        settle(settings);
        CHECK(flash.mem[0] == 0xFF);
    });

    test("blob: layout 2 (before the bend range) reads, with the default range", [] {
        auto d = user_data(5);
        d.bend_range = 9;
        uint8_t blob[Data::kSize];
        d.pack(blob);
        blob[0] = 2;
        blob[5] = 0; // reserved in layout 2
        Data back;
        CHECK(Data::unpack(blob, back));
        CHECK(back.bend_range == Settings::kDefaultBendRange);
        back.bend_range = d.bend_range;
        CHECK(back == d);
        blob[5] = 1; // must stay 0 in layout 2
        CHECK(!Data::unpack(blob, back));
    });

    test("a layout 2 record keeps its settings after an update", [] {
        RamFlash flash;
        Settings settings;
        boot(settings, flash);
        auto d = user_data(1);
        d.bend_range = 9;
        settings.save(d);
        // Rewrite the record as layout 2, as stored by firmware before the bend range
        auto* r = &flash.mem[0];
        r[8] = 2;
        r[8 + 5] = 0;
        usb_transfer::put_u32(&r[92], usb_transfer::crc32(r, 92));
        Settings again;
        boot(again, flash);
        d.bend_range = Settings::kDefaultBendRange;
        CHECK(again.data() == d);
    });

    test("another layout version reads as no record", [] {
        RamFlash flash;
        Settings settings;
        boot(settings, flash);
        settings.save(user_data(1));
        // Rewrite the record as a layout this firmware doesn't know, with a matching CRC
        auto* r = &flash.mem[0];
        r[8] = 4;
        usb_transfer::put_u32(&r[92], usb_transfer::crc32(r, 92));
        Settings again;
        boot(again, flash);
        CHECK(again.data() == Data::factory());
    });

    std::printf(failures ? "\n%d failed\n" : "\nall passed\n", failures);
    return failures ? 1 : 0;
}
