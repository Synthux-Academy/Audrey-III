// Host tests for the auto-sleep logic (src/hw/integrated/rest_logic.h).
// Run: make -C tests   (builds and runs both the release and the SLEEP_TEST=1 variant)

#include <cstdio>
#include <cstring>
#include <vector>

#include "hw/integrated/rest_logic.h"

using namespace synthux::rest;

static int failures = 0;
#define CHECK(cond)                                                       \
    do                                                                    \
    {                                                                     \
        if(!(cond))                                                       \
        {                                                                 \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);   \
            failures++;                                                   \
        }                                                                 \
    } while(0)

static void TestTimeout()
{
#if SLEEP_TEST
    CHECK(kIdleTimeoutMs == 20000u);
#else
    CHECK(kIdleTimeoutMs == 1200000u); // exactly 20 min
#endif
    IdleTimer t;
    t.Reset(1000, Source::Start);
    CHECK(!t.Expired(1000 + kIdleTimeoutMs - 1));
    CHECK(t.Expired(1000 + kIdleTimeoutMs));
    CHECK(!t.EnterDue(1000 + kIdleTimeoutMs - kEnterLeadMs - 1));
    CHECK(t.EnterDue(1000 + kIdleTimeoutMs - kEnterLeadMs));
    // Wraps with System::GetNow after 49 days
    t.Reset(0xFFFFFF00u, Source::Knob);
    CHECK(t.IdleMs(0x100u) == 0x200u);
    CHECK(!t.Expired(0x100u));
    CHECK(t.LastSource() == Source::Knob);
}

// Each source resets the timer; nothing else does
static void TestResetPerSource()
{
    for(size_t i = 0; i < kSourceCount; i++)
    {
        const Source   src = static_cast<Source>(i);
        Activity       a;
        ActivityReader r;
        Machine        m;
        m.Start(0);
        CHECK(r.Poll(a) == Source::Count);
        // Just before the fade would start, the event comes in
        const uint32_t t1 = kIdleTimeoutMs - kEnterLeadMs - 1;
        CHECK(m.Update(t1, r.Poll(a), true, false) == kNone);
        a.Note(src);
        CHECK(m.Update(t1, r.Poll(a), true, false) == kNone);
        CHECK(m.Timer().LastSource() == src);
        // The full timeout counts again from the event
        CHECK(m.Update(t1 + kIdleTimeoutMs - kEnterLeadMs - 1, r.Poll(a), true, false) == kNone);
        CHECK(m.GetState() == State::Awake);
        CHECK(m.Update(t1 + kIdleTimeoutMs - kEnterLeadMs, r.Poll(a), true, false) == kStartFadeOut);
        CHECK(SourceName(src)[0] != '?');
    }
}

static void TestReaderTakesAllChanges()
{
    Activity       a;
    ActivityReader r;
    a.Note(Source::Midi);
    a.Note(Source::Touch);
    CHECK(r.Poll(a) == Source::Touch); // lowest index first, both taken in
    CHECK(r.Poll(a) == Source::Count);
    // A counter wrapping still counts as a change
    a.count[static_cast<size_t>(Source::Sync)] = 0xFFFFFFFFu;
    CHECK(r.Poll(a) == Source::Sync);
    a.Note(Source::Sync);
    CHECK(r.Poll(a) == Source::Sync);
}

static void TestMachineCycle()
{
    Machine m;
    m.Start(0);
    const uint32_t due = kIdleTimeoutMs - kEnterLeadMs;
    // Auto-sleep off: never rests, however long
    CHECK(m.Update(due * 3, Source::Count, false, false) == kNone);
    CHECK(m.GetState() == State::Awake);

    m.Start(0);
    CHECK(m.Update(due, Source::Count, true, false) == kStartFadeOut);
    CHECK(m.GetState() == State::FadingOut);
    // Still fading
    CHECK(m.Update(due + 5, Source::Count, true, false) == kNone);
    // Faded: mute, rest display; by the timeout at the latest
    const uint8_t enter = m.Update(due + kFadeOutMs, Source::Count, true, true);
    CHECK(enter == (kDacMute | kLedsRest | kLogEnter));
    CHECK(due + kFadeOutMs <= kIdleTimeoutMs);
    CHECK(m.GetState() == State::Resting);
    CHECK(m.Update(due + 100000, Source::Count, true, true) == kNone);
    // Wake: unmute, fade in, LEDs back
    const uint8_t wake = m.Update(due + 100001, Source::Touch, true, true);
    CHECK(wake == (kDacUnmute | kStartFadeIn | kLedsNormal | kLogWake));
    CHECK(m.GetState() == State::Awake);
    CHECK(m.Timer().IdleMs(due + 100001) == 0);

    // Activity during the fade turns it round, the DAC never muted
    m.Start(0);
    CHECK(m.Update(due, Source::Count, true, false) == kStartFadeOut);
    CHECK(m.Update(due + 3, Source::Sound, true, false) == kStartFadeIn);
    CHECK(m.GetState() == State::Awake);
}

static void TestSilenceRule()
{
    constexpr size_t n = 128;
    float l[n] = {}, r[n] = {};
    CHECK(!IsSound(BlockPeak(l, r, n)));
    // Codec hiss, about -81 dBFS
    for(size_t i = 0; i < n; i++)
        l[i] = r[i] = (i & 1) ? 0.0001f : -0.0001f;
    CHECK(!IsSound(BlockPeak(l, r, n)));
    CHECK(!IsInput(BlockPeak(l, r, n)));
    // Just under -60 dBFS: silent
    l[10] = -0.00099f;
    CHECK(!IsSound(BlockPeak(l, r, n)));
    // One sample at -60 dBFS anywhere in the block (either channel, either sign)
    // is sound: any 2 ms window holding it has sound too
    r[127] = -0.001f;
    CHECK(IsSound(BlockPeak(l, r, n)));
    r[127] = 0.f;
    l[0] = 0.0011f;
    CHECK(IsSound(BlockPeak(l, r, n)));
    // Input: the gate's open level, -54 dBFS
    CHECK(!IsInput(0.0019f));
    CHECK(IsInput(0.002f));
    CHECK(kSilenceLevel == 0.001f && kInputWakeLevel == 0.002f);

    // 2 ms at 48 kHz is 96 samples: a sound burst shorter than a block still counts
    float l2[96] = {}, r2[96] = {};
    r2[95] = 0.002f;
    CHECK(IsSound(BlockPeak(l2, r2, 96)));
}

static void TestFade()
{
    Fade f;
    f.Init(48000.f);
    int n = 0;
    while(f.Next(true) > 0.f && n < 100000)
        n++;
    // 20 ms at 48 kHz: 960 samples
    CHECK(n >= 955 && n <= 962);
    n = 0;
    while(f.Next(false) < 1.f && n < 100000)
        n++;
    CHECK(n >= 235 && n <= 241); // 5 ms
    CHECK(f.Gain() == 1.f);
}

static void TestRecords()
{
    uint8_t rec[kRecordBytes];
    EncodeRecord(false, rec);
    CHECK(DecodeRecord(rec) == RecordState::Off);
    EncodeRecord(true, rec);
    CHECK(DecodeRecord(rec) == RecordState::On);
    CHECK(rec[4] == kRecordVersion);
    // Any single bit flipped is caught
    for(size_t b = 0; b < kRecordBytes * 8; b++)
    {
        uint8_t bad[kRecordBytes];
        std::memcpy(bad, rec, kRecordBytes);
        bad[b / 8] ^= 1 << (b % 8);
        CHECK(DecodeRecord(bad) == RecordState::Invalid);
    }
    // Another version can't be misread
    uint8_t v2[kRecordBytes];
    EncodeRecord(false, v2);
    v2[4] = 2;
    PutU32(v2 + 28, Crc32(v2, 28));
    CHECK(DecodeRecord(v2) == RecordState::Invalid);
    uint8_t blank[kRecordBytes];
    std::memset(blank, 0xFF, kRecordBytes);
    CHECK(DecodeRecord(blank) == RecordState::Blank);
    // CRC-32 check value
    CHECK(Crc32(reinterpret_cast<const uint8_t*>("123456789"), 9) == 0xCBF43926u);
}

struct FakeSector
{
    std::vector<uint8_t> bytes;
    std::vector<bool>    ecc_error;
    explicit FakeSector(size_t n) : bytes(n * kRecordBytes, 0xFF), ecc_error(n, false) {}
    size_t count() const { return ecc_error.size(); }
    void   Put(size_t i, bool on) { EncodeRecord(on, &bytes[i * kRecordBytes]); }
    ScanResult Scan()
    {
        return ScanRecords(count(), [this](size_t i, uint8_t* out) {
            std::memcpy(out, &bytes[i * kRecordBytes], kRecordBytes);
            return !ecc_error[i];
        });
    }
};

static void TestScan()
{
    FakeSector s(8);
    ScanResult r = s.Scan();
    CHECK(r.on && r.next_free == 0 && r.used == 0); // blank: on, as delivered
    s.Put(0, false);
    r = s.Scan();
    CHECK(!r.on && r.next_free == 1);
    s.Put(1, true);
    s.Put(2, false);
    r = s.Scan();
    CHECK(!r.on && r.next_free == 3 && r.used == 3);
    // A record cut short by a power loss: unreadable, so on; the next one goes after it
    s.ecc_error[3] = true;
    s.bytes[3 * kRecordBytes] = 0x00;
    r = s.Scan();
    CHECK(r.on && r.next_free == 4);
    s.Put(4, false);
    r = s.Scan();
    CHECK(!r.on && r.next_free == 5);
    // Full sector: next_free == count, the caller erases
    for(size_t i = 5; i < 8; i++)
        s.Put(i, i == 7);
    r = s.Scan();
    CHECK(r.on && r.next_free == 8 && r.used == 8);
}

int main()
{
    TestTimeout();
    TestResetPerSource();
    TestReaderTakesAllChanges();
    TestMachineCycle();
    TestSilenceRule();
    TestFade();
    TestRecords();
    TestScan();
    std::printf("%s (SLEEP_TEST=%d, timeout %u ms): %d failure(s)\n", failures ? "FAILED" : "passed",
                SLEEP_TEST, static_cast<unsigned>(kIdleTimeoutMs), failures);
    return failures ? 1 : 0;
}
