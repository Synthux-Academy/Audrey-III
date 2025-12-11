#include "FeedbackSynthEngine.h"
#include "core.h"
#include "memory/sdram_alloc.h"
#include "../common.h"

using namespace infrasonic;
using namespace infrasonic::FeedbackSynth;
using namespace daisysp;

using namespace spotykach;

void Engine::init(const float sample_rate, ParameterManager *params, spotykach::Core *core, float buffer_size)
{
  using ED = EchoDelay<kMaxEchoDelaySamp>;
  params_ = params;
  core_ = core;
  verb_ = VerbPtr(SDRAM::allocate<ReverbSc>());

  sample_rate_ = sample_rate;

  fb_delay_smooth_coef_ = onepole_coef(0.2f, sample_rate);

  echo_delay_[0] = EchoDelayPtr(SDRAM::allocate<ED>());
  echo_delay_[1] = EchoDelayPtr(SDRAM::allocate<ED>());

  noise_.Init();
  noise_.SetAmp(dbfs2lin(-90.0f));

  for (unsigned int i = 0; i < 2; i++) {

    strings_[i].Init(sample_rate);
    strings_[i].SetBrightness(0.98f);
    strings_[i].SetFreq(mtof(40.0f));
    strings_[i].SetDamping(0.4f);

    fb_delayline_[i] = SDRAM::allocate<DelayLine<float, kMaxFeedbackDelaySamp>>();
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
  fb_hpf_.SetCutoff(250.f);

  in_lpf_.Init(sample_rate);
  in_lpf_.SetQ(0.9f);
  in_lpf_.SetCutoff(18000.0f);

  in_hpf_.Init(sample_rate);
  in_hpf_.SetQ(0.9f);
  in_hpf_.SetCutoff(250.0f);

  // strings
  _osc.Init(sample_rate);
  _osc.SetSustain(false);
}


float Engine::_calc_modulated_params(auto& param) {
  float val = 0.0f;
  val += (core_->mod().lfo_value() * param.lfo_amount.value());
  val += (core_->mod().env_value(Modulator::Ref::A) * param.env_a_amount.value());
  val += (core_->mod().env_value(Modulator::Ref::B) * param.env_b_amount.value());
  val += (core_->mod().follower_value() * param.follower_amount.value());
  
  // TODO make this nicer
  // TODO add envs
  return val;
}

// frequency TODO clamp!
void Engine::set_frequency(const float norm) {
  // TODO make helper function for all modulation goodies.
  float mod_norm = params_->frequency.value.value() + _calc_modulated_params(params_->frequency);
  const float nn = daisysp::fmap(mod_norm, 16.0f, 88.0f, daisysp::Mapping::LINEAR);
  const auto freq = mtof(nn);
  strings_[0].SetFreq(freq);
  strings_[1].SetFreq(freq);
  _osc.SetFreq(freq);
}

// Feedback
void Engine::set_feedback(const float norm) {
  float mod_norm = params_->feedback.value.value() + _calc_modulated_params(params_->feedback);
  float gain_db = daisysp::fmap(mod_norm, -60.0f, 12.0f, daisysp::Mapping::LINEAR);
  fb_gain_ = dbfs2lin(gain_db); 
}

// body
void Engine::set_body(const float norm) {
  float mod_norm = params_->body.value.value() + _calc_modulated_params(params_->body);
  float delay_s = daisysp::fmap(mod_norm, 0.001f, 0.1f, daisysp::Mapping::EXP);

  fb_delay_samp_target_ = DSY_CLAMP(delay_s * sample_rate_, 1.0f, static_cast<float>(kMaxFeedbackDelaySamp - 1));
}

// LPF
void Engine::set_lpf(const float norm) {
  float mod_norm = params_->lpf.value.value() + _calc_modulated_params(params_->lpf);
  float cutoff_hz = daisysp::fmap(mod_norm, 100.0f, 18000.0f, daisysp::Mapping::LOG);
  fb_lpf_.SetCutoff(cutoff_hz);
}

// HPF
void Engine::set_hpf(const float norm) {
  float mod_norm = params_->hpf.value.value() + _calc_modulated_params(params_->hpf);
  float cutoff_hz = daisysp::fmap(mod_norm, 10.0f, 4000.0f, daisysp::Mapping::LOG);
  fb_hpf_.SetCutoff(cutoff_hz);
}

void Engine::set_dj_filter(const float norm) {
 float mod_norm = params_->dj.value.value() + _calc_modulated_params(params_->dj);
  if (mod_norm < 0.49f) {
    mod_norm = mod_norm * 2.0f;
    cutoff_hz_lp = daisysp::fmap(mod_norm, 50.0f, 13000.0f, daisysp::Mapping::LOG);
    cutoff_hz_hp = 10.0f;
  } else if( mod_norm >= 0.49f && mod_norm <= 0.51f) {
    cutoff_hz_lp = 18000.0f;
    cutoff_hz_hp = 10.0f;
  } else if (mod_norm > 0.51f) {
    mod_norm = (mod_norm - 0.5f) * 2.0f;
    cutoff_hz_lp = 18000.0f;
    cutoff_hz_hp = daisysp::fmap(mod_norm, 50.0f, 13000.0f, daisysp::Mapping::LOG);
  }
  in_lpf_.SetCutoff(cutoff_hz_lp);
  in_hpf_.SetCutoff(cutoff_hz_hp);

}

// not used currently
void Engine::SetEchoDelaySendAmount(const float echo_send) {
  echo_send_ = echo_send;
}

// Reverb mix
void Engine::set_reverb_mix(const float mix) {
  float mod_norm = params_->reverb_mix.value.value() + _calc_modulated_params(params_->reverb_mix);
  verb_mix_ = mod_norm; // TODO double
}

void Engine::set_reverb_send(const float send) {
  float mod_norm = params_->reverb_send.value.value() + _calc_modulated_params(params_->reverb_send);
  reverb_send_ = mod_norm;
}

// reverb decay
void Engine::set_reverb_decay(const float norm) { 
  float mod_norm = params_->reverb_decay.value.value() + _calc_modulated_params(params_->reverb_decay);
  float time = daisysp::fmap(mod_norm, 0.2f, 1.0f, daisysp::Mapping::LINEAR);
  verb_->SetFeedback(time); 
}

void Engine::SetOutputLevel(const float level) { output_level_ = level; }

void Engine::SetWetLevel(const float level) { wet_level = level; }

void Engine::Set_Input_Level(const float level) { input_level_ = level*4; }

void Engine::DroneMode() {
  drone = !drone;
}

void Engine::SetDroneMode(bool val) {
  drone = val;
}
void Engine::set_structure(const float value) {
  float mod_norm = params_->structure.value.value() + _calc_modulated_params(params_->structure);
  
  _osc.SetStructure(daisysp::fmap(mod_norm, 0.f, 0.8f));
}

void Engine::set_damping(const float value) {
  float mod_norm = params_->damping.value.value() + _calc_modulated_params(params_->damping);
  _osc.SetDamping(mod_norm);
}

void Engine::set_mult(const float value) {
  float mod_norm = params_->mult.value.value() + _calc_modulated_params(params_->mult);
  _freq_mult = mod_norm;
}

void Engine::set_divider(const float value) { 
  float mod_norm = params_->divider.value.value() + _calc_modulated_params(params_->divider);
  _divider = static_cast<int>(daisysp::fmap(mod_norm, 1.0f, 62.0f, daisysp::Mapping::LINEAR));
};

void Engine::set_brightness(const float value)
{
  // With high brightness and pitch the osc crashes.
  // Limiting value to 0.5 until further investigation.
  float mod_norm = params_->brightness.value.value() + _calc_modulated_params(params_->brightness);
  _osc.SetBrightness(mod_norm * 0.5);
}

 void Engine::single_note(float freq, float amp)
{
  _osc.SetFreq(freq * _freq_mult);
  _osc.Trig();
}

void Engine::single_note_off(uint8_t note)
{
    (void)note;
    // no-op: implement oscillator note-off/release here if available, e.g. _osc.Release();
}

// _engine.Process(in_a[1], out_a[0], out_a[1]);
void Engine::Process(float in, float &outL, float &outR) {
    // process all modulators

    // --- Update audio-rate-smoothed control params ---

    fonepole(fb_delay_samp_, fb_delay_samp_target_, fb_delay_smooth_coef_);

    // --- Process Samples ---

    float inL, inR, sampL, sampR, echoL, echoR, verbL, verbR, infiltr;
    const float noise_samp = noise_.Process();

    _osc.Process(count % _divider == 0);
    in = _osc.GetAux();

    core_->mod().follow(infiltr);

    // ---> Feedback Loop

    // Get noise + feedback output
    inL = fb_delayline_[0]->Read(fb_delay_samp_) + noise_samp + (_osc.GetAux());
    inR = fb_delayline_[1]->Read(daisysp::fmax(1.0f, fb_delay_samp_ - 4.f)) +
          noise_samp + (_osc.GetAux());
    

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

    verb_->Process(sampL * reverb_send_, sampR * reverb_send_, &verbL, &verbR);

    //       (sampL * (1.0f - verb_mix_)) + verbL * verb_mix_;
    //       sampL - sampL * verb_mix + verbL * verb_mix_;
    // sampL -= (sampL - verbL) * verb_mix_;
    // sampR -= (sampR - verbR) * verb_mix_;
    sampL = (sampL + verbL)/2.0f;
    sampR = (sampR + verbR)/2.0f;

    // ---> Resonator feedback

    // Write back into delay with attenuation
    fb_delayline_[0]->Write(sampL * fb_gain_);
    fb_delayline_[1]->Write(sampR * fb_gain_);


      echoL = echo_delay_[0]->Process(sampL * echo_send_);
      echoR = echo_delay_[1]->Process(sampR * echo_send_);

    
  sampL = 0.5f * (sampL + echoL);
  sampR = 0.5f * (sampR + echoR);

    // Dry/wet level
    outL = (inL * (1.0f - wet_level)) + (sampL * wet_level);
    outR = (inR * (1.0f - wet_level)) + (sampR * wet_level);

    // ---> Output
    outL = outL * output_level_;
    outR = outR * output_level_;
    
    // Strings:
}

void Engine::reset() {
    _clock.Stop();
    _trigger.Reset();
};

void Engine::process_clock_in(const bool state) { 
  _clock.Process(state); 
}

void Engine::note_on(const uint8_t note) {

  _humanize_string();
  single_note(_scale.FreqAt(note), 1.f);
  
}

void Engine::note_off(const uint8_t note) {
  single_note_off(note);
}

void Engine::_humanize_string() {
  if (human_string_chance > 2) {
    auto chance_dice = _dice(_rand_engine);
    if (chance_dice < human_string_chance) {
      auto bright_dice = _dice(_rand_engine);
      auto structure_dice = _dice(_rand_engine);
      auto damping_dice = _dice(_rand_engine);

      auto bright_delta = bright_dice * 0.002f;
      brightness = std::min(brightness + bright_delta, 1.f);

      auto struct_delta = structure_dice * 0.002f;
      structure = std::min(structure + struct_delta, 1.f);

      auto damping_delta = damping_dice * 0.004f;
      damping = std::min(damping + damping_delta, 1.f);
    }
  }
  set_brightness(brightness);
  set_structure(structure);
  set_damping(damping);
}

float Engine::_humanized_note(uint8_t note) {
  auto freq = _scale.FreqAt(note);
  if (human_note_chance <= 2) return freq;
  auto human_note_chance_dice = _dice(_rand_engine);
  auto note_dice = _dice(_rand_engine);
  auto octave_dice = _dice(_rand_engine);
  if (human_note_chance < 33) {
    if (human_note_chance_dice < human_note_chance) {
      return (octave_dice < 50) ? freq * .5f : freq * 2.f;
    }
    else return freq;
  }
  else if (human_note_chance < 66) {
    if (human_note_chance_dice < human_note_chance) {
      if (note_dice < 50) freq = _scale.Random();
      if (octave_dice < 25) return freq * .5f;
      else if (octave_dice > 75) return freq * 2.f; 
    }
    else return freq;
  }
  else {
    if (note_dice < human_note_chance) freq = _scale.Random();
    if (octave_dice < 20) return freq * 2.f;
    else if (octave_dice > 80) return freq * .5f;
    else return freq; //60% of freq passes through unchanged
  }
  return freq; // Fallback to satisfy -Wreturn-type in some compilers
}

void Engine::tick()
{
  if(_divider > 60)  return;

  if(count % _divider == 0) {
    _osc.SetAccent(count % (_divider/3) == 0);
    note_on(1);
    count = 0;
  } else {
    note_off(1);
  }
  count++;
  // if (_trigger.Tick() && _pattern.Tick()) _arp.Trigger();
}
