#include "FeedbackSynthEngine.h"
#include "core.h"
#include "memory/sdram_alloc.h"
#include "env.h"
#include "../common.h"

using namespace infrasonic;
using namespace infrasonic::FeedbackSynth;
using namespace daisysp;

using namespace spotykach;


void Engine::Init(const float sample_rate, ParameterManager* params, spotykach::Core* core) {
  params_ = params;
  core_ = core; 

  params_->frequency.value.set(0.5f);
  params_->body.value.set(0.5f);
  params_->lpf.value.set(0.5f);
  params_->hpf.value.set(0.5f);
  params_->reverb_mix.value.set(0.5f);
  params_->reverb_decay.value.set(0.5f);
  params_->feedback.value.set(0.5f);

  verb_ = VerbPtr(SDRAM::allocate<ReverbSc>());

  sample_rate_ = sample_rate;
  fb_delay_smooth_coef_ = onepole_coef(0.2f, sample_rate);

  noise_.Init();
  noise_.SetAmp(dbfs2lin(-90.0f));

  for (unsigned int i = 0; i < 2; i++) {

    strings_[i].Init(sample_rate);
    strings_[i].SetBrightness(0.98f);
    strings_[i].SetFreq(mtof(40.0f));
    strings_[i].SetDamping(0.4f);

    fb_delayline_[i] = SDRAM::allocate<DelayLine<float, kMaxFeedbackDelaySamp>>();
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
  fb_hpf_.SetCutoff(250.f);
}

float Engine::_calc_modulated_params(auto& param) {
  float val = 0.0f;
  val += (core_->mod(spotykach::Modulator::A).value() * param.lfo1_amount.value());
  val += (core_->mod(spotykach::Modulator::B).value() * param.lfo2_amount.value());
  // TODO make this nicer
  // TODO add envs
  return val;
}

// frequency TODO clamp!
void Engine::set_frequency(const float norm) {
  // TODO make helper function for all modulation goodies.
  float lfo_val = core_->mod(spotykach::Modulator::A).value();
  float mod_norm = params_->frequency.value.value() + _calc_modulated_params(params_->frequency);
  const float nn = daisysp::fmap(mod_norm, 16.0f, 88.0f, daisysp::Mapping::LINEAR);
  const auto freq = mtof(nn);
  strings_[0].SetFreq(freq);
  strings_[1].SetFreq(freq);
}

// Feedback
void Engine::set_feedback(const float norm) {
  // _p_feedback = daisysp::fclamp(norm, 0.0f, 1.0f);
  // float mod_norm = _p_feedback + (_lfo1 * _p_feedback_mod);

  float gain_db = daisysp::fmap(params_->feedback.value.value(), -60.0f, 12.0f, daisysp::Mapping::LINEAR);
  fb_gain_ = dbfs2lin(gain_db); 
}

// body
void Engine::set_body(const float norm) {
  // _p_body = daisysp::fclamp(norm, 0.0f, 1.0f);
  // float mod_norm = _p_body + (_lfo1 * _p_body_mod);
  float delay_s = daisysp::fmap(params_->body.value.value(), 0.001f, 0.1f, daisysp::Mapping::EXP);

  fb_delay_samp_target_ =
      DSY_CLAMP(delay_s * sample_rate_, 1.0f,
                static_cast<float>(kMaxFeedbackDelaySamp - 1));
}

// LPF
void Engine::set_lpf(const float norm) {
  // _p_lpf = daisysp::fclamp(norm, 0.0f, 1.0f);
  // float mod_norm = _p_lpf + (_lfo1 * _p_lpf_mod);
  float cutoff_hz = daisysp::fmap(params_->lpf.value.value(), 100.0f, 18000.0f, daisysp::Mapping::LOG);
  fb_lpf_.SetCutoff(cutoff_hz);
}

// HPF
void Engine::set_hpf(const float norm) {
  // _p_hpf = daisysp::fclamp(norm, 0.0f, 1.0f);
  // float mod_norm = _p_hpf + (_lfo1 * _p_hpf_mod);
  float cutoff_hz = daisysp::fmap(params_->hpf.value.value(), 10.0f, 4000.0f, daisysp::Mapping::LOG);
  fb_hpf_.SetCutoff(cutoff_hz);
}

// not used currently
void Engine::SetEchoDelaySendAmount(const float echo_send) {
  echo_send_ = echo_send;
}

// Reverb mix
void Engine::set_reverb_mix(const float mix) {
  // _p_reverb_mix = daisysp::fclamp(mix, 0.0f, 1.0f);
  // float mod_norm = _p_reverb_mix + (_lfo1 * _p_reverb_mod);
  verb_mix_ = params_->reverb_mix.value.value(); // TODO double
}

// reverb decay
void Engine::set_reverb_decay(const float norm) { 
  // _p_reverb_decay = daisysp::fclamp(norm, 0.0f, 1.0f);
  // float mod_norm = _p_reverb_decay + (_lfo1 * _p_reverb_decay_mod);
  float time = daisysp::fmap(params_->reverb_decay.value.value(), 0.2f, 1.0f, daisysp::Mapping::LINEAR);
  verb_->SetFeedback(time); 
}

void Engine::SetOutputLevel(const float level) { output_level_ = level; }

void Engine::SetWetLevel(const float level) { wet_level = level; }

void Engine::SetInputLevel(const float level) { input_level_ = level; }

// void Engine::NoteOn() {_env.trigger(); }

// void Engine::NoteOff() {_env.release();}

void Engine::DroneMode() {
  drone = !drone;
}

void Engine::SetDroneMode(bool val) {
  drone = val;
}

//void Engine::SetShape(const float norm) {_env.SetShape(norm);}

//void Engine::SetLength(const float norm) {_env.SetLength(norm);}

void Engine::Process(float in, float &outL, float &outR) {
  // process all modulators

  // --- Update audio-rate-smoothed control params ---

  fonepole(fb_delay_samp_, fb_delay_samp_target_, fb_delay_smooth_coef_);

  // --- Process Samples ---

  float inL, inR, sampL, sampR, echoL, echoR, verbL, verbR;
  const float noise_samp = noise_.Process();

  // ---> Feedback Loop

  // Get noise + feedback output
  inL = fb_delayline_[0]->Read(fb_delay_samp_) + noise_samp + (in * input_level_);
  inR = fb_delayline_[1]->Read(daisysp::fmax(1.0f, fb_delay_samp_ - 4.f)) +
        noise_samp + (in * input_level_);

  // Process through KS resonator
  sampL = strings_[0].Process(inL);
  sampR = strings_[1].Process(inR);

  // Distort + Clip
  sampL = overdrive_[0].Process(sampL);
  sampR = overdrive_[1].Process(sampR);

  // Filter in feedback loop
  fb_lpf_.ProcessStereo(sampL, sampR);
  fb_hpf_.ProcessStereo(sampL, sampR);

  // ---> Reverb

  verb_->Process(sampL, sampR, &verbL, &verbR);

  //       (sampL * (1.0f - verb_mix_)) + verbL * verb_mix_;
  //       sampL - sampL * verb_mix + verbL * verb_mix_;
  sampL -= (sampL - verbL) * verb_mix_;
  sampR -= (sampR - verbR) * verb_mix_;

  // ---> Resonator feedback

  // Write back into delay with attenuation
  float env_val = drone ? 1.0f : _env->process(1.0f);
  fb_delayline_[0]->Write(sampL * fb_gain_ * env_val);
  fb_delayline_[1]->Write(sampR * fb_gain_ * env_val);

  // ---> Echo Delay


  sampL = 0.5f * (sampL ); // this might be removed since echo delay is no longer there.
  sampR = 0.5f * (sampR );

  // Dry/wet level
  outL = (inL * (1.0f - wet_level)) + (sampL * wet_level);
  outR = (inR * (1.0f - wet_level)) + (sampR * wet_level);

  // ---> Output
  outL = outL * output_level_;
  outR = outR * output_level_;
}
