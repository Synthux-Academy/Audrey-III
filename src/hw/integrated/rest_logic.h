#pragma once

// Auto-sleep (rest mode) for the integrated board: the parts with no hardware in
// them, so the host tests (tests/rest_logic_test.cpp) can check them. Spec:
// specs/auto-sleep.md. The board side is rest_mode.{h,cpp} and rest_setting.{h,cpp}.
//
// Nothing here blocks or allocates; the audio callback may use the block helpers.

#include <cstddef>
#include <cstdint>

#ifndef SLEEP_TEST
#define SLEEP_TEST 0
#endif

namespace synthux {
namespace rest {

// 20 minutes without a break in release builds: the regulation's maximum
// (EU 2023/826), never longer. SLEEP_TEST=1 (test builds only) gives 20 s.
// Falling asleep takes the last kFallAsleepMs of it: the LEDs dim into a slow
// blue breath that narrows down to the rest beat (core.ui.leds.cpp), while the
// sound side stays as it is, so any activity simply ends it. It ends where rest
// begins, so rest still begins by kIdleTimeoutMs.
#if SLEEP_TEST
constexpr uint32_t kIdleTimeoutMs = 20u * 1000u;
constexpr uint32_t kFallAsleepMs  = kIdleTimeoutMs / 2u; // from 10 s idle
#else
constexpr uint32_t kIdleTimeoutMs = 20u * 60u * 1000u;
constexpr uint32_t kFallAsleepMs  = 30u * 1000u; // from 19:30 idle
#endif
constexpr uint32_t kFallAsleepAtMs = kIdleTimeoutMs - kFallAsleepMs;

// The fade to silence starts this much before the timeout, so rest has begun by
// the time the 20 minutes are up (the fade takes kFadeOutMs)
constexpr uint32_t kFadeOutMs   = 20u;
constexpr uint32_t kFadeInMs    = 5u;
constexpr uint32_t kEnterLeadMs = kFadeOutMs + 5u;
static_assert(kEnterLeadMs < kIdleTimeoutMs, "timeout too short for the fade");
static_assert(kFallAsleepMs > kEnterLeadMs && kFallAsleepMs < kIdleTimeoutMs,
              "falling asleep must start before the fade and after the last activity");

// How far falling asleep has got, 0 at since_ms (IdleTimer::FallAsleepAt) to 1
// kFallAsleepMs later, when rest is due. From the clock, wrap-safe.
inline float FallAsleepProgress(uint32_t since_ms, uint32_t now_ms)
{
    const uint32_t t = now_ms - since_ms;
    return t >= kFallAsleepMs ? 1.f : static_cast<float>(t) / static_cast<float>(kFallAsleepMs);
}

// Output silent: the peak after echo, reverb and pump, before the Output knob,
// stays below -60 dBFS. The input gate's close level (Core::kGateCloseLevel).
constexpr float kSilenceLevel = 0.001f;
// Sound coming in: above the input gate's open level, -54 dBFS (Core::kGateOpenLevel)
constexpr float kInputWakeLevel = 0.002f;

// What broke the idle time (or started it). Each is counted by one context only:
// audio callback (Sound, Input), TIM5 tick (Midi, Sync), main loop (the rest).
enum class Source : uint8_t
{
    Start,
    Sound,
    Input,
    Touch,
    Knob,
    Tap,
    SideButton,
    Midi,
    Sync,
    Count,
};
constexpr size_t kSourceCount = static_cast<size_t>(Source::Count);

inline const char* SourceName(Source s)
{
    switch(s)
    {
        case Source::Start: return "start";
        case Source::Sound: return "sound";
        case Source::Input: return "audio input";
        case Source::Touch: return "touch";
        case Source::Knob: return "knob";
        case Source::Tap: return "tap";
        case Source::SideButton: return "side button";
        case Source::Midi: return "midi";
        case Source::Sync: return "sync in";
        default: return "?";
    }
}

// Peak of a stereo block, or of a gain-scaled one
inline float BlockPeak(const float* l, const float* r, size_t n)
{
    float peak = 0.f;
    for(size_t i = 0; i < n; i++)
    {
        const float a = l[i] < 0.f ? -l[i] : l[i];
        const float b = r[i] < 0.f ? -r[i] : r[i];
        if(a > peak)
            peak = a;
        if(b > peak)
            peak = b;
    }
    return peak;
}

// Any sample of the block at or above -60 dBFS: sound. A peak check, so it gives
// the same answer for any block length: a 2 ms window has sound exactly when one of
// its samples does, and then so does the audio block (128 samples, 2.7 ms) holding it.
inline bool IsSound(float peak)
{
    return peak >= kSilenceLevel;
}
inline bool IsInput(float peak)
{
    return peak >= kInputWakeLevel;
}

// Event counters, one per source. Each is written by a single context (see Source)
// and only read elsewhere, so a 32-bit volatile is enough: no lost update.
struct Activity
{
    volatile uint32_t count[kSourceCount] = {};

    void Note(Source s) { count[static_cast<size_t>(s)] = count[static_cast<size_t>(s)] + 1u; }
};

// Remembers the counters' last values and reports which source moved
class ActivityReader
{
  public:
    // The first source whose counter changed since the last call, or Count if none.
    // Every changed counter is taken in.
    Source Poll(const Activity& a)
    {
        Source first = Source::Count;
        for(size_t i = 0; i < kSourceCount; i++)
        {
            const uint32_t c = a.count[i];
            if(c != seen_[i])
            {
                seen_[i] = c;
                if(first == Source::Count)
                    first = static_cast<Source>(i);
            }
        }
        return first;
    }

  private:
    uint32_t seen_[kSourceCount] = {};
};

// Time since the last activity, in milliseconds, wrap-safe (System::GetNow wraps
// after 49 days)
class IdleTimer
{
  public:
    void     Reset(uint32_t now_ms, Source why) { last_ = now_ms, why_ = why; }
    uint32_t IdleMs(uint32_t now_ms) const { return now_ms - last_; }
    bool     Expired(uint32_t now_ms) const { return IdleMs(now_ms) >= kIdleTimeoutMs; }
    // Time to start falling asleep (the LEDs), kFallAsleepMs before the timeout
    bool FallAsleepDue(uint32_t now_ms) const { return IdleMs(now_ms) >= kFallAsleepAtMs; }
    // When falling asleep starts, or started, on the clock of now_ms
    uint32_t FallAsleepAt() const { return last_ + kFallAsleepAtMs; }
    // Time to start the fade, so rest has begun at kIdleTimeoutMs
    bool   EnterDue(uint32_t now_ms) const { return IdleMs(now_ms) >= kIdleTimeoutMs - kEnterLeadMs; }
    Source LastSource() const { return why_; }

  private:
    uint32_t last_ = 0;
    Source   why_  = Source::Start;
};

// The rest state, run by the main loop. The audio side reports when its fade has
// reached silence (out_muted); the machine says what the board must do.
enum class State : uint8_t
{
    Awake,
    FallingAsleep, // the LEDs dimming into the rest beat; sound side unchanged
    FadingOut,     // output fading to 0, DSP still running, LEDs as falling asleep
    Resting,       // output 0, XSMT low, DSP off, rest display
};

enum Action : uint16_t
{
    kNone           = 0,
    kStartFadeOut   = 1 << 0, // audio: fade to 0, then report muted
    kDacMute        = 1 << 1, // XSMT low
    kDacUnmute      = 1 << 2, // XSMT high (before the fade-in)
    kStartFadeIn    = 1 << 3, // audio: DSP back on, fade to 1
    kLedsRest       = 1 << 4,
    kLedsNormal     = 1 << 5,
    kLogEnter       = 1 << 6,
    kLogWake        = 1 << 7, // back to Awake, from any other state
    kLedsFallAsleep = 1 << 8, // the falling-asleep display, from Timer().FallAsleepAt()
    kLogFallAsleep  = 1 << 9,
};

class Machine
{
  public:
    void Start(uint32_t now_ms) { timer_.Reset(now_ms, Source::Start), state_ = State::Awake; }

    // Once per main-loop pass. activity: what the ActivityReader saw (Count if
    // nothing); enabled: the auto-sleep setting; out_muted: the audio side has
    // faded to silence and stopped the DSP.
    uint16_t Update(uint32_t now_ms, Source activity, bool enabled, bool out_muted)
    {
        const bool active = activity != Source::Count;
        if(active)
            timer_.Reset(now_ms, activity);

        switch(state_)
        {
            case State::Awake:
                if(!active && enabled && timer_.FallAsleepDue(now_ms))
                {
                    state_ = State::FallingAsleep;
                    return kLedsFallAsleep | kLogFallAsleep;
                }
                return kNone;
            case State::FallingAsleep:
                if(active || !enabled)
                {
                    // Nothing was faded or muted: only the LEDs go back
                    state_ = State::Awake;
                    return kLedsNormal | kLogWake;
                }
                if(timer_.EnterDue(now_ms))
                {
                    state_ = State::FadingOut;
                    return kStartFadeOut;
                }
                return kNone;
            case State::FadingOut:
                if(active || !enabled)
                {
                    // The DAC was never muted: the fade turns round, the LEDs go back
                    state_ = State::Awake;
                    return kStartFadeIn | kLedsNormal | kLogWake;
                }
                if(out_muted)
                {
                    state_ = State::Resting;
                    return kDacMute | kLedsRest | kLogEnter;
                }
                return kNone;
            case State::Resting:
                if(active || !enabled)
                {
                    state_ = State::Awake;
                    return kDacUnmute | kStartFadeIn | kLedsNormal | kLogWake;
                }
                return kNone;
        }
        return kNone;
    }

    State            GetState() const { return state_; }
    const IdleTimer& Timer() const { return timer_; }

  private:
    IdleTimer timer_;
    State     state_ = State::Awake;
};

// Output gain for the fade, per sample, owned by the audio callback
class Fade
{
  public:
    void Init(float sample_rate)
    {
        down_ = 1000.f / (kFadeOutMs * sample_rate);
        up_   = 1000.f / (kFadeInMs * sample_rate);
    }
    // One sample towards 0 (to_zero) or 1
    float Next(bool to_zero)
    {
        if(to_zero)
            gain_ = gain_ > down_ ? gain_ - down_ : 0.f;
        else
            gain_ = gain_ < 1.f - up_ ? gain_ + up_ : 1.f;
        return gain_;
    }
    float Gain() const { return gain_; }
    void  Set(float g) { gain_ = g; }

  private:
    float gain_ = 1.f;
    float down_ = 0.f;
    float up_   = 0.f;
};

// --- The stored setting -----------------------------------------------------
// One record per 32-byte flash word, appended in order in a 128 KB sector of
// bank 2 and erased only when the sector is full. The last record written
// decides; a blank sector, or a last record that can't be read (bad check, an
// unknown version, an ECC error), means auto-sleep on, as delivered.

constexpr size_t   kRecordBytes   = 32;
constexpr uint32_t kRecordMagic   = 0x4C534155u; // "UASL" in memory order: Audrey sleep
constexpr uint8_t  kRecordVersion = 1;

enum class RecordState : uint8_t
{
    Blank,   // all 0xFF: never written
    Invalid, // written, but not a record this firmware can read
    On,
    Off,
};

inline uint32_t Crc32(const uint8_t* p, size_t n)
{
    uint32_t crc = 0xFFFFFFFFu;
    for(size_t i = 0; i < n; i++)
    {
        crc ^= p[i];
        for(int b = 0; b < 8; b++)
            crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}

inline void PutU32(uint8_t* p, uint32_t v)
{
    p[0] = static_cast<uint8_t>(v), p[1] = static_cast<uint8_t>(v >> 8);
    p[2] = static_cast<uint8_t>(v >> 16), p[3] = static_cast<uint8_t>(v >> 24);
}
inline uint32_t GetU32(const uint8_t* p)
{
    return p[0] | (p[1] << 8) | (p[2] << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

// Layout: magic (4), version (1), on (1), ~on (1), zeros (21), CRC-32 of bytes 0-27 (4)
inline void EncodeRecord(bool on, uint8_t out[kRecordBytes])
{
    for(size_t i = 0; i < kRecordBytes; i++)
        out[i] = 0;
    PutU32(out, kRecordMagic);
    out[4] = kRecordVersion;
    out[5] = on ? 1 : 0;
    out[6] = static_cast<uint8_t>(~out[5]);
    PutU32(out + 28, Crc32(out, 28));
}

inline RecordState DecodeRecord(const uint8_t in[kRecordBytes])
{
    bool blank = true;
    for(size_t i = 0; i < kRecordBytes; i++)
        blank = blank && in[i] == 0xFF;
    if(blank)
        return RecordState::Blank;
    if(GetU32(in) != kRecordMagic || in[4] != kRecordVersion
       || GetU32(in + 28) != Crc32(in, 28) || in[6] != static_cast<uint8_t>(~in[5])
       || in[5] > 1)
        return RecordState::Invalid;
    return in[5] ? RecordState::On : RecordState::Off;
}

// Records fill the sector from the start, so the first blank one ends the list
struct ScanResult
{
    bool   on;         // the setting to use
    size_t next_free;  // index of the first blank record, or count when full
    size_t used;       // records before it
};

// read(index, out) fills out with record index; it returns false when the word
// couldn't be read (ECC error), which counts as an invalid record
template <typename ReadFn>
ScanResult ScanRecords(size_t count, ReadFn read)
{
    ScanResult  r { true, count, 0 };
    RecordState last = RecordState::Blank;
    for(size_t i = 0; i < count; i++)
    {
        uint8_t     buf[kRecordBytes];
        RecordState s = read(i, buf) ? DecodeRecord(buf) : RecordState::Invalid;
        if(s == RecordState::Blank)
        {
            r.next_free = i;
            break;
        }
        last = s;
        r.used++;
    }
    r.on = last != RecordState::Off; // blank or unreadable: on
    return r;
}

// --- Plate 1 held while switching on, then let go: flips the setting (3.5) ---
//
// The MPR121 calibrates every plate as it starts, so a finger already on plate 1
// at power-on reads as no touch at all. Letting go then raises that plate's
// reading (its filtered electrode data, 0-1023) well above where it was when the
// check began, and it stays up: the reading doesn't follow the chip's baseline.
// An untouched plate stays where it was (board 1 and a production board, 18 Nov
// 2026: 0 counts of change over 10 s), and a touch that starts after the check
// began lowers the reading, then brings it back. So the first reading is the
// reference, and a flip is plate 1 risen by kPlateLetGoRise or more for
// kPlateLetGoReadings readings in a row, while the median of the other plates has
// risen by less than kPlateOthersMaxRise (most of them haven't moved: a shift of
// the whole faceplate isn't a let-go), within kPlateCheckMs of Begin.
//
// What it rises by is how much finger the chip saw when it calibrated. On the
// board a finger that only touched lightly at switch-on and then pressed harder
// rose just 20-25 counts when let go (2 of 6 tries); a firm one 120-220. So once
// the start-up beats are over (BeatsOver), a plate 1 pressed kPlatePressedBy or
// more below its reference asks for the chip to be calibrated again, as the
// finger is now, and the next reading becomes the new reference. That happens
// once, before the audio starts, so a press made after the beats (playing) never
// gets calibrated in and its release can't flip anything.
constexpr size_t   kPlates             = 8; // Hardware::kNumPads
constexpr size_t   kFlipPlate          = 0; // plate 1 (pad 0), the right-most
constexpr uint32_t kPlateCheckMs       = 10u * 1000u;
constexpr uint32_t kPlateReadEveryMs   = 10u;
constexpr int32_t  kPlateLetGoRise     = 60;
constexpr int32_t  kPlateOthersMaxRise = kPlateLetGoRise / 2;
constexpr uint8_t  kPlateLetGoReadings = 3;
constexpr int32_t  kPlatePressedBy     = 12; // as Hardware::kPadTouchThreshold

class PlateCheck
{
  public:
    enum class Action : uint8_t
    {
        None,
        Recalibrate, // calibrate the chip again now, then call Recalibrated()
        Flip,        // once: flip the setting
    };

    // At start-up, before the chip has settled: the check ends kPlateCheckMs later
    void Begin(uint32_t now_ms)
    {
        state_         = State::Waiting;
        started_       = false;
        beats_over_    = false;
        recal_checked_ = false;
        due_now_       = false;
        recals_        = 0;
        begin_ms_      = now_ms;
        last_ms_       = now_ms;
        run_           = 0;
        rise_          = 0;
        others_        = 0;
        peak_rise_     = 0;
        peak_others_   = 0;
        pressed_by_    = 0;
        recal_ms_      = 0;
        flip_ms_       = 0;
    }

    // Still to be fed readings (waiting for a reference, or watching)
    bool Open() const { return state_ == State::Waiting || state_ == State::Watching; }
    // Open, and kPlateReadEveryMs since the last Update (or asked for at once)
    bool ReadingDue(uint32_t now_ms) const
    {
        return Open() && (due_now_ || now_ms - last_ms_ >= kPlateReadEveryMs);
    }

    // The start-up beats are over: the next Update, due at once, may ask for the
    // one recalibration (see above)
    void BeatsOver()
    {
        beats_over_ = true;
        due_now_    = true;
    }

    // The chip was calibrated again, as asked: the next reading, due at once, is
    // the new reference for every plate
    void Recalibrated()
    {
        state_   = State::Waiting;
        run_     = 0;
        due_now_ = true;
        recals_++;
    }

    // One reading of every plate, or nullptr when none could be had (the chip not
    // set up or not settled yet, or a failed read). setup_stamp changes whenever
    // the chip is set up again (after a reset, e.g. a static shock): its
    // calibration changed, so later readings don't compare and the check ends.
    Action Update(uint32_t now_ms, const uint16_t* levels, uint32_t setup_stamp)
    {
        if(!Open())
            return Action::None;
        last_ms_ = now_ms;
        due_now_ = false;
        if(now_ms - begin_ms_ >= kPlateCheckMs
           || (state_ == State::Watching && setup_stamp != stamp_))
        {
            state_ = State::Done;
            return Action::None;
        }
        if(levels == nullptr)
            return Action::None;
        if(state_ == State::Waiting)
        {
            for(size_t i = 0; i < kPlates; i++)
                start_[i] = levels[i];
            stamp_   = setup_stamp;
            started_ = true;
            state_   = State::Watching;
            return Action::None;
        }
        int32_t others[kPlates - 1];
        size_t  n = 0;
        for(size_t i = 0; i < kPlates; i++)
            if(i != kFlipPlate)
                others[n++] = RiseOf(levels, i);
        rise_        = RiseOf(levels, kFlipPlate);
        others_      = Median(others);
        peak_rise_   = rise_ > peak_rise_ ? rise_ : peak_rise_;
        peak_others_ = others_ > peak_others_ ? others_ : peak_others_;
        const bool let_go = rise_ >= kPlateLetGoRise && others_ < kPlateOthersMaxRise;
        run_              = let_go ? run_ + 1 : 0;
        if(run_ >= kPlateLetGoReadings)
        {
            state_   = State::Flipped;
            flip_ms_ = now_ms - begin_ms_;
            return Action::Flip;
        }
        if(beats_over_ && !recal_checked_)
        {
            recal_checked_ = true;
            if(rise_ <= -kPlatePressedBy)
            {
                pressed_by_ = -rise_;
                recal_ms_   = now_ms - begin_ms_;
                return Action::Recalibrate;
            }
        }
        return Action::None;
    }

    // For the log
    bool     Started() const { return started_; } // a reference was taken
    bool     Watching() const { return state_ == State::Watching; }
    bool     Flipped() const { return state_ == State::Flipped; }
    uint32_t BeganAt() const { return begin_ms_; }
    uint32_t FlipMs() const { return flip_ms_; }
    uint8_t  Recalibrations() const { return recals_; }
    int32_t  PressedBy() const { return pressed_by_; } // when the recalibration was asked
    uint32_t RecalMs() const { return recal_ms_; }
    int32_t  Rise() const { return rise_; }          // plate 1, last reading
    int32_t  OthersRise() const { return others_; }  // the others' median, last reading
    int32_t  PeakRise() const { return peak_rise_; } // highest so far
    int32_t  PeakOthersRise() const { return peak_others_; }
    uint16_t StartLevel(size_t i) const { return i < kPlates ? start_[i] : 0; }

  private:
    enum class State : uint8_t
    {
        Idle,     // before Begin
        Waiting,  // for a reference
        Watching, // for the let-go
        Flipped,
        Done,     // time up, or the chip was set up again
    };

    int32_t RiseOf(const uint16_t* levels, size_t i) const
    {
        return static_cast<int32_t>(levels[i]) - static_cast<int32_t>(start_[i]);
    }
    // Sorts v in place
    static int32_t Median(int32_t (&v)[kPlates - 1])
    {
        for(size_t i = 1; i < kPlates - 1; i++)
            for(size_t j = i; j > 0 && v[j - 1] > v[j]; j--)
            {
                const int32_t t = v[j];
                v[j]            = v[j - 1];
                v[j - 1]        = t;
            }
        return v[(kPlates - 1) / 2];
    }

    State    state_         = State::Idle;
    bool     started_       = false;
    bool     beats_over_    = false;
    bool     recal_checked_ = false;
    bool     due_now_       = false;
    uint8_t  recals_        = 0;
    uint32_t begin_ms_      = 0;
    uint32_t last_ms_       = 0;
    uint32_t stamp_         = 0;
    uint32_t recal_ms_      = 0;
    uint32_t flip_ms_       = 0;
    uint16_t start_[kPlates] {};
    uint8_t  run_         = 0;
    int32_t  rise_        = 0;
    int32_t  others_      = 0;
    int32_t  peak_rise_   = 0;
    int32_t  peak_others_ = 0;
    int32_t  pressed_by_  = 0;
};

} // namespace rest
} // namespace synthux
