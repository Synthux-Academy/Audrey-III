// SynClock host-side test harness. Simulates a timer and an external clock on
// a virtual timeline, counts the tick callbacks and prints the tracked tempo.
//
// Run by tests/run.sh, which diffs the output against synclock.expected. By hand:
//   c++ -std=c++17 -Wall -Wextra -fsanitize=undefined,address -I../src/core \
//       synclock.test.cpp ../src/core/synclock.cpp -o synclock && ./synclock
//
// Every line prints what it got and what it expects; see the handover README §6 (synclock.expected).

#include "synclock.h"

#include <cmath>
#include <cstdio>

using namespace bleeptools;

namespace {

struct Counter {
    long ticks = 0;
    long aligned = 0;
};

void on_tick(void* context, bool aligned) {
    auto* counter = static_cast<Counter*>(context);
    ++counter->ticks;
    if (aligned) ++counter->aligned;
}

// An external clock of 24 PPQN into 96 PPQN, on a 1 ms timer (µs units).
SynClock make_external_us(Counter& counter) {
    SynClock clock;
    clock.init(1000, 96);
    clock.set_ppqn_in(24);
    clock.set_external_clock(true);
    clock.set_on_tick(on_tick, &counter);
    clock.run();
    return clock;
}

// 1. Steady 120 BPM clock: 4 ticks per pulse, tempo tracked.
void steady() {
    Counter k;
    SynClock c = make_external_us(k);
    long t = 0, next = 3000;
    int pulses = 0;
    for (; pulses < 240; t += 1000) {
        if (t >= next) { c.tick(true); ++pulses; next += 20833; }
        c.tick(false);
    }
    std::printf("1 steady 120 BPM: %ld ticks (expect %d), tempo %.2f (expect ~120)\n",
                k.ticks, (pulses - 1) * 4 + 1, c.tempo());
}

// 2. 30 s without pulses, then 120 BPM again: no overflow, tempo recovers.
void dropout() {
    Counter k;
    SynClock c = make_external_us(k);
    long t = 0, next = 0;
    for (int i = 0; i < 100;) {
        if (t >= next) { c.tick(true); next += 20833; ++i; }
        c.tick(false);
        t += 1000;
    }
    for (long n = 0; n < 30000; ++n) { c.tick(false); t += 1000; }
    next = t;
    std::printf("2 dropout 30 s, tempo after resume (expect ~119..120 from pulse 2):");
    for (int i = 0; i < 48;) {
        if (t >= next) {
            c.tick(true);
            next += 20833;
            ++i;
            if (i == 1 || i == 2 || i == 3 || i == 48) std::printf(" pulse %d %.1f;", i, c.tempo());
        }
        c.tick(false);
        t += 1000;
    }
    std::printf("\n");
}

// 3. Switching to the internal clock while holding must not freeze it.
void external_to_internal() {
    Counter k;
    SynClock c = make_external_us(k);
    c.set_tempo(120);
    c.tick(true);
    for (int n = 0; n < 100; ++n) c.tick(false); // no more pulses: holds
    const long before = k.ticks;
    c.set_external_clock(false);
    for (int n = 0; n < 2000; ++n) c.tick(false); // 2 s at 120 BPM
    std::printf("3 external -> internal while holding: %ld ticks in 2 s (expect 384)\n", k.ticks - before);
}

// 4. ticks_per_clock follows ppqn_in from init() on (default ppqn_in 4).
void defaults() {
    Counter k;
    SynClock c;
    c.init(1000, 96);
    c.set_on_tick(on_tick, &k);
    c.set_external_clock(true);
    c.run();
    long t = 0, next = 0;
    for (int i = 0; i < 9;) {
        if (t >= next) { c.tick(true); next += 125000; ++i; }
        c.tick(false);
        t += 1000;
    }
    std::printf("4 default ppqn_in %u: %ld ticks after 9 pulses (expect 193)\n", c.ppqn_in(), k.ticks);
}

// 5. Internal clock, called once per audio sample in 1/16-sample units.
void internal_per_sample() {
    Counter k;
    SynClock c;
    c.init(16, 96, 16 * 44100);
    c.set_on_tick(on_tick, &k);
    c.set_tempo(127.f);
    c.run();
    for (long n = 0; n < 44100L * 60; ++n) c.tick(false);
    std::printf("5 internal 127 BPM for 60 s: %ld ticks (expect %d, incl. the downbeat)\n", k.ticks, 127 * 96 + 1);
}

// 6. set_tempo() while external must not disturb the sync.
void tempo_while_external() {
    Counter k;
    SynClock c = make_external_us(k);
    long t = 0, next = 0;
    int pulses = 0;
    for (; pulses < 200; t += 1000) {
        if (t >= next) { c.tick(true); next += 20833; ++pulses; }
        if (t % 7000 == 0) c.set_tempo(80.f + static_cast<float>((t / 7000) % 50));
        c.tick(false);
    }
    std::printf("6 set_tempo while external: %ld ticks (expect %d), tempo %.1f (expect ~120)\n",
                k.ticks, (pulses - 1) * 4 + 1, c.tempo());
}

// 7. stop() while waiting for the first pulse cancels the start.
void stop_while_waiting() {
    Counter k;
    SynClock c = make_external_us(k);
    c.stop();
    c.tick(true);
    c.tick(false);
    std::printf("7 stop while waiting, then a pulse: %ld ticks (expect 0)\n", k.ticks);
}

// 8. A pulse arriving twice right after the downbeat (a burst): the tempo
//    must be right from the next pulse on (it used to lock at 1000 BPM).
void burst() {
    Counter k;
    SynClock c;
    c.init(16, 96, 16 * 48000);
    c.set_ppqn_in(24);
    c.set_external_clock(true);
    c.set_on_tick(on_tick, &k);
    c.run();
    const double period = 48000.0 * 60 / 120 / 24;
    double next = 100;
    int pulses = 0;
    bool doubled = false;
    std::printf("8 doubled first pulse, tempo per beat (expect 120):");
    for (long n = 0; pulses < 24 * 4; ++n) {
        if (n >= next) {
            c.tick(true);
            if (!doubled) { doubled = true; next = n + 2; continue; }
            ++pulses;
            next += period;
            if (pulses % 24 == 0) std::printf(" %.1f", c.tempo());
        }
        c.tick(false);
    }
    std::printf("\n");
}

// 9. Pulses jittered to 512-sample blocks (no timestamps): smoothing must
//    absorb it without snapping (stays near 120).
void block_jitter() {
    Counter k;
    SynClock c;
    c.init(16, 96, 16 * 44100);
    c.set_ppqn_in(24);
    c.set_external_clock(true);
    c.set_on_tick(on_tick, &k);
    c.run();
    const double period = 44100.0 * 60 / 120 / 24;
    double next = 100;
    long pulses = 0;
    float lowest = 1e9f, highest = 0.f;
    for (long n = 0; n < 44100L * 30; ++n) {
        if (n % 512 == 0) {
            while (next < n) {
                c.tick(true);
                next += period;
                if (++pulses > 48) {
                    lowest = std::fmin(lowest, c.tempo());
                    highest = std::fmax(highest, c.tempo());
                }
            }
        }
        c.tick(false);
    }
    std::printf("9 block-jittered pulses: tempo %.1f..%.1f (expect about 118..129)\n", lowest, highest);
}

// 10. A tempo jump 120 -> 240 BPM is followed within a few beats.
void tempo_jump() {
    Counter k;
    SynClock c;
    c.init(16, 96, 16 * 48000);
    c.set_ppqn_in(24);
    c.set_external_clock(true);
    c.set_on_tick(on_tick, &k);
    c.run();
    double period = 48000.0 * 60 / 120 / 24, next = 100;
    int pulses = 0;
    std::printf("10 jump 120 -> 240 at beat 6, tempo per beat (expect 120 x6, then up to ~240 in ~4 beats):");
    for (long n = 0; pulses < 24 * 12; ++n) {
        if (n >= next) {
            c.tick(true);
            ++pulses;
            if (pulses == 24 * 6) period /= 2;
            next += period;
            if (pulses % 24 == 0) std::printf(" %.0f", c.tempo());
        }
        c.tick(false);
    }
    std::printf("\n");
}

} // namespace

int main() {
    steady();
    dropout();
    external_to_internal();
    defaults();
    internal_per_sample();
    tempo_while_external();
    stop_while_waiting();
    burst();
    block_jitter();
    tempo_jump();
}
