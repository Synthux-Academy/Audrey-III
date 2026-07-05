#include <cmath>
#include <daisysp.h>
#include "fx.string.h"
#include <stdlib.h>

using namespace daisysp;
using namespace synthux::audrey;

void FxString::Init(float sample_rate)
{
    sample_rate_ = sample_rate;

    SetFreq(440.f);
    non_linearity_amount_ = .5f;
    brightness_           = .5f;
    damping_              = .5f;

    for (auto& ch : ch_)
    {
        ch.string_.Init();
        ch.stretch_.Init();
    }
    Reset();

    SetFreq(440.f);
    SetDamping(.8f);
    SetNonLinearity(.1f);
    SetBrightness(.5f);

    for (auto& ch : ch_) ch.crossfade_.Init();
}

void FxString::Reset()
{
    for (auto& ch : ch_)
    {
        ch.string_.Reset();
        ch.stretch_.Reset();
        ch.damping_state_ = 0.0f;

        ch.dc_blocker_.Init(sample_rate_);

        ch.dispersion_noise_ = 0.0f;
        ch.curved_bridge_    = 0.0f;
        ch.out_sample_[0] = ch.out_sample_[1] = 0.0f;
    }

    src_phase_ = 0.0f;
}

void FxString::Process(const float inL, const float inR, float& outL, float& outR)
{
    if (non_linearity_amount_ <= 0.0f) {
        non_linearity_amount_ *= -1;
        ProcessInternal<NON_LINEARITY_CURVED_BRIDGE>(inL, inR, outL, outR);
        non_linearity_amount_ *= -1;
    }
    else {
        ProcessInternal<NON_LINEARITY_DISPERSION>(inL, inR, outL, outR);
    }
}

void FxString::SetFreq(float freq)
{
    freq /= sample_rate_;
    frequency_ = fclamp(freq, 0.f, .25f);
}

void FxString::SetNonLinearity(float non_linearity_amount)
{
    non_linearity_amount_ = fclamp(non_linearity_amount, 0.f, 1.f);
    _update_nonlinearity_coeffs();
}
void FxString::SetBrightness(float brightness)
{
    brightness_ = fclamp(brightness, 0.f, 1.f);
    _update_damping_coeffs();
}
void FxString::SetDamping(float damping)
{
    damping_ = fclamp(damping, 0.f, 1.f);
    _update_damping_coeffs();
}

void FxString::_update_damping_coeffs()
{
    // Everything here only depends on damping_/brightness_, never on
    // frequency_, so it doesn't need to be recomputed per audio sample -
    // only when damping or brightness actually change (once, at init, in
    // this engine).
    float brightness = brightness_;

    float damping_cutoff
        = daisysp::fmin(12.0f + damping_ * damping_ * 60.0f + brightness * 24.0f, 84.0f);
    cached_pow2_damping_cutoff_ = powf(2.f, damping_cutoff * kOneTwelfth);

    float to_infinite = 0.0f;
    if (damping_ >= 0.95f) {
        to_infinite = 20.0f * (damping_ - 0.95f);
        brightness += to_infinite * (1.0f - brightness);
        damping_cutoff += to_infinite * (128.0f - damping_cutoff);
    }
    cached_to_infinite_ = to_infinite;

    float ratio = powf(2.f, damping_cutoff * kOneTwelfth);
    cached_damping_compensation_ = 1.f - 2.f * atanf(1.f / ratio) / (TWOPI_F);

    cached_noise_filter_ = 0.06f + 0.94f * brightness * brightness;
}
void FxString::_update_nonlinearity_coeffs()
{
    // Everything here only depends on non_linearity_amount_, so it's
    // precomputed on SetNonLinearity() rather than per audio sample.
    cached_stretch_point_
        = non_linearity_amount_ * (2.0f - non_linearity_amount_) * 0.225f;

    float noise_amount_sqrt = non_linearity_amount_ > 0.75f
                                  ? 4.0f * (non_linearity_amount_ - 0.75f)
                                  : 0.0f;
    cached_noise_amount_ = noise_amount_sqrt * noise_amount_sqrt * 0.1f;

    float bridge_curving_sqrt = non_linearity_amount_;
    cached_bridge_curving_ = bridge_curving_sqrt * bridge_curving_sqrt * 0.01f;

    cached_ap_gain_ = -0.618f * non_linearity_amount_
                      / (0.15f + fabsf(non_linearity_amount_));
}

template <FxString::StringNonLinearity non_linearity>
void FxString::ProcessChannel(Channel&    ch,
                             const float in,
                             const float delay,
                             const float stretch_point,
                             const float stretch_correction,
                             const float ap_gain,
                             const float bridge_curving,
                             const float noise_amount,
                             const float noise_filter)
{
    float d = delay;
    float s = 0.0f;

    if (non_linearity == NON_LINEARITY_DISPERSION) {
        float noise = rand() * kRandFrac - 0.5f;
        fonepole(ch.dispersion_noise_, noise, noise_filter);
        d *= 1.0f + ch.dispersion_noise_ * noise_amount;
    }
    else {
        d *= 1.0f - ch.curved_bridge_ * bridge_curving;
    }

    if (non_linearity == NON_LINEARITY_DISPERSION) {
        float ap_delay   = d * stretch_point;
        float main_delay = d
                            - ap_delay * (0.408f - stretch_point * 0.308f)
                                  * stretch_correction;
        if (ap_delay >= 4.0f && main_delay >= 4.0f) {
            s = ch.string_.Read(main_delay);
            s = ch.stretch_.Allpass(s, ap_delay, ap_gain);
        }
        else {
            s = ch.string_.ReadHermite(d);
        }
    }
    else {
        s = ch.string_.ReadHermite(d);
    }

    if (non_linearity == NON_LINEARITY_CURVED_BRIDGE) {
        float value      = fabsf(s) - 0.025f;
        float sign       = s > 0.0f ? 1.0f : -1.5f;
        ch.curved_bridge_ = (fabsf(value) + value) * sign;
    }

    s += in;
    s = fclamp(s, -20.f, +20.f);

    s = ch.dc_blocker_.Process(s);

    // Shared-coefficient one-pole lowpass (equivalent to
    // daisysp::OnePole::Process in FILTER_MODE_LOW_PASS), using the
    // damping_g_/damping_gi_ coefficients computed once in ProcessInternal.
    float lp          = (damping_g_ * s + ch.damping_state_) * damping_gi_;
    ch.damping_state_ = damping_g_ * (s - lp) + lp;
    s                 = lp;

    ch.string_.Write(s);

    ch.out_sample_[1] = ch.out_sample_[0];
    ch.out_sample_[0] = s;
}

template <FxString::StringNonLinearity non_linearity>
void FxString::ProcessInternal(const float inL, const float inR, float& outL, float& outR)
{
    float delay = 1.0f / frequency_;
    delay       = fclamp(delay, 4.f, kDelayLineSize - 4.0f);

    // If there is not enough delay time in the delay line, we play at the
    // lowest possible note and we upsample on the fly with a shitty linear
    // interpolator. We don't care because it's a corner case (frequency_ < 11.7Hz)
    float src_ratio = delay * frequency_;
    if (src_ratio >= 0.9999f) {
        // When we are above 11.7 Hz, we make sure that the linear interpolator
        // does not get in the way.
        src_phase_ = 1.0f;
        src_ratio  = 1.0f;
    }

    // damping_f still depends on frequency_ (which changes per note), so it
    // can't be fully precomputed - but the powf() that feeds it only
    // depends on damping_/brightness_, so that part comes from the cache.
    float damping_f = daisysp::fmin(frequency_ * cached_pow2_damping_cutoff_, 0.499f);
    if (damping_ >= 0.95f) {
        damping_f += cached_to_infinite_ * (0.4999f - damping_f);
    }

    // Shared damping-filter coefficients: computed once per sample instead
    // of once per channel (this replaces daisysp::OnePole::SetFrequency,
    // which internally calls tanf()).
    float clamped_f = damping_f < 0.497f ? damping_f : 0.497f;
    damping_g_      = tanf(PI_F * clamped_f);
    damping_gi_     = 1.f / (1.f + damping_g_);

    float stretch_correction = (160.0f / sample_rate_) * delay;
    stretch_correction       = fclamp(stretch_correction, 1.f, 2.1f);

    src_phase_ += src_ratio;
    if (src_phase_ > 1.0f) {
        src_phase_ -= 1.0f;

        float channel_delay = delay * cached_damping_compensation_;

        ProcessChannel<non_linearity>(ch_[0],
                                       inL,
                                       channel_delay,
                                       cached_stretch_point_,
                                       stretch_correction,
                                       cached_ap_gain_,
                                       cached_bridge_curving_,
                                       cached_noise_amount_,
                                       cached_noise_filter_);
        ProcessChannel<non_linearity>(ch_[1],
                                       inR,
                                       channel_delay,
                                       cached_stretch_point_,
                                       stretch_correction,
                                       cached_ap_gain_,
                                       cached_bridge_curving_,
                                       cached_noise_amount_,
                                       cached_noise_filter_);
    }

    ch_[0].crossfade_.SetPos(src_phase_);
    ch_[1].crossfade_.SetPos(src_phase_);
    outL = ch_[0].crossfade_.Process(ch_[0].out_sample_[1], ch_[0].out_sample_[0]);
    outR = ch_[1].crossfade_.Process(ch_[1].out_sample_[1], ch_[1].out_sample_[0]);
}
