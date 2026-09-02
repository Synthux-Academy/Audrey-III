#include "engine.h"
#include <cmath>
#include "hw/sdram_alloc.h"
#include "infrasonic.utils.h"
#include "expose.h"

using namespace infrasonic;
using namespace infrasonic::FeedbackSynth;
using namespace daisysp;

void Engine::init(const float sample_rate) 
{
  using ED = EchoDelay<kMaxEchoDelaySamp>;

  echo_delay_[0] = EchoDelayPtr(SDRAM::allocate<ED>());
  echo_delay_[1] = EchoDelayPtr(SDRAM::allocate<ED>());
  verb_ = VerbPtr(SDRAM::allocate<ReverbSc>());

  fb_delayline_[0] = FbDelayLinePtr(SDRAM::allocate<FbDelayLine>());
  fb_delayline_[1] = FbDelayLinePtr(SDRAM::allocate<FbDelayLine>());

  sample_rate_ = sample_rate;
  fb_delay_smooth_coef_ = onepole_coef(0.2f, sample_rate);

  // Fast attack so the gate opens instantly; decay starts at its minimum and
  // is stretched up to 1.5s via set_on_decay_norm.
  _on_smoother.init(sample_rate, kOnAttackTime, 0.010f);

  // "Pump" ducking envelope: fixed fast attack, one-shot decay to zero. The
  // decay time is set per musical tick from Core via set_pump_decay_sec.
  pump_env_.Init(sample_rate);
  pump_env_.SetAttackTime(kPumpAttackTime);
  pump_env_.SetSustainLevel(0.f);
  pump_env_.SetDecayTime(0.3f);

  noise_.Init();
  noise_.SetAmp(dbfs2lin(-90.0f));

  for (unsigned int i = 0; i < 2; i++) {

    strings_[i].Init(sample_rate);
    strings_[i].SetBrightness(0.98f);
    strings_[i].SetFreq(mtof(40.0f));
    strings_[i].SetDamping(0.4f);

    fb_delayline_[i]->Init();

    echo_delay_[i]->Init(sample_rate);
    echo_delay_[i]->SetDelayTime(5.0f, true);
    echo_delay_[i]->SetFeedback(0.5f);
    echo_delay_[i]->SetLagTime(0.5f);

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

void Engine::set_on(const bool on)
{
  _on_mult = on ? 1.f : 0.f;
}

void Engine::set_on_decay_norm(const float norm)
{
  auto time_s = fmap(norm, 0.010f, 1.5f, daisysp::Mapping::EXP);
  _on_smoother.set_decay_time(time_s);
}

void Engine::set_pitch_key(const float key)
{
  pitch_ = key;
  _apply_frequency();
}
void Engine::set_frequency_norm(const float norm)
{
  freq_norm_ = norm;
  _apply_frequency();
}
void Engine::set_freq_shift_norm(const float norm)
{
  // norm in [0, 1] maps to a shift of 0..1 octave
  freq_shift_mult_ = powf(2.0f, norm);
  _apply_frequency();
}

void Engine::_apply_frequency()
{
  auto nn = std::clamp(pitch_ + fmap(freq_norm_, -12.0f, 12.0f), 16.f, 72.f);
  base_freq_hz_ = mtof(nn);

  auto freq = base_freq_hz_ * freq_shift_mult_;
  strings_[0].SetFreq(freq);
  strings_[1].SetFreq(freq);
}
void Engine::set_stereo_bias(const bool bias)
{
  stereo_bias_ = bias;
}
void Engine::set_feedback_norm(const float norm)
{
  float gain_db = fmap(norm, -60.0f, 12.0f);
  fb_gain_ = dbfs2lin(gain_db); 
}
void Engine::set_body_norm(const float norm) 
{
  auto delay_s = daisysp::fmap(norm, 0.001f, 0.1f, daisysp::Mapping::EXP);
  fb_delay_samp_target_ =
      DSY_CLAMP(delay_s * sample_rate_, 1.0f,
                static_cast<float>(kMaxFeedbackDelaySamp - 1));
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
void Engine::set_filter_stereo_shift_hz(const float hz)
{
  filter_shift_hz_ = hz;
  _apply_lpf();
  _apply_hpf();
}
void Engine::_apply_lpf()
{
  auto hz = fmap(lpf_norm_, 100.0f, 18000.0f, Mapping::LOG);
  auto half_shift = filter_shift_hz_ * 0.5f;
  fb_lpf_.SetCutoffStereo(hz + half_shift, hz - half_shift);
}
void Engine::_apply_hpf()
{
  auto hz = fmap(hpf_norm_, 10.0f, 4000.0f, Mapping::LOG);
  auto half_shift = filter_shift_hz_ * 0.5f;
  fb_hpf_.SetCutoffStereo(hz + half_shift, hz - half_shift);
}

void Engine::set_echo_send_norm(const float norm) 
{
  echo_send_ = norm;
}
void Engine::set_echo_speed_norm(const float norm) 
{
  echo_delay_[0]->SetDelayTime(norm);
  echo_delay_[1]->SetDelayTime(norm);
}
void Engine::set_echo_fb_norm(const float norm) 
{
  echo_delay_[0]->SetFeedback(norm);
  echo_delay_[1]->SetFeedback(norm);
}

void Engine::set_reverb_send_norm(const float norm) 
{
  verb_mix_ = fclamp(norm, 0.0f, 1.0f);
}
void Engine::set_reverb_decay_norm(const float norm) 
{ 
  auto time = fmap(norm, 0.2f, 1.0f);
  verb_->SetFeedback(time);
}

void Engine::set_output_level_norm(const float norm) 
{ 
  output_level_ = fmap(norm, 0.0f, 1.0f, daisysp::Mapping::EXP); 
}
void Engine::set_input_level_norm(const float norm) 
{ 
  input_level_ = fmap(norm, 0.0f, 4.0f, daisysp::Mapping::EXP); 
}

void Engine::set_pump_amnt_norm(const float norm)
{
  pump_amnt_ = fclamp(norm, 0.f, 1.f);
}

void Engine::set_pump_decay_sec(const float sec)
{
  pump_env_.SetDecayTime(sec);
}

void Engine::pump()
{
  pump_env_.Retrigger(false);
}

void Engine::process(float in, float &outL, float &outR) 
{
  // --- Update audio-rate-smoothed control params ---

  fonepole(fb_delay_samp_, fb_delay_samp_target_, fb_delay_smooth_coef_);

  const float on_mult = _on_smoother.process(_on_mult);

  // Inversed pump envelope: full gain at rest, ducked toward (1 - pump_amnt_)
  // on the attack, slowly restored over the decay.
  const float pump_gain = 1.f - pump_amnt_ * pump_env_.Process(false);

  // --- Process Samples ---

  float inL, inR, sampL, sampR, echoL, echoR, verbL, verbR;
  const float noise_samp = noise_.Process();

  // ---> Feedback Loop

  // Get noise + feedback output
  // stereo_bias_ picks which channel reads the shorter (offset) delay tap
  if (stereo_bias_) {
    inL = fb_delayline_[0]->Read(daisysp::fmax(1.0f, fb_delay_samp_ - 4.f)) +
          noise_samp + in;
    inR = fb_delayline_[1]->Read(fb_delay_samp_) + noise_samp + in;
  } else {
    inL = fb_delayline_[0]->Read(fb_delay_samp_) + noise_samp + in;
    inR = fb_delayline_[1]->Read(daisysp::fmax(1.0f, fb_delay_samp_ - 4.f)) +
          noise_samp + in;
  }

  // Process through KS resonator
  sampL = strings_[0].Process(inL);
  sampR = strings_[1].Process(inR);

  // Distort + Clip
  sampL = overdrive_[0].Process(sampL);
  sampR = overdrive_[1].Process(sampR);

  // Filter in feedback loop
  fb_lpf_.ProcessStereo(sampL, sampR);
  fb_hpf_.ProcessStereo(sampL, sampR);

  // ---> Feedback reverb

  verb_->Process(sampL, sampR, &verbL, &verbR);
  sampL -= (sampL - verbL) * verb_mix_;
  sampR -= (sampR - verbR) * verb_mix_;


  // ---> Resonator feedback

  // Write back into delay with attenuation
  fb_delayline_[0]->Write(sampL * fb_gain_ * on_mult);
  fb_delayline_[1]->Write(sampR * fb_gain_ * on_mult);

  // ---> Echo Delay

  echoL = echo_delay_[0]->Process(sampL * echo_send_);
  echoR = echo_delay_[1]->Process(sampR * echo_send_);
  sampL = 0.5f * (sampL + echoL);
  sampR = 0.5f * (sampR + echoR);

  // ---> Output
  
  outL = sampL * output_level_ * pump_gain;
  outR = sampR * output_level_ * pump_gain;
}
