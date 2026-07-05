#pragma once

#include <stdint.h>

#include "Dynamics/crossfade.h"
#include "Utility/dcblock.h"
#include "Utility/delayline.h"

namespace synthux {
namespace audrey {
/**
       @brief Stereo Comb filter / KS string.

       Derived from KarplusString in daisysp (see fx.string.cpp for license).
       Re-namespaced (and renamed, to avoid colliding with daisysp::String)
       following the same convention as infrasonic::FeedbackString.

       Both channels share the same string parameters (freq, brightness,
       damping, non-linearity), so every per-sample control-rate coefficient
       (delay time, damping filter cutoff, stretch/dispersion amounts, etc.)
       is only ever computed once and reused for L and R, instead of being
       computed twice as it would be with two independent mono instances.
       Only the parts of the algorithm that actually depend on the audio
       signal itself (delay line contents, the damping filter state, the DC
       blocker, the output crossfade) are kept separate per channel.
*/
class FxString
{
  public:
    FxString() = default;
    ~FxString() = default;

    /** Initialize the module.
        \param sample_rate Audio engine sample rate
    */
    void Init(float sample_rate);

    /** Clear the delay lines */
    void Reset();

    /** Get the next floating point stereo sample pair
        \param inL Signal to excite the left channel of the string.
        \param inR Signal to excite the right channel of the string.
    */
    void Process(const float inL, const float inR, float& outL, float& outR);

    /** Set the string frequency.
        \param freq Frequency in Hz
    */
    void SetFreq(float freq);

    /** Set the string's behavior.
        \param -1 to 0 is curved bridge, 0 to 1 is dispersion.
    */
    void SetNonLinearity(float non_linearity_amount);

    /** Set the string's overall brightness
        \param Works 0-1.
    */
    void SetBrightness(float brightness);

    /** Set the string's decay time.
        \param damping Works 0-1.
    */
    void SetDamping(float damping);


  private:
    static constexpr size_t kDelayLineSize = 1024;

    enum StringNonLinearity
    {
        NON_LINEARITY_CURVED_BRIDGE,
        NON_LINEARITY_DISPERSION
    };

    template <FxString::StringNonLinearity non_linearity>
    void ProcessInternal(const float inL, const float inR, float& outL, float& outR);

    // damping_ and brightness_ are only ever set once (at init) in this
    // engine, so everything derived purely from them (i.e. not also from
    // frequency_, which does change per-note) is precomputed here instead
    // of being recomputed on every audio sample.
    void _update_damping_coeffs();

    // Likewise for non_linearity_amount_.
    void _update_nonlinearity_coeffs();

    struct Channel;

    template <FxString::StringNonLinearity non_linearity>
    void ProcessChannel(Channel& ch,
                         const float in,
                         const float delay,
                         const float stretch_point,
                         const float stretch_correction,
                         const float ap_gain,
                         const float bridge_curving,
                         const float noise_amount,
                         const float noise_filter);

    /** Per-channel signal state: everything that depends on the actual
        audio flowing through the string, as opposed to just the shared
        control parameters. */
    struct Channel
    {
        daisysp::DelayLine<float, kDelayLineSize>     string_;
        daisysp::DelayLine<float, kDelayLineSize / 4> stretch_;

        // Manual one-pole lowpass state. The coefficients (g_/gi_) are
        // shared and computed once per sample in ProcessInternal, since
        // they only depend on the (shared) damping/brightness params.
        float damping_state_ = 0.0f;

        daisysp::DcBlock  dc_blocker_;
        daisysp::CrossFade crossfade_;

        float dispersion_noise_ = 0.0f;
        float curved_bridge_    = 0.0f;

        float out_sample_[2] = {0.0f, 0.0f};
    };

    Channel ch_[2];

    float frequency_, non_linearity_amount_, brightness_, damping_;

    float sample_rate_;

    // Cached, precomputed on SetDamping()/SetBrightness() rather than per sample.
    float cached_pow2_damping_cutoff_   = 1.0f;
    float cached_to_infinite_           = 0.0f;
    float cached_damping_compensation_  = 1.0f;
    float cached_noise_filter_          = 0.0f;

    // Cached, precomputed on SetNonLinearity() rather than per sample.
    float cached_stretch_point_  = 0.0f;
    float cached_noise_amount_   = 0.0f;
    float cached_bridge_curving_ = 0.0f;
    float cached_ap_gain_        = 0.0f;

    // Shared one-pole damping filter coefficients (computed once per sample,
    // since they still depend on frequency_ which can change every note).
    float damping_g_, damping_gi_;

    // Shared low-pitch upsampling phase (depends only on frequency_, which
    // is identical for both channels).
    float src_phase_;
};
};
};