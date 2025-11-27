#include "hardware.h"

using namespace spotykach;
using namespace daisy;

namespace spotykach
{
static constexpr Pin kLEDDataPin = seed::D17;

static constexpr Pin kI2CSdaPin = seed::D12;
static constexpr Pin kI2CSclPin = seed::D11;

static constexpr Pin kMux1SignalPin = seed::A10;
static constexpr Pin kMuxAddrAPin   = seed::D8;
static constexpr Pin kMuxAddrBPin   = seed::D9;
static constexpr Pin kMuxAddrCPin   = seed::D10;

static constexpr Pin kPot1Pin = seed::A4;
static constexpr Pin kPot2Pin = seed::A5;
static constexpr Pin kPot3Pin = seed::A3;
static constexpr Pin kPot4Pin = seed::A7;
static constexpr Pin kPot5Pin = seed::A6;
static constexpr Pin kPot6Pin = seed::A8;

static constexpr Pin kSwPushPin = seed::D32;
static constexpr Pin kSw1APin = seed::D0;
static constexpr Pin kSw1BPin = seed::D27;

static constexpr Pin kMidiUartRxPin = seed::D14;
static constexpr Pin kMidiUartTxPin = seed::D13;

static constexpr size_t kNumAdcChannels = 7; // 6 POTs + 1 Mux

} // namespace spotykach

void Hardware::Init(float sr, size_t blocksize)
{
    const float kProcessRate = sr / blocksize;

    seed.Init(true);

    // --- LEDs ---

    infrasonic::Ws2812::Config led_cfg;
    led_cfg.num_leds    = kNumLeds;
    led_cfg.tim_pin     = kLEDDataPin;
    led_cfg.tim_periph  = TimerHandle::Config::Peripheral::TIM_3;
    led_cfg.tim_channel = infrasonic::Ws2812::Config::CH4;
    leds.Init(led_cfg);
    // leds.SetBrightnessLimit(0.7f);

    // --- MPR121 (I2C) ---

    // Default device address is fine
    Mpr121I2C::Config mpr_cfg;
    mpr_cfg.transport_config.periph = I2CHandle::Config::Peripheral::I2C_1;
    mpr_cfg.transport_config.mode   = I2CHandle::Config::Mode::I2C_MASTER;
    mpr_cfg.transport_config.scl    = kI2CSclPin;
    mpr_cfg.transport_config.sda    = kI2CSdaPin;
    mpr_cfg.transport_config.speed  = I2CHandle::Config::Speed::I2C_400KHZ;
    mpr121_.Init(mpr_cfg);

    // --- Init ADCs ---
    // (normally I'd write loopable config structs for this but
    //  this is quick and dirty code)

    // Speed and oversampling can usually be reduced from defaults
    // to increase effective ADC sample rate with no major downsides,
    // but possibly more jitter
    const auto kAdcSpeed = AdcChannelConfig::SPEED_2CYCLES_5;
    const auto kAdcOvs   = AdcHandle::OverSampling::OVS_32;

    AdcChannelConfig adc_cfg[kNumAdcChannels];
    adc_cfg[0].InitMux(
        kMux1SignalPin, 8, kMuxAddrAPin, kMuxAddrBPin, kMuxAddrCPin, kAdcSpeed);
    adc_cfg[1].InitSingle(kPot1Pin, kAdcSpeed);
    adc_cfg[2].InitSingle(kPot2Pin, kAdcSpeed);
    adc_cfg[3].InitSingle(kPot3Pin, kAdcSpeed);
    adc_cfg[4].InitSingle(kPot4Pin, kAdcSpeed);
    adc_cfg[5].InitSingle(kPot5Pin, kAdcSpeed);
    adc_cfg[6].InitSingle(kPot6Pin, kAdcSpeed);

    seed.adc.Init(adc_cfg, kNumAdcChannels, kAdcOvs);

    // --- Analog Controls ---
    // Again this is verbose and clumsy - would normally do a loopable configuration mapping
    constexpr float kPotSmoothTime = 0.02f;

    controls_[CTRL_VERB_DECAY].Init(
        seed.adc.GetMuxPtr(0, 0), kProcessRate, false, false, kPotSmoothTime);
    controls_[CTRL_FDBACK].Init(
        seed.adc.GetMuxPtr(0, 1), kProcessRate, false, false, kPotSmoothTime);
    controls_[CTRL_HIGH_PASS].Init(
        seed.adc.GetMuxPtr(0, 2), kProcessRate, false, false, kPotSmoothTime);
    controls_[CTRL_LOW_PASS].Init(
        seed.adc.GetMuxPtr(0, 3), kProcessRate, false, false, kPotSmoothTime);
    controls_[CTRL_FREQ].Init(
        seed.adc.GetMuxPtr(0, 4), kProcessRate, false, false, kPotSmoothTime);
    controls_[CTRL_ENV_LEN_A].Init(
        seed.adc.GetMuxPtr(0, 5), kProcessRate, false, false, kPotSmoothTime);
    controls_[CTRL_ENV_SHAPE_A].Init(
        seed.adc.GetMuxPtr(0, 6), kProcessRate, false, false, kPotSmoothTime);

    controls_[CTRL_VERB_SEND].Init(
        seed.adc.GetPtr(1), kProcessRate, false, false, kPotSmoothTime);
    controls_[CTRL_VERB_MIX].Init(
        seed.adc.GetPtr(2), kProcessRate, false, false, kPotSmoothTime);
    controls_[CTRL_LFO_RATE].Init(
        seed.adc.GetPtr(3), kProcessRate, false, false, kPotSmoothTime);
    controls_[CTRL_BODY].Init(
        seed.adc.GetPtr(4), kProcessRate, false, false, kPotSmoothTime);
    controls_[CTRL_ENV_LEN_B].Init(
        seed.adc.GetPtr(5), kProcessRate, false, false, kPotSmoothTime);
    controls_[CTRL_ENV_SHAPE_B].Init(
        seed.adc.GetPtr(6), kProcessRate, false, false, kPotSmoothTime);

    // --- SW controls ---

    
    GPIO::Config sw_cfg;
    sw_cfg.mode = GPIO::Mode::INPUT;
    sw_cfg.pull = GPIO::Pull::NOPULL;

    sw_cfg.pin = kSwPushPin;
    swPush_.Init(sw_cfg);

    sw_cfg.pin = kSw1APin;
    sw1A_.Init(sw_cfg);

    sw_cfg.pin = kSw1BPin;
    sw1B_.Init(sw_cfg);

    // --- UART MIDI ---
    MidiUartHandler::Config midi_cfg;
    midi_cfg.transport_config.periph = UartHandler::Config::Peripheral::USART_1;
    midi_cfg.transport_config.rx     = kMidiUartRxPin;
    midi_cfg.transport_config.tx     = kMidiUartTxPin;
    midi_uart.Init(midi_cfg);
    midi_uart.StartReceive();


    // -- DAC --
    // Setup for polling write currently-
    // Recommend using DMA for production
    DacHandle::Config config;
    config.chn        = DacHandle::Channel::BOTH;
    config.bitdepth   = DacHandle::BitDepth::BITS_12;
    config.mode       = DacHandle::Mode::POLLING;
    config.buff_state = DacHandle::BufferState::DISABLED;
    seed.dac.Init(config);
}

void Hardware::StartAdcs()
{
    seed.adc.Start();
}

void Hardware::ProcessAnalogControls()
{
    for(auto& control : controls_)
    {
        control.Process();
    }
}

float Hardware::GetAnalogControlValue(AnalogControlId id)
{
    // inset scaling for full range
    if(id >= CTRL_LAST)
        return 0.0f;
    float val
        = infrasonic::map(controls_[id].Value(), 0.05f, 0.93f, 0.0f, 1.0f);
    return infrasonic::unitclamp(val);
}

bool Hardware::GetSwPushState() { return !swPush_.Read(); }
bool Hardware::GetSw1AState()   { return !sw1A_.Read(); }
bool Hardware::GetSw1BState()   { return !sw1B_.Read(); }