#include "engine.h"
#include <cmath>
#include "hw/sdram_alloc.h"
#include "infrasonic.utils.h"
#include "expose.h"

using namespace infrasonic;
using namespace infrasonic::FeedbackSynth;
using namespace daisysp;

void Engine::init(const float sample_rate, const float callback_rate)
{
  smooth_freq_.init(callback_rate, kPitchSmoothSec);
  smooth_fb_gain_.init(callback_rate, kFeedbackSmoothSec);
  smooth_decay_.init(callback_rate, kParamSmoothSec);
  smooth_decay_.reset(decay_);

  verb_ = VerbPtr(SDRAM::allocate<synthux::ReverbSc>());

  fb_delayline_[0] = FbDelayLinePtr(SDRAM::allocate<FbDelayLine>());
  fb_delayline_[1] = FbDelayLinePtr(SDRAM::allocate<FbDelayLine>());

  sample_rate_ = sample_rate;
  steal_kof_ = 1.f / (kStealFadeSec * sample_rate);
  callback_rate_ = callback_rate;
  set_body_smooth_sec(kBodySmoothSec);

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

    fb_delayline_[i]->Init();

    overdrive_[i].Init();
    overdrive_[i].SetDrive(0.4);
  }

  verb_->Init(sample_rate);
  verb_->SetFeedback(0.85f);
  verb_->SetLpFreq(12000.0f);

  fb_lpf_.Init(sample_rate);
  fb_lpf_.SetQ(0.9f);
  fb_lpf_.SetCutoff(18000.0f);

  fb_hpf_.Init(sample_rate);
  fb_hpf_.SetQ(0.9f);
  fb_hpf_.SetCutoff(60.f);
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

void Engine::set_pitch_key(const float key, const float glide_sec)
{
  // Mid-steal: the note goes in once the old one has dropped out
  if (stealing_) {
    steal_pitch_ = key;
    return;
  }
  smooth_freq_.set_attack_time(glide_sec);
  smooth_freq_.set_decay_time(glide_sec);
  pitch_ = key;
  _apply_frequency();
}
void Engine::steal(const float key)
{
  steal_pitch_ = key;
  stealing_ = true;
}
// At silence: clear the old note out of the loop so it doesn't come back at the new pitch,
// and jump to the new pitch instead of gliding
void Engine::_finish_steal()
{
  stealing_ = false;
  pitch_ = steal_pitch_;
  _apply_frequency();
  smooth_freq_.reset(base_freq_hz_);
  for (unsigned int i = 0; i < 2; i++) {
    // fb_delayline_[i]->Reset();
    // strings_[i].Reset();
    strings_[i].SetFreq(base_freq_hz_);
  }
}
void Engine::set_tune_norm(const float norm)
{
  tune_norm_ = norm;
  _apply_frequency();
}

void Engine::_apply_frequency()
{
  auto nn = std::clamp(pitch_ + fmap(tune_norm_, -12.0f, 12.0f), 16.f, 72.f);
  base_freq_hz_ = mtof(nn);
}
void Engine::set_stereo_bias(const bool bias)
{
  stereo_bias_ = bias;
}
void Engine::set_feedback_norm(const float norm)
{
  float gain_db = fmap(norm, -28.0f, 12.0f);
  fb_gain_tg_ = dbfs2lin(gain_db);
  fb_norm_ = norm;
  _in_mix.SetStage(norm <= .25f ? 4.f * norm : 1.f);
  _apply_decay();
}
void Engine::set_feedback_smooth_sec(const float sec)
{
  smooth_fb_gain_.set_attack_time(sec);
  smooth_fb_gain_.set_decay_time(sec);
}
void Engine::set_body_norm(const float norm) 
{
  auto delay_s = daisysp::fmap(norm, 0.001f, 0.1f, daisysp::Mapping::EXP);
  fb_delay_samp_target_ =
      DSY_CLAMP(delay_s * sample_rate_, 1.0f,
                static_cast<float>(kMaxFeedbackDelaySamp - 1));
}
void Engine::set_body_smooth_sec(const float sec)
{
  // As OnePoleSmoother: sec is the settle time, about 4.6 time constants
  fb_delay_smooth_coef_ = onepole_coef(sec / 4.6f, callback_rate_);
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
  auto hz = fmap(lpf_norm_, 100.0f, 18000.0f, Mapping::LOG);
  fb_lpf_.SetCutoffStereo(hz, hz);
}
void Engine::_apply_hpf()
{
  auto hz = fmap(hpf_norm_, 10.0f, 4000.0f, Mapping::LOG);
  fb_hpf_.SetCutoffStereo(hz, hz);
}
void Engine::set_reverb_send_norm(const float norm)
{
  verb_mix_ = fclamp(norm, 0.f, .82f);
  FP3(verb_mix_)
}
void Engine::set_reverb_feedback(const float feedback)
{
  FP4(feedback)
  verb_->SetFeedback(feedback);
}
void Engine::apply_params()
{
  fonepole(fb_delay_samp_, fb_delay_samp_target_, fb_delay_smooth_coef_);

  auto freq = smooth_freq_.process(base_freq_hz_);
  strings_[0].SetFreq(freq);
  strings_[1].SetFreq(freq);

  fb_gain_ = smooth_fb_gain_.process(fb_gain_tg_);
  auto decay = smooth_decay_.process(decay_);
  _fb_env.set_release_sec(quick_release_ ? kQuickReleaseSec : decay);
}
void Engine::process(const float inL, const float inR, float &outL, float &outR)
{
  auto env = _fb_env.process(gate_);

  if (stealing_) {
    steal_gain_ -= steal_kof_;
    if (steal_gain_ <= 0.f) {
      steal_gain_ = 0.f;
      _finish_steal();
    }
  }
  else if (steal_gain_ < 1.f) {
    steal_gain_ = std::min(steal_gain_ + steal_kof_, 1.f);
  }

  // --- Process Samples ---

  float srcL, srcR, sampL, sampR, verbL, verbR;
  const float noise_samp = noise_.Process();

  // ---> Feedback Loop

  // Get noise + feedback output
  // stereo_bias_ picks which channel reads the shorter (offset) delay tap
  if (stereo_bias_) {
    srcL = fb_delayline_[0]->Read(daisysp::fmax(1.0f, fb_delay_samp_ - 4.f)) +
          noise_samp + inL;
    srcR = fb_delayline_[1]->Read(fb_delay_samp_) + noise_samp + inR;
  } 
  else {
    srcL = fb_delayline_[0]->Read(fb_delay_samp_) + noise_samp + inL;
    srcR = fb_delayline_[1]->Read(daisysp::fmax(1.0f, fb_delay_samp_ - 4.f)) +
          noise_samp + inR;
  }

  // Process through KS resonator
  auto resoL = strings_[0].Process(srcL * env);
  auto resoR = strings_[1].Process(srcR * env); 

  _in_mix.Process(inL, inR, resoL, resoR, sampL, sampR);

  // Distort + Clip
  sampL = overdrive_[0].Process(sampL);
  sampR = overdrive_[1].Process(sampR);

  post_distortion_ = 0.5f * (sampL + sampR);

// Filter in feedback loop
  fb_lpf_.ProcessStereo(sampL, sampR);
  fb_hpf_.ProcessStereo(sampL, sampR);

  // ---> Feedback reverb

  verb_->Process(sampL, sampR, &verbL, &verbR);
  sampL -= (sampL - verbL) * verb_mix_;
  sampR -= (sampR - verbR) * verb_mix_;

  // ---> Resonator feedback

  // Write back into delay with attenuation
  fb_delayline_[0]->Write(sampL * fb_gain_ * steal_gain_);
  fb_delayline_[1]->Write(sampR * fb_gain_ * steal_gain_);

  // ---> Output
  outL = sampL * steal_gain_;
  outR = sampR * steal_gain_;
}
