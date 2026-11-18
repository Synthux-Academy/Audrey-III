// Host tests for the auto-sleep logic (src/hw/integrated/rest_logic.h).
// Run: make -C tests   (builds and runs both the release and the SLEEP_TEST=1 variant)

#include <cmath>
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

// Falling asleep: the last 30 s before rest (10 s in a test build), so it starts at
// 19:30 (10 s) idle and ends where rest begins
static void TestFallAsleepTiming()
{
#if SLEEP_TEST
    CHECK(kFallAsleepMs == 10000u);
    CHECK(kFallAsleepAtMs == 10000u); // test build: from 10 s, rest at 20 s
#else
    CHECK(kFallAsleepMs == 30000u);
    CHECK(kFallAsleepAtMs == (19u * 60u + 30u) * 1000u); // 19:30
#endif
    CHECK(kFallAsleepAtMs + kFallAsleepMs == kIdleTimeoutMs);
    CHECK(kFallAsleepAtMs < kIdleTimeoutMs - kEnterLeadMs);
    IdleTimer t;
    t.Reset(5000, Source::Touch);
    CHECK(!t.FallAsleepDue(5000 + kFallAsleepAtMs - 1));
    CHECK(t.FallAsleepDue(5000 + kFallAsleepAtMs));
    CHECK(t.FallAsleepAt() == 5000 + kFallAsleepAtMs);
    // Across the clock's wrap
    t.Reset(0xFFFFFFF0u, Source::Knob);
    CHECK(t.FallAsleepAt() == static_cast<uint32_t>(0xFFFFFFF0u + kFallAsleepAtMs));
    CHECK(t.FallAsleepDue(t.FallAsleepAt()));
    CHECK(!t.FallAsleepDue(t.FallAsleepAt() - 1));

    // Progress for the LEDs: 0 to 1 over the phase, from the clock, clamped
    const uint32_t s = 0xFFFFF000u; // wraps during the phase
    CHECK(FallAsleepProgress(s, s) == 0.f);
    CHECK(std::fabs(FallAsleepProgress(s, s + kFallAsleepMs / 2) - 0.5f) < 1e-6f);
    CHECK(FallAsleepProgress(s, s + kFallAsleepMs - 1) < 1.f);
    CHECK(FallAsleepProgress(s, s + kFallAsleepMs) == 1.f);
    CHECK(FallAsleepProgress(s, s + kFallAsleepMs + 123456) == 1.f);
    // When the fade starts, as the LEDs see it: all but the last 25 ms
    CHECK(FallAsleepProgress(0, kFallAsleepMs - kEnterLeadMs) > 0.99f);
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
        // Just before falling asleep would start, the event comes in
        const uint32_t t1 = kFallAsleepAtMs - 1;
        CHECK(m.Update(t1, r.Poll(a), true, false) == kNone);
        a.Note(src);
        CHECK(m.Update(t1, r.Poll(a), true, false) == kNone);
        CHECK(m.Timer().LastSource() == src);
        // The full time counts again from the event
        CHECK(m.Update(t1 + kFallAsleepAtMs - 1, r.Poll(a), true, false) == kNone);
        CHECK(m.GetState() == State::Awake);
        CHECK(m.Update(t1 + kFallAsleepAtMs, r.Poll(a), true, false) == (kLedsFallAsleep | kLogFallAsleep));
        CHECK(m.GetState() == State::FallingAsleep);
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
    const uint32_t fall = kFallAsleepAtMs;
    const uint32_t due  = kIdleTimeoutMs - kEnterLeadMs;
    // Auto-sleep off: never falls asleep or rests, however long
    for(uint32_t t = 0; t <= 3 * kIdleTimeoutMs; t += 250)
        CHECK(m.Update(t, Source::Count, false, false) == kNone);
    CHECK(m.GetState() == State::Awake);

    m.Start(0);
    CHECK(m.Update(fall - 1, Source::Count, true, false) == kNone);
    CHECK(m.GetState() == State::Awake);
    // Falling asleep: the LEDs only, nothing faded or muted
    CHECK(m.Update(fall, Source::Count, true, false) == (kLedsFallAsleep | kLogFallAsleep));
    CHECK(m.GetState() == State::FallingAsleep);
    CHECK(m.Timer().FallAsleepAt() == fall);
    CHECK(m.Update(fall + 1, Source::Count, true, false) == kNone);
    CHECK(m.Update(due - 1, Source::Count, true, false) == kNone);
    CHECK(m.GetState() == State::FallingAsleep);
    // Then the existing fade, at the same point as before
    CHECK(m.Update(due, Source::Count, true, false) == kStartFadeOut);
    CHECK(m.GetState() == State::FadingOut);
    // Still fading
    CHECK(m.Update(due + 5, Source::Count, true, false) == kNone);
    // Faded: mute, rest display; by the timeout at the latest
    const uint16_t enter = m.Update(due + kFadeOutMs, Source::Count, true, true);
    CHECK(enter == (kDacMute | kLedsRest | kLogEnter));
    CHECK(due + kFadeOutMs <= kIdleTimeoutMs);
    CHECK(m.GetState() == State::Resting);
    CHECK(m.Update(due + 100000, Source::Count, true, true) == kNone);
    // Wake: unmute, fade in, LEDs back
    const uint16_t wake = m.Update(due + 100001, Source::Touch, true, true);
    CHECK(wake == (kDacUnmute | kStartFadeIn | kLedsNormal | kLogWake));
    CHECK(m.GetState() == State::Awake);
    CHECK(m.Timer().IdleMs(due + 100001) == 0);

    // Activity during the fade turns it round, the DAC never muted, LEDs back
    m.Start(0);
    CHECK(m.Update(fall, Source::Count, true, false) == (kLedsFallAsleep | kLogFallAsleep));
    CHECK(m.Update(due, Source::Count, true, false) == kStartFadeOut);
    CHECK(m.Update(due + 3, Source::Sound, true, false) == (kStartFadeIn | kLedsNormal | kLogWake));
    CHECK(m.GetState() == State::Awake);

    // A main loop late by more than the whole phase still goes through it: one pass
    // falls asleep, the next starts the fade
    m.Start(0);
    CHECK(m.Update(due + 10, Source::Count, true, false) == (kLedsFallAsleep | kLogFallAsleep));
    CHECK(m.Update(due + 11, Source::Count, true, false) == kStartFadeOut);
    CHECK(m.GetState() == State::FadingOut);
}

// Any activity while falling asleep: awake again at once, only the LEDs go back
// (the sound was never faded or muted), and the whole idle time starts over
static void TestWakeWhileFallingAsleep()
{
    const uint32_t intos[] = { 0u, 1u, kFallAsleepMs / 2u, kFallAsleepMs - kEnterLeadMs - 1u };
    for(size_t i = 0; i < kSourceCount; i++)
    {
        const Source src = static_cast<Source>(i);
        for(const uint32_t into : intos)
        {
            Machine m;
            m.Start(1000);
            CHECK(m.Update(1000 + kFallAsleepAtMs, Source::Count, true, false)
                  == (kLedsFallAsleep | kLogFallAsleep));
            const uint32_t t = 1000 + kFallAsleepAtMs + into;
            const uint16_t a = m.Update(t, src, true, false);
            CHECK(a == (kLedsNormal | kLogWake));
            CHECK((a & (kStartFadeOut | kStartFadeIn | kDacMute | kDacUnmute | kLedsRest)) == 0);
            CHECK(m.GetState() == State::Awake);
            CHECK(m.Timer().IdleMs(t) == 0 && m.Timer().LastSource() == src);
            // Falls asleep again only after the full time from that activity
            CHECK(m.Update(t + kFallAsleepAtMs - 1, Source::Count, true, false) == kNone);
            CHECK(m.Update(t + kFallAsleepAtMs, Source::Count, true, false)
                  == (kLedsFallAsleep | kLogFallAsleep));
        }
    }
    // Auto-sleep off while falling asleep (the UI can't do it, but the machine must
    // not get stuck): awake, LEDs back
    Machine m;
    m.Start(0);
    CHECK(m.Update(kFallAsleepAtMs, Source::Count, true, false) == (kLedsFallAsleep | kLogFallAsleep));
    CHECK(m.Update(kFallAsleepAtMs + 1, Source::Count, false, false) == (kLedsNormal | kLogWake));
    CHECK(m.GetState() == State::Awake);
}

// The whole way into rest, one main-loop pass every ms, with the audio side
// reporting muted kFadeOutMs after the fade starts: rest begins by the timeout
static void TestTimelineIntoRest()
{
    Machine  m;
    uint32_t fell = 0, faded = 0, rested = 0;
    m.Start(0);
    for(uint32_t t = 1; t <= kIdleTimeoutMs + 1000 && !rested; t++)
    {
        const bool     muted = faded && t >= faded + kFadeOutMs;
        const uint16_t a     = m.Update(t, Source::Count, true, muted);
        if(a & kLedsFallAsleep)
            fell = t;
        if(a & kStartFadeOut)
            faded = t;
        if(a & kLedsRest)
            rested = t;
    }
    CHECK(fell == kFallAsleepAtMs);
    CHECK(faded == kIdleTimeoutMs - kEnterLeadMs);
    CHECK(rested != 0 && rested <= kIdleTimeoutMs);
    CHECK(m.GetState() == State::Resting);
    std::printf("  falling asleep at %u ms, fade from %u ms, rest at %u ms (timeout %u ms)\n",
                static_cast<unsigned>(fell), static_cast<unsigned>(faded),
                static_cast<unsigned>(rested), static_cast<unsigned>(kIdleTimeoutMs));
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

// Plate check (3.5): one reading of the 8 plates, plate 1 (kFlipPlate) first.
// Every plate reads 700 when it was calibrated (auto-configuration's target).
constexpr auto kActNone  = PlateCheck::Action::None;
constexpr auto kActFlip  = PlateCheck::Action::Flip;
constexpr auto kActRecal = PlateCheck::Action::Recalibrate;
struct Plates
{
    uint16_t v[kPlates];
    explicit Plates(uint16_t level = 700)
    {
        for(auto& x : v)
            x = level;
    }
    Plates& Set(size_t i, int level)
    {
        v[i] = static_cast<uint16_t>(level);
        return *this;
    }
};

static void TestPlateCheckNormalStart()
{
    PlateCheck c;
    CHECK(!c.Open() && !c.ReadingDue(1000)); // before Begin
    c.Begin(100);
    CHECK(c.Open() && !c.Started());
    CHECK(kActNone == c.Update(110, nullptr, 1)); // the chip hasn't settled: no reading
    CHECK(c.Open() && !c.Started());
    Plates p;
    CHECK(kActNone == c.Update(300, p.v, 1)); // the reference
    CHECK(c.Started() && c.Watching());
    // A few counts of noise for the whole check: no flip
    uint32_t t = 310;
    for(int i = 0; t < 100 + kPlateCheckMs; i++, t += kPlateReadEveryMs)
    {
        Plates q;
        q.Set(kFlipPlate, 700 + (i % 7) - 3).Set(3, 700 + (i % 3));
        CHECK(kActNone == c.Update(t, q.v, 1));
    }
    CHECK(c.Open());
    CHECK(kActNone == c.Update(100 + kPlateCheckMs, p.v, 1)); // time up
    CHECK(!c.Open() && !c.Flipped() && c.Started());
    CHECK(c.PeakRise() == 3);
}

static void TestPlateCheckLetGo()
{
    // Held while switching on: the chip calibrated plate 1 with the finger on, so
    // it reads like the others until the finger goes
    PlateCheck c;
    c.Begin(0);
    Plates held;
    CHECK(kActNone == c.Update(250, held.v, 7));
    for(uint32_t t = 260; t < 1750; t += 10)
        CHECK(kActNone == c.Update(t, held.v, 7));
    // Let go: plate 1 jumps 150 and stays there. The third reading flips, once.
    Plates up;
    up.Set(kFlipPlate, 850);
    CHECK(kActNone == c.Update(1750, up.v, 7));
    CHECK(kActNone == c.Update(1760, up.v, 7));
    CHECK(kActFlip == c.Update(1770, up.v, 7));
    CHECK(c.Flipped() && !c.Open() && c.FlipMs() == 1770);
    CHECK(!c.ReadingDue(2000));
    CHECK(kActNone == c.Update(1780, up.v, 7));
    CHECK(c.PeakRise() == 150 && c.PeakOthersRise() == 0);
}

static void TestPlateCheckTouchAfterStart()
{
    // A touch that starts after the reference lowers plate 1, then lets it come
    // back to where it was: playing isn't a let-go
    PlateCheck c;
    c.Begin(0);
    Plates p;
    c.Update(250, p.v, 1);
    Plates touched;
    touched.Set(kFlipPlate, 560);
    for(uint32_t t = 260; t < 2000; t += 10)
        CHECK(kActNone == c.Update(t, touched.v, 1));
    Plates back;
    back.Set(kFlipPlate, 702);
    for(uint32_t t = 2000; t < 4000; t += 10)
        CHECK(kActNone == c.Update(t, back.v, 1));
    CHECK(c.Open() && !c.Flipped());
}

static void TestPlateCheckRejects()
{
    // The whole faceplate reads higher (a cable plugged in, say): no flip
    {
        PlateCheck c;
        c.Begin(0);
        Plates p;
        c.Update(250, p.v, 1);
        Plates all(780);
        for(uint32_t t = 260; t < 1000; t += 10)
            CHECK(kActNone == c.Update(t, all.v, 1));
        CHECK(!c.Flipped());
    }
    // Up for two readings only, twice: a glitch, no flip
    {
        PlateCheck c;
        c.Begin(0);
        Plates p;
        c.Update(250, p.v, 1);
        Plates up;
        up.Set(kFlipPlate, 900);
        CHECK(kActNone == c.Update(260, up.v, 1));
        CHECK(kActNone == c.Update(270, up.v, 1));
        CHECK(kActNone == c.Update(280, p.v, 1));
        CHECK(kActNone == c.Update(290, up.v, 1));
        CHECK(kActNone == c.Update(300, up.v, 1));
        CHECK(!c.Flipped());
    }
    // One count short of kPlateLetGoRise: no flip
    {
        PlateCheck c;
        c.Begin(0);
        Plates p;
        c.Update(250, p.v, 1);
        Plates up;
        up.Set(kFlipPlate, 700 + kPlateLetGoRise - 1);
        for(uint32_t t = 260; t < 1000; t += 10)
            CHECK(kActNone == c.Update(t, up.v, 1));
        CHECK(!c.Flipped());
    }
    // Two neighbours rise with it (the hand rested on them too): still a flip,
    // most plates haven't moved
    {
        PlateCheck c;
        c.Begin(0);
        Plates p;
        c.Update(250, p.v, 1);
        Plates up;
        up.Set(kFlipPlate, 850).Set(1, 760).Set(2, 740);
        CHECK(kActNone == c.Update(260, up.v, 1));
        CHECK(kActNone == c.Update(270, up.v, 1));
        CHECK(kActFlip == c.Update(280, up.v, 1));
    }
    // The chip was set up again after the reference (a reset): the check ends
    {
        PlateCheck c;
        c.Begin(0);
        Plates p;
        c.Update(250, p.v, 1);
        Plates up;
        up.Set(kFlipPlate, 850);
        CHECK(kActNone == c.Update(260, up.v, 2));
        CHECK(!c.Open() && !c.Flipped());
    }
    // Let go after the check's time: no flip
    {
        PlateCheck c;
        c.Begin(0);
        Plates p;
        c.Update(250, p.v, 1);
        for(uint32_t t = 260; t < kPlateCheckMs; t += 10)
            CHECK(kActNone == c.Update(t, p.v, 1));
        Plates up;
        up.Set(kFlipPlate, 850);
        for(uint32_t t = kPlateCheckMs; t < kPlateCheckMs + 50; t += 10)
            CHECK(kActNone == c.Update(t, up.v, 1));
        CHECK(!c.Open() && !c.Flipped());
    }
    // No readings at all (the faceplate doesn't answer): ends with the time
    {
        PlateCheck c;
        c.Begin(5);
        for(uint32_t t = 15; t < kPlateCheckMs + 20; t += 10)
            CHECK(kActNone == c.Update(t, nullptr, 0));
        CHECK(!c.Open() && !c.Started() && !c.Flipped());
    }
}

static void TestPlateCheckTiming()
{
    PlateCheck c;
    c.Begin(0xFFFFFFF0u); // wraps with System::GetNow after 49 days
    CHECK(!c.ReadingDue(0xFFFFFFF0u + kPlateReadEveryMs - 1));
    CHECK(c.ReadingDue(0xFFFFFFF0u + kPlateReadEveryMs));
    Plates p;
    c.Update(0x100u, p.v, 1); // 272 ms after Begin, across the wrap
    CHECK(c.Watching());
    CHECK(!c.ReadingDue(0x100u + kPlateReadEveryMs - 1));
    Plates up;
    up.Set(kFlipPlate, 800);
    CHECK(kActNone == c.Update(0x10Au, up.v, 1));
    CHECK(kActNone == c.Update(0x114u, up.v, 1));
    CHECK(kActFlip == c.Update(0x11Eu, up.v, 1));
    CHECK(c.FlipMs() == 0x11Eu + 0x10u);
}

static void TestPlateCheckLightStart()
{
    // Seen on the board: a light touch when the chip calibrated (reference 700),
    // pressed harder during the beats (down to 600). Without the recalibration the
    // let-go only gets back to 720 (+20), too little to flip.
    PlateCheck c;
    c.Begin(0);
    Plates light;
    CHECK(kActNone == c.Update(250, light.v, 1));
    Plates pressed;
    pressed.Set(kFlipPlate, 600);
    for(uint32_t t = 260; t < 2000; t += 10)
        CHECK(kActNone == c.Update(t, pressed.v, 1));
    CHECK(c.Recalibrations() == 0);
    c.BeatsOver();
    CHECK(c.ReadingDue(2001)); // at once
    CHECK(kActRecal == c.Update(2001, pressed.v, 1));
    CHECK(c.PressedBy() == 100 && c.RecalMs() == 2001);
    c.Recalibrated();
    CHECK(c.Open() && c.ReadingDue(2001) && c.Recalibrations() == 1);
    // Calibrated with the finger as it is now, plate 1 reads 700 again
    Plates recal;
    CHECK(kActNone == c.Update(2090, recal.v, 1)); // the new reference
    CHECK(c.Watching());
    for(uint32_t t = 2100; t < 3400; t += 10)
        CHECK(kActNone == c.Update(t, recal.v, 1));
    // Let go: up to 840, well above the new reference
    Plates up;
    up.Set(kFlipPlate, 840);
    CHECK(kActNone == c.Update(3400, up.v, 1));
    CHECK(kActNone == c.Update(3410, up.v, 1));
    CHECK(kActFlip == c.Update(3420, up.v, 1));
    CHECK(c.Flipped() && c.FlipMs() == 3420);
    // The same let-go without the recalibration: +20 from the first reference
    PlateCheck d;
    d.Begin(0);
    d.Update(250, light.v, 1);
    for(uint32_t t = 260; t < 3400; t += 10)
        d.Update(t, pressed.v, 1);
    Plates back;
    back.Set(kFlipPlate, 720);
    for(uint32_t t = 3400; t < 4000; t += 10)
        CHECK(kActNone == d.Update(t, back.v, 1));
    CHECK(!d.Flipped());
}

static void TestPlateCheckRecalOnce()
{
    // Not pressed at the end of the beats: no recalibration, then or later. A
    // touch while playing, after the beats, is never calibrated in, so letting
    // go of it flips nothing.
    {
        PlateCheck c;
        c.Begin(0);
        Plates p;
        c.Update(250, p.v, 1);
        Plates slight;
        slight.Set(kFlipPlate, 700 - kPlatePressedBy + 1);
        c.BeatsOver();
        CHECK(kActNone == c.Update(2001, slight.v, 1));
        Plates touched;
        touched.Set(kFlipPlate, 550);
        for(uint32_t t = 2010; t < 4000; t += 10)
            CHECK(kActNone == c.Update(t, touched.v, 1));
        for(uint32_t t = 4000; t < 6000; t += 10)
            CHECK(kActNone == c.Update(t, p.v, 1));
        CHECK(c.Recalibrations() == 0 && !c.Flipped());
    }
    // Pressed: one recalibration, and none after it however hard it is pressed
    {
        PlateCheck c;
        c.Begin(0);
        Plates p;
        c.Update(250, p.v, 1);
        Plates pressed;
        pressed.Set(kFlipPlate, 700 - kPlatePressedBy);
        c.BeatsOver();
        CHECK(kActRecal == c.Update(2001, pressed.v, 1));
        c.Recalibrated();
        CHECK(kActNone == c.Update(2090, p.v, 1)); // the new reference
        Plates harder;
        harder.Set(kFlipPlate, 500);
        for(uint32_t t = 2100; t < 4000; t += 10)
            CHECK(kActNone == c.Update(t, harder.v, 1));
        CHECK(c.Recalibrations() == 1 && c.Open());
    }
    // Before the beats are over, pressing harder asks for nothing
    {
        PlateCheck c;
        c.Begin(0);
        Plates p;
        c.Update(250, p.v, 1);
        Plates pressed;
        pressed.Set(kFlipPlate, 600);
        for(uint32_t t = 260; t < 2000; t += 10)
            CHECK(kActNone == c.Update(t, pressed.v, 1));
        CHECK(c.Recalibrations() == 0);
    }
    // A finger put on during the beats and still there when they end is
    // calibrated in like one held at switch-on: its release flips (accepted:
    // nothing sounds during the beats, so it isn't playing)
    {
        PlateCheck c;
        c.Begin(0);
        Plates p;
        c.Update(250, p.v, 1);
        Plates touched;
        touched.Set(kFlipPlate, 560);
        for(uint32_t t = 1000; t < 2000; t += 10)
            CHECK(kActNone == c.Update(t, touched.v, 1));
        c.BeatsOver();
        CHECK(kActRecal == c.Update(2001, touched.v, 1));
        c.Recalibrated();
        CHECK(kActNone == c.Update(2090, p.v, 1));
        Plates up;
        up.Set(kFlipPlate, 840);
        CHECK(kActNone == c.Update(3000, up.v, 1));
        CHECK(kActNone == c.Update(3010, up.v, 1));
        CHECK(kActFlip == c.Update(3020, up.v, 1));
    }
}

static void TestPlateCheckLetGoDuringBeats()
{
    // A firm finger let go during the beats flips at once; the end of the beats
    // then changes nothing
    PlateCheck c;
    c.Begin(0);
    Plates p;
    c.Update(250, p.v, 1);
    Plates up;
    up.Set(kFlipPlate, 900);
    CHECK(kActNone == c.Update(1000, up.v, 1));
    CHECK(kActNone == c.Update(1010, up.v, 1));
    CHECK(kActFlip == c.Update(1020, up.v, 1));
    c.BeatsOver();
    CHECK(!c.ReadingDue(1030) && !c.Open() && c.Recalibrations() == 0);
}

int main()
{
    TestTimeout();
    TestFallAsleepTiming();
    TestResetPerSource();
    TestReaderTakesAllChanges();
    TestMachineCycle();
    TestWakeWhileFallingAsleep();
    TestTimelineIntoRest();
    TestSilenceRule();
    TestFade();
    TestRecords();
    TestScan();
    TestPlateCheckNormalStart();
    TestPlateCheckLetGo();
    TestPlateCheckTouchAfterStart();
    TestPlateCheckRejects();
    TestPlateCheckTiming();
    TestPlateCheckLightStart();
    TestPlateCheckRecalOnce();
    TestPlateCheckLetGoDuringBeats();
    std::printf("%s (SLEEP_TEST=%d, timeout %u ms): %d failure(s)\n", failures ? "FAILED" : "passed",
                SLEEP_TEST, static_cast<unsigned>(kIdleTimeoutMs), failures);
    return failures ? 1 : 0;
}
