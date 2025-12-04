#include "FeedbackSynthEngine.h"
#include "core.h"
#include "memory/sdram_alloc.h"
#include "../common.h"

using namespace infrasonic;
using namespace infrasonic::FeedbackSynth;
using namespace daisysp;

using namespace spotykach;

void Engine::init(const float sample_rate, ParameterManager *params, spotykach::Core *core)
{
  params_ = params;
  core_ = core;

  _osc.Init(sample_rate);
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
void Engine::set_frequency(const float norm)
{
  // TODO make helper function for all modulation goodies.
  // float mod_norm = params_->frequency.value.value() + _calc_modulated_params(params_->frequency);
  // const float nn = daisysp::fmap(mod_norm, 16.0f, 88.0f, daisysp::Mapping::LINEAR);
  // const auto freq = mtof(nn);
  // strings_[0].SetFreq(freq);
  // strings_[1].SetFreq(freq);
}

// Feedback
void Engine::set_feedback(const float norm)
{
  // float mod_norm = params_->feedback.value.value() + _calc_modulated_params(params_->feedback);
  // float gain_db = daisysp::fmap(mod_norm, -60.0f, 12.0f, daisysp::Mapping::LINEAR);
  // fb_gain_ = dbfs2lin(gain_db);
}

// body
void Engine::set_body(const float norm)
{
  // float mod_norm = params_->body.value.value() + _calc_modulated_params(params_->body);
  // float delay_s = daisysp::fmap(mod_norm, 0.001f, 0.1f, daisysp::Mapping::EXP);

  // fb_delay_samp_target_ = DSY_CLAMP(delay_s * sample_rate_, 1.0f, static_cast<float>(kMaxFeedbackDelaySamp - 1));
}

// LPF
void Engine::set_lpf(const float norm)
{
  // float mod_norm = params_->lpf.value.value() + _calc_modulated_params(params_->lpf);
  // float cutoff_hz = daisysp::fmap(mod_norm, 100.0f, 18000.0f, daisysp::Mapping::LOG);
  // fb_lpf_.SetCutoff(cutoff_hz);
}

// HPF
void Engine::set_hpf(const float norm)
{
  // float mod_norm = params_->hpf.value.value() + _calc_modulated_params(params_->hpf);
  // float cutoff_hz = daisysp::fmap(mod_norm, 10.0f, 4000.0f, daisysp::Mapping::LOG);
  // fb_hpf_.SetCutoff(cutoff_hz);
}

void Engine::set_dj_filter(const float norm)
{
  //  float mod_norm = params_->dj.value.value() + _calc_modulated_params(params_->dj);
  //   if (mod_norm < 0.49f) {
  //     mod_norm = mod_norm * 2.0f;
  //     cutoff_hz_lp = daisysp::fmap(mod_norm, 50.0f, 13000.0f, daisysp::Mapping::LOG);
  //     cutoff_hz_hp = 10.0f;
  //   } else if( mod_norm >= 0.49f && mod_norm <= 0.51f) {
  //     cutoff_hz_lp = 18000.0f;
  //     cutoff_hz_hp = 10.0f;
  //   } else if (mod_norm > 0.51f) {
  //     mod_norm = (mod_norm - 0.5f) * 2.0f;
  //     cutoff_hz_lp = 18000.0f;
  //     cutoff_hz_hp = daisysp::fmap(mod_norm, 50.0f, 13000.0f, daisysp::Mapping::LOG);
  //   }
  //   in_lpf_.SetCutoff(cutoff_hz_lp);
  //   in_hpf_.SetCutoff(cutoff_hz_hp);
}

// not used currently
void Engine::SetEchoDelaySendAmount(const float echo_send)
{
  // echo_send_ = echo_send;
}

// Reverb mix
void Engine::set_reverb_mix(const float mix)
{
  // float mod_norm = params_->reverb_mix.value.value() + _calc_modulated_params(params_->reverb_mix);
  // verb_mix_ = mod_norm; // TODO double
}

void Engine::set_reverb_send(const float send)
{
  // float mod_norm = params_->reverb_send.value.value() + _calc_modulated_params(params_->reverb_send);
  // reverb_send_ = mod_norm;
}

// reverb decay
void Engine::set_reverb_decay(const float norm)
{
  // float mod_norm = params_->reverb_decay.value.value() + _calc_modulated_params(params_->reverb_decay);
  // float time = daisysp::fmap(mod_norm, 0.2f, 1.0f, daisysp::Mapping::LINEAR);
  // verb_->SetFeedback(time);
}

void Engine::SetOutputLevel(const float level)
{
  // output_level_ = level;
}

void Engine::SetWetLevel(const float level)
{
  // wet_level = level;
}

void Engine::Set_Input_Level(const float level)
{
  // input_level_ = level*4;
}

void Engine::DroneMode()
{
  // drone = !drone;
}

void Engine::SetDroneMode(bool val)
{
  // drone = val;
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

void Engine::set_brightness(const float value)
{
  // With high brightness and pitch the osc crashes.
  // Limiting value to 0.5 until further investigation.
  float mod_norm = params_->brightness.value.value() + _calc_modulated_params(params_->brightness);
  _osc.SetBrightness(mod_norm * 0.5);
}

void Engine::Process(float in, float &outL, float &outR)
{

  outL = _osc.Process();
  outR = _osc.Process();
}
