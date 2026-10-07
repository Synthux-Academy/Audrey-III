#pragma once

#include <array>
#include <cstdint>
#include "color.h"
#include "led.ring.h"

namespace synthux {
namespace audrey {

// Hardware port of fire-ring.html (the browser prototype in the project root).
// Kept as its own standalone class - separate from CoreUI's shipped
// cluster/glow fire effect in core.ui.leds.cpp - so this can keep changing
// during hardware tuning without touching that effect. Every constant here
// has a same-named counterpart in fire-ring.html's script, so tweaks can be
// ported directly between the two.
class FireRingSim {
public:
    FireRingSim();

    // dt_s: seconds elapsed since the last call. The two drivers are split
    // the way the sound is:
    //   level (0..1)     - how loud it is; sets how much fire there is
    //                      (cluster count, spawn rate, baseline glow, width).
    //   harshness (0..1) - how much overtone content it has. Combined with
    //                      level into a "violence" product driving how hot
    //                      and fast it burns (peak heat into white, cycle
    //                      speed, drift, jitter, pacing) - so white and
    //                      frantic motion need loud AND distorted together.
    // A quiet clean swell stays small and red, a quiet buzzing tail stays
    // red, a loud clean one fills the ring with orange, and only a loud
    // distorted scream goes white and frantic.
    void update(float dt_s, float level, float harshness);

    // Renders the current per-LED heat field onto `ring` via set_pixel().
    // Caller owns the frame boundaries (ring.clear() before, ring.apply()
    // after). Both filter inputs are "how engaged", 0..1, not raw pot values:
    //   lpf - smothers the top of the fire, scaling heat down so white falls
    //         back through orange to red; the motion underneath is untouched.
    //   hpf - pushes the whole fire toward pink/purple, red included.
    void render(LEDRing& ring, float hpf, float lpf) const;

    // The ring's overall colour: the average of what render() draws with the same inputs
    infrasonic::Color mean_color(float hpf, float lpf) const;

private:
    static constexpr uint8_t kNumLeds     = 32;
    // Ceiling on simultaneous clusters. With max-combining (see update()), a
    // ring near full coverage looks static even while clusters underneath
    // are actively dying and spawning - a death just gets instantly
    // backfilled by an overlapping neighbor at similar height. At this
    // ceiling and the sigma ceiling in _params_for, expected coverage stays
    // under ~70%, leaving real gaps for turnover to read in.
    static constexpr uint8_t kMaxClusters = 7;

    struct Cluster {
        bool  active;
        float center;     // LED index, 0..kNumLeds (wraps)
        float drift_vel;  // LED indices per second
        float age;        // seconds since spawn
        float life;       // seconds; cluster deactivates when age >= life
        float peak;       // peak heat contribution at env == 1
        float env;         // 0..1 rise/fall envelope over the cluster's life
    };

    struct Params {
        uint8_t max_clusters;
        float   life_s;
        float   life_spread;  // +/- fraction randomizing each cluster's life
        float   peak;
        float   baseline;
        float   baseline_amp;
        float   drift;
        float   jitter;
        float   spawn_s;
        float   sigma;
    };

    static Params _params_for(float level, float violence);
    static infrasonic::Color _palette_color(float heat);
    // One LED's colour for its heat, after the filter treatment (see render())
    infrasonic::Color _led_color(uint8_t i, float hpf, float lpf) const;
    void _spawn_cluster(const Params& p);

    std::array<Cluster, kMaxClusters> _clusters;
    std::array<float, kNumLeds> _heat;
    float _spawn_timer;
    float _t_seconds;
};

};
};
