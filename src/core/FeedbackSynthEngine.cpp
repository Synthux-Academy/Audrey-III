#include "FeedbackSynthEngine.h"
#include "memory/sdram_alloc.h"
#include "env.h"
#include "../common.h"

using namespace infrasonic;
using namespace infrasonic::FeedbackSynth;
using namespace daisysp;


void Engine::Init(const float sample_rate) {
  

  _env.Init(sample_rate);
  _env.SetMode(synthux::Envelope::Mode::ASR);
  _env.SetShape(0.0f);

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

void Engine::SetStringPitch(const float normal) {
  const float nn = daisysp::fmap(normal, 16.0f, 88.0f, daisysp::Mapping::LINEAR);
  const auto freq = mtof(nn);
  strings_[0].SetFreq(freq);
  strings_[1].SetFreq(freq);
}

void Engine::SetFeedbackGain(const float norm) {
  float gain_db = daisysp::fmap(norm, -60.0f, 12.0f, daisysp::Mapping::LINEAR);
  fb_gain_ = dbfs2lin(gain_db); // TODO check if the init value is correct
  // TODO check if the mapping is good (nothing around zero currently);
}

void Engine::SetFeedbackDelay(const float norm) {
  float delay_s = daisysp::fmap(norm, 0.001f, 0.1f, daisysp::Mapping::EXP);

  fb_delay_samp_target_ =
      DSY_CLAMP(delay_s * sample_rate_, 1.0f,
                static_cast<float>(kMaxFeedbackDelaySamp - 1));
}

void Engine::SetFeedbackLPFCutoff(const float norm) {
  // TODO: Note: time smoothing is not in this one - check in.
  float cutoff_hz = daisysp::fmap(norm, 100.0f, 18000.0f, daisysp::Mapping::LOG);
  fb_lpf_.SetCutoff(cutoff_hz);
}

void Engine::SetFeedbackHPFCutoff(const float norm) {
  float cutoff_hz = daisysp::fmap(norm, 10.0f, 4000.0f, daisysp::Mapping::LOG);
  fb_hpf_.SetCutoff(cutoff_hz);
}

void Engine::SetEchoDelaySendAmount(const float echo_send) {
  echo_send_ = echo_send;
}

void Engine::SetReverbMix(const float mix) {
  verb_mix_ = fclamp(mix, 0.0f, 1.0f);
}

void Engine::SetReverbFeedback(const float norm) { 
  float time = daisysp::fmap(norm, 0.2f, 1.0f, daisysp::Mapping::LINEAR);
  verb_->SetFeedback(time); 
}

void Engine::SetOutputLevel(const float level) { output_level_ = level; }

void Engine::SetWetLevel(const float level) { wet_level = level; }

void Engine::SetInputLevel(const float level) { input_level_ = level; }

void Engine::NoteOn() {_env.Trigger(); }

void Engine::NoteOff() {_env.Release();}

void Engine::DroneMode(bool mode) {drone = mode;}

void Engine::SetShape(const float norm) {_env.SetShape(norm);}

void Engine::Process(float in, float &outL, float &outR) {
  // --- Update audio-rate-smoothed control params ---

  fonepole(fb_delay_samp_, fb_delay_samp_target_, fb_delay_smooth_coef_);

  // --- Process Samples ---

  float inL, inR, sampL, sampR, echoL, echoR, verbL, verbR;
  const float noise_samp = noise_.Process();
  auto env = _env.Process();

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
  fb_delayline_[0]->Write(sampL * (fb_gain_ * (drone ? 1.0f : env)));
  fb_delayline_[1]->Write(sampR * (fb_gain_ * (drone ? 1.0f : env)));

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
