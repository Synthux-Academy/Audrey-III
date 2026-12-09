#include "engine.h"
#include <cmath>
#include "infrasonic.utils.h"
#include "expose.h"

using namespace infrasonic;
using namespace infrasonic::FeedbackSynth;
using namespace daisysp;

void Engine::init(const float sample_rate, const float callback_rate, const Buffers& buffers)
{
  smooth_note_.init(callback_rate, kPitchSmoothSec);
  smooth_note_.reset(pitch_);
  smooth_tune_.init(callback_rate, kParamSmoothSec);
  smooth_tune_.reset(tune_);
  smooth_fb_gain_.init(callback_rate, kFeedbackSmoothSec);
  smooth_body_.init(callback_rate, kBodyFreeSmoothSec);
  smooth_body_.reset(fb_delay_samp_);
  smooth_body_periods_.init(callback_rate, kBodySmoothSec);
  smooth_body_periods_.reset(kBodyPeriods[body_periods_index_]);
  smooth_body_tracking_.init(callback_rate, kBodySmoothSec);
  smooth_body_tracking_.reset(body_tracking_ ? 1.f : 0.f); // no glide in at power-up
  smooth_decay_.init(callback_rate, kParamSmoothSec);
  smooth_decay_.reset(decay_);
  in_follower_.init(sample_rate, kInFollowAttackSec, kInFollowDecaySec);
  loop_level_ms_.init(sample_rate, kLoopLevelSec, false);
  smooth_loop_gain_.init(sample_rate, kLoopGainSmoothSec);
  smooth_in_stage_.init(sample_rate, kLoopGainSmoothSec);

  sample_rate_ = sample_rate;
  callback_rate_ = callback_rate;
  set_glide_sec(0.f);

  // Fast attack so the gate opens instantly; decay starts at its minimum and
  // is stretched up to 1.5s via set_on_decay_norm.
  _fb_env.init(sample_rate, kAttackSec);

  noise_.Init();
  noise_.SetAmp(dbfs2lin(-90.0f));

  for (unsigned int i = 0; i < 2; i++) {

    strings_[i].Init(sample_rate);
    strings_[i].SetBrightness(0.98f);
    strings_[i].SetFreq(mtof(40.0f));
    strings_[i].SetDamping(0.4f);

    fb_delayline_[i].Init(buffers.feedback[i]);

    overdrive_[i].Init();
    overdrive_[i].SetDrive(0.4);
  }

  // Fails only if the reverb's lines outgrow kReverbScBufSamples
  if (verb_.Init(sample_rate, buffers.reverb) != 0) asm("bkpt 255");
  verb_.SetFeedback(0.85f);
  verb_.SetLpFreq(12000.0f);

  fb_lpf_.Init(sample_rate);
  fb_lpf_.SetQ(0.9f);
  fb_lpf_.SetCutoff(kLPHighest);

  fb_hpf_.Init(sample_rate);
  fb_hpf_.SetQ(0.9f);
  fb_hpf_.SetCutoff(kHPLowest);

  set_reverb_send_norm(verb_mix_);
}

void Engine::set_gate_open(const bool on)
{
  gate_ = on;
  if (on) quick_release_ = false;
}
void Engine::release_quickly()
{
  gate_ = false;
  quick_release_ = true;
}

void Engine::set_decay_sec(const float sec)
{
  decay_sec_ = sec;
  _apply_decay();
}
void Engine::_apply_decay()
{
  decay_ = std::min(decay_sec_ / std::max(.25f, fb_norm_), kMaxDecaySec);
}

void Engine::set_release_curve_norm(const float norm)
{
  _fb_env.set_release_curve(norm);
}

void Engine::set_glide_sec(const float sec)
{
  smooth_note_.set_time(sec > 0.f ? sec : kPitchSmoothSec);
  smooth_fb_gain_.set_time(sec > 0.f ? sec : kFeedbackSmoothSec);
  smooth_body_.set_time(sec > 0.f ? sec : kBodyFreeSmoothSec);
  smooth_body_periods_.set_time(sec > 0.f ? sec : kBodySmoothSec);
}
void Engine::set_pitch_key(const float key)
{
  pitch_ = key;
}
void Engine::set_tune_norm(const float norm)
{
  tune_ = fmap(norm, -kTuneRangeSemi, kTuneRangeSemi);
}
void Engine::set_stereo_bias(const bool bias)
{
  stereo_bias_ = bias;
}
void Engine::set_feedback_norm(const float norm)
{
  float gain_db = fmap(norm, kFeedbackMinDb, kFeedbackMaxDb);
  fb_gain_tg_ = dbfs2lin(gain_db);
  fb_norm_ = norm;
  _apply_decay();
}
void Engine::set_body_norm(const float norm) 
{
  auto delay_s = daisysp::fmap(norm, 0.001f, 0.1f, daisysp::Mapping::EXP);
  fb_delay_samp_target_ =
      DSY_CLAMP(delay_s * sample_rate_, 1.0f,
                static_cast<float>(kMaxFeedbackDelaySamp - 1));

  // The tracked body's ratio: the knob's zone, kept until the knob is clearly past its edge
  const auto zones = static_cast<float>(kBodyPeriods.size());
  if (norm < body_periods_index_ / zones - kBodyPeriodsHysteresis ||
      norm > (body_periods_index_ + 1) / zones + kBodyPeriodsHysteresis) {
    body_periods_index_ = std::min(kBodyPeriods.size() - 1, static_cast<size_t>(std::max(norm, 0.f) * zones));
  }
}
void Engine::set_lpf_norm(const float norm)
{
  lpf_norm_ = norm;
  _apply_lpf();
}
void Engine::set_hpf_norm(const float norm)
{
  hpf_norm_ = norm;
  _apply_hpf();
}
void Engine::_apply_lpf()
{
  auto hz = fmap(lpf_norm_, kLPLowest, kLPHighest, Mapping::LOG);
  fb_lpf_.SetCutoffStereo(hz, hz);
}
void Engine::_apply_hpf()
{
  auto hz = fmap(hpf_norm_, kHPLowest, kHPHighest, Mapping::LOG);
  fb_hpf_.SetCutoffStereo(hz, hz);
}
void Engine::set_reverb_send_norm(const float norm)
{
  verb_mix_ = fclamp(norm, 0.f, kMaxVerbMix);
  out_gain_ = dbfs2lin(kMaxOutTrimDb * (1.f - verb_mix_ / kMaxVerbMix) + kMinOutTrimDb);
}
void Engine::set_reverb_feedback(const float feedback)
{
  verb_.SetFeedback(feedback);
}
void Engine::apply_params()
{
  // The note glides (ease-in, glide time); the tune knob and the pitch bend follow
  // quickly on their own path
  auto note = smooth_note_.process(pitch_) + smooth_tune_.process(tune_ + bend_);
  auto freq = mtof(std::clamp(note, static_cast<float>(kMinPitch), static_cast<float>(kMaxPitch)));
  strings_[0].SetFreq(freq);
  strings_[1].SetFreq(freq);

  // Free body: the knob's time. Tracked body: a share of the string's period, from
  // the gliding pitch so it stays locked through note glides; the ratio glides like
  // the free body does. Switching between them glides from one to the other.
  const auto free_samp = smooth_body_.process(fb_delay_samp_target_);
  const auto tracked_samp = smooth_body_periods_.process(kBodyPeriods[body_periods_index_]) * sample_rate_ / freq
                            - kBodyLoopLatencySamp;
  const auto tracking = smooth_body_tracking_.process(body_tracking_ ? 1.f : 0.f);
  fb_delay_samp_ = std::clamp(free_samp + (tracked_samp - free_samp) * tracking,
                              1.f, static_cast<float>(kMaxFeedbackDelaySamp - 1));

  fb_gain_ = smooth_fb_gain_.process(fb_gain_tg_);
  // The input / resonator crossfade (resonator in fully from 0.25 feedback up)
  // follows the gain in use, not its target: set from the target it stepped
  // while the gain glided, a click on every pad change below 0.25
  const auto fb_norm_in_use = (lin2dbfs(std::max(fb_gain_, 1e-6f)) - kFeedbackMinDb) / (kFeedbackMaxDb - kFeedbackMinDb);
  in_stage_tg_ = std::clamp(4.f * fb_norm_in_use, 0.f, 1.f);
  auto decay = smooth_decay_.process(decay_);
  _fb_env.set_release_sec(quick_release_ ? kQuickReleaseSec : decay);
}
void Engine::process(const float inL, const float inR, float &outL, float &outR)
{
  // A gate off starts the release as far in as the loop is short of full level:
  // a note that hadn't built up yet fades quicker. The square root lifts low levels,
  // so a quiet loop still gets most of its release
  const auto loop_rms = std::sqrt(loop_level_ms_.process(post_distortion_ * post_distortion_));
  const auto loop_level = std::sqrt(std::min(loop_rms / kLoopLevelFullRms, 1.f));
  auto env = _fb_env.process(gate_, 1.f - loop_level);

  // --- Process Samples ---

  float srcL, srcR, sampL, sampR, verbL, verbR;
  const float noise_samp = noise_.Process();

  // ---> Feedback Loop

  // Get noise + feedback output
  // stereo_bias_ picks which channel reads the shorter (offset) delay tap
  if (stereo_bias_) {
    srcL = fb_delayline_[0].Read(daisysp::fmax(1.0f, fb_delay_samp_ - 4.f)) +
          noise_samp + inL;
    srcR = fb_delayline_[1].Read(fb_delay_samp_) + noise_samp + inR;
  } 
  else {
    srcL = fb_delayline_[0].Read(fb_delay_samp_) + noise_samp + inL;
    srcR = fb_delayline_[1].Read(daisysp::fmax(1.0f, fb_delay_samp_ - 4.f)) +
          noise_samp + inR;
  }

  // Process through KS resonator
  auto resoL = strings_[0].Process(srcL * env);
  auto resoR = strings_[1].Process(srcR * env); 

  _in_mix.SetStage(smooth_in_stage_.process(in_stage_tg_));
  _in_mix.Process(inL, inR, resoL, resoR, sampL, sampR);

  // Distort + Clip
  sampL = overdrive_[0].Process(sampL);
  sampR = overdrive_[1].Process(sampR);

  post_distortion_ = 0.5f * (sampL + sampR);

// Filter in feedback loop
  fb_lpf_.ProcessStereo(sampL, sampR);
  fb_hpf_.ProcessStereo(sampL, sampR);

  // ---> Feedback reverb

  verb_.Process(sampL, sampR, &verbL, &verbR);
  // The reverb's resonances peak far above its RMS on a held tone; soft-clip
  // the wet so they don't run the voice (and the bus) hot
  verbL = kVerbClip * daisysp::SoftClip(verbL / kVerbClip);
  verbR = kVerbClip * daisysp::SoftClip(verbR / kVerbClip);
  sampL -= (sampL - verbL) * verb_mix_;
  sampR -= (sampR - verbR) * verb_mix_;

  // ---> Resonator feedback

  // Write back into delay with attenuation, ducked by the input level if on:
  // the loop closes from input level 0.25 up
  const auto in_level = in_follower_.process(std::max(std::abs(inL), std::abs(inR)));
  const auto duck = input_ducking_ ? std::min(4.f * in_level, 1.f) : 0.f;
  const auto fb_gain = smooth_loop_gain_.process(fb_gain_ * (1.f - duck));
  fb_delayline_[0].Write(sampL * fb_gain);
  fb_delayline_[1].Write(sampR * fb_gain);

  // ---> Output, trimmed after the loop's write so the trim doesn't reach the loop
  outL = sampL * out_gain_;
  outR = sampR * out_gain_;
}
