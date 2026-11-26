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

static Data user_data(uint8_t seed)
{
    Data d;
    d.scale_count = 2;
    d.default_scale = 1;
    d.midi_channel = 1 + seed % 16;
    d.sensitivity = seed % 3;
    d.clock_sync = seed % 2;
    d.body_tracking = seed % 3 == 1;
    d.input_ducking = seed % 5 != 0;
    for (size_t s = 0; s < 2; s++)
        for (size_t n = 0; n < Settings::kScaleNotes; n++)
            d.scales[s][n] = 30 + (seed + s * 7 + n * 3) % 40;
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
    test("factory values: the built-in scales, minor pentatonic at power-up, mid, config.h's MIDI defaults", [] {
        auto f = Data::factory();
        CHECK(f.scale_count == 3);
        CHECK(f.default_scale == 0);
        CHECK(f.scales == Settings::kFactoryScales);
        CHECK(f.sensitivity == 1);
        CHECK(f.midi_channel == (kMIDIChannel == kMIDIChannelAll ? 0 : kMIDIChannel + 1));
        CHECK(f.clock_sync == kUseMIDIClockWhenAvailable);
        CHECK(!f.body_tracking && !f.input_ducking);
        CHECK(f.is_valid());
    });

    test("blob: round trip, layout, unused slots are 0", [] {
        auto d = user_data(5);
        uint8_t blob[Data::kSize];
        d.pack(blob);
        CHECK(blob[0] == 1 && blob[1] == 2 && blob[2] == 1 && blob[3] == d.midi_channel);
        CHECK(blob[4] == d.sensitivity && blob[5] == d.clock_sync);
        CHECK(blob[6] == d.body_tracking && blob[7] == d.input_ducking);
        CHECK(blob[8] == d.scales[0][0] && blob[14] == d.scales[1][0]);
        for (size_t i = 20; i < Data::kSize; i++) CHECK(blob[i] == 0);
        Data back;
        CHECK(Data::unpack(blob, back));
        CHECK(back == d);
    });

    test("blob: invalid ones are rejected", [] {
        uint8_t good[Data::kSize];
        Data::factory().pack(good);
        auto rejects = [&](size_t at, uint8_t value) {
            uint8_t b[Data::kSize];
            std::memcpy(b, good, sizeof b);
            b[at] = value;
            Data d;
            return !Data::unpack(b, d);
        };
        CHECK(rejects(0, 2));      // layout version
        CHECK(rejects(1, 0));      // no scale
        CHECK(rejects(1, 4));      // too many
        CHECK(rejects(2, 3));      // default past the count
        CHECK(rejects(3, 17));     // channel
        CHECK(rejects(4, 3));      // sensitivity
        CHECK(rejects(5, 2));      // clock sync
        CHECK(rejects(6, 2));      // body tracking
        CHECK(rejects(7, 2));      // input ducking
        CHECK(rejects(26, 1));     // reserved
        CHECK(rejects(8, 15));     // below the engine's range
        CHECK(rejects(25, 73));    // above it
        CHECK(rejects(31, 1));     // reserved
        uint8_t two[Data::kSize];
        auto d = user_data(1);
        d.pack(two);
        two[20] = 40; // a note in the unused third slot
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
        bad.default_scale = 2;
        CHECK(settings.save(bad) == Result::invalid);
        CHECK(settings.data() == user_data(1));
        CHECK(settings.next_slot() == 1);
    });

    test("restore: each group to factory, the others kept", [] {
        RamFlash flash;
        Settings settings;
        boot(settings, flash);
        const auto user = user_data(3);
        const auto f = Data::factory();
        settings.save(user);
        CHECK(settings.restore(Settings::kGroupMidiChannel) == Result::ok);
        CHECK(settings.data().midi_channel == f.midi_channel);
        CHECK(settings.data().scales[0] == user.scales[0] && settings.data().sensitivity == user.sensitivity);
        CHECK(settings.restore(Settings::kGroupScales) == Result::ok);
        CHECK(settings.data().scale_count == 3 && settings.data().scales == f.scales && settings.data().default_scale == 0);
        CHECK(settings.data().sensitivity == user.sensitivity && settings.data().clock_sync == user.clock_sync);
        CHECK(settings.data().body_tracking == user.body_tracking && settings.data().input_ducking == user.input_ducking);
        CHECK(settings.restore(Settings::kGroupBodyTracking) == Result::ok);
        CHECK(!settings.data().body_tracking && settings.data().input_ducking == user.input_ducking);
        CHECK(settings.restore(Settings::kGroupInputDucking) == Result::ok);
        CHECK(!settings.data().input_ducking);
        CHECK(settings.restore(Settings::kGroupPressure | Settings::kGroupClockSync) == Result::ok);
        CHECK(settings.data() == f);
        settings.save(user);
        CHECK(settings.restore(Settings::kGroupAll) == Result::ok);
        CHECK(settings.data() == f);
        CHECK(settings.restore(0) == Result::invalid);
        CHECK(settings.restore(0x40) == Result::invalid);
        Settings again;
        boot(again, flash);
        CHECK(again.data() == f);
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

    test("an old layout version reads as no record", [] {
        RamFlash flash;
        Settings settings;
        boot(settings, flash);
        settings.save(user_data(1));
        // Rewrite the record as layout 2, with a matching CRC
        auto* r = &flash.mem[0];
        r[8] = 2;
        usb_transfer::put_u32(&r[60], usb_transfer::crc32(r, 60));
        Settings again;
        boot(again, flash);
        CHECK(again.data() == Data::factory());
    });

    std::printf(failures ? "\n%d failed\n" : "\nall passed\n", failures);
    return failures ? 1 : 0;
}
