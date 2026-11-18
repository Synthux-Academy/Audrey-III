#include "hardware.h"
#include <algorithm>
#include <cmath>
#ifdef AUDREY_BOARD_CORE
#include "hw/core/core_board.h"
#endif
#ifdef AUDREY_BOARD_INTEGRATED
#include "hw/integrated/integrated_pins.h"
#endif

using namespace daisy;
using namespace synthux;

namespace synthux {
#if defined(AUDREY_BOARD_INTEGRATED)
// Audrey integrated board: every pin from the board's pin table
// (src/hw/integrated/integrated_pins.h). LED_EN belongs to the board class.
namespace pins = integrated::pins;
static constexpr Pin kLEDDataPin = pins::kLedData; // PC6, TIM3 CH1

static constexpr Pin kUsbCc1Pin = pins::kCc1;
static constexpr Pin kUsbCc2Pin = pins::kCc2;

// CC lines: 10k + 100n at the pin, settled 5 ms after power-up
static constexpr uint32_t kCcSettleMs = IntegratedSeed::kCcSettleMs;

static constexpr Pin kI2CSdaPin = pins::kI2cSda;
static constexpr Pin kI2CSclPin = pins::kI2cScl;

static constexpr Pin kMux1SignalPin = pins::kMuxOut;
static constexpr Pin kMuxAddrAPin   = pins::kMuxA;
static constexpr Pin kMuxAddrBPin   = pins::kMuxB;
static constexpr Pin kMuxAddrCPin   = pins::kMuxC;

// Same knob order as the Daisy board below, by RV reference
static constexpr Pin kPot1Pin = pins::kPotRv14; // LPF
static constexpr Pin kPot2Pin = pins::kPotRv15; // output volume
static constexpr Pin kPot3Pin = pins::kPotRv16; // delay send
static constexpr Pin kPot4Pin = pins::kPotRv18; // delay speed
static constexpr Pin kPot5Pin = pins::kPotRv19; // delay repeats
static constexpr Pin kPot6Pin = pins::kPotRv20; // fader
static constexpr Pin kPot7Pin = pins::kPotRv2;  // pump

static constexpr Pin kBootBtnPin = pins::kSw1;
static constexpr Pin kSwPushPin = pins::kSw2;
static constexpr Pin kClockInputPin = pins::kClkIn;   // polled, no interrupt
static constexpr Pin kClockOutputPin = pins::kClkOut;

static constexpr Pin kMidiUartRxPin = pins::kMidiRx;
static constexpr Pin kMidiUartTxPin = pins::kMidiTx;
#else
static constexpr Pin kLEDDataPin = seed::D17;
static constexpr Pin kLEDEnablePin = seed::D7; // U7 load switch, R125 keeps VLED off until set

// USB-C CC lines, to see how much current the source offers
static constexpr Pin kUsbCc1Pin = seed::A9;
static constexpr Pin kUsbCc2Pin = seed::A11;

// LEDs run from USB 5 V: 20% (~0.14 A) on a default USB port,
// 80% (~0.5 A) when the source offers 1.5 A or more. Never above 80%.
// (Integrated board: IntegratedSeed::LedCapFor, 80% on every source.)
static constexpr float kLedLimitUsbPort = 0.2f;
static constexpr float kLedLimitCharger = 0.8f;

#ifdef AUDREY_BOARD_CORE
// Audrey Core: CC2 (PA2) sits behind 100 kOhm with 100 nF at the pin, so it
// settles in 5 x 110 kOhm x 100 nF = 55 ms (SPEC 1.5, 2.1(b)). Read no earlier
// than this after any start (power-up, reset, or after the ROM loader, which
// drives PA2 high while it runs).
static constexpr uint32_t kCcSettleMs = 60;
#endif

static constexpr Pin kI2CSdaPin = seed::D12;
static constexpr Pin kI2CSclPin = seed::D11;

static constexpr Pin kMux1SignalPin = seed::A10;
static constexpr Pin kMuxAddrAPin   = seed::D8;
static constexpr Pin kMuxAddrBPin   = seed::D9;
static constexpr Pin kMuxAddrCPin   = seed::D10;

static constexpr Pin kPot1Pin = seed::A12;
static constexpr Pin kPot2Pin = seed::A8;
static constexpr Pin kPot3Pin = seed::A3;
static constexpr Pin kPot4Pin = seed::A4;
static constexpr Pin kPot5Pin = seed::A6;
static constexpr Pin kPot6Pin = seed::A7;
static constexpr Pin kPot7Pin = seed::A5;

static constexpr Pin kSwPushPin = seed::D32;
static constexpr Pin kClockInputPin = seed::D3;
static constexpr Pin kClockOutputPin = seed::D15;

static constexpr Pin kMidiUartRxPin = seed::D14;
static constexpr Pin kMidiUartTxPin = seed::D13;
#endif // AUDREY_BOARD_INTEGRATED

static constexpr size_t kNumAdcChannels = 10; // 7 POTs + 1 Mux + 2 USB CC
static constexpr size_t kAdcCc1         = 8;
static constexpr size_t kAdcCc2         = 9;

// MPR121 registers
static constexpr uint8_t kMprRegConfig2  = 0x5D;
static constexpr uint8_t kMprRegEcr      = 0x5E;
// CONFIG2 right after a soft reset
static constexpr uint8_t kMprConfig2Reset = 0x24;
// ECR run mode: baseline tracking active, ELE0-7 (the 8 plates) only
static constexpr uint8_t kMprEcrRun = 0x80 | Hardware::kNumPads;

} // namespace synthux

void Hardware::Init(float sr, size_t blocksize)
{
    const float kProcessRate = sr / blocksize;

    seed.Init(true);

#if defined(AUDREY_BOARD_INTEGRATED)
    boot_btn_.Init(kBootBtnPin, 0, Switch::TYPE_MOMENTARY, Switch::POLARITY_INVERTED, GPIO::Pull::NOPULL);
#else
    boot_btn_.Init(seed::D2, 0, Switch::TYPE_MOMENTARY, Switch::POLARITY_INVERTED, GPIO::Pull::NOPULL);
#endif

#if defined(AUDREY_BOARD_INTEGRATED)
    // No toggle switches on this board. PD11 (the Daisy's D26) is AMP_EN, driven
    // by the board class: nothing here may touch it.
#elif defined(AUDREY_BOARD_CORE)
    // D26/D27 (E3/D10) are the candidates for the next board's headphone-amp
    // enable (SPEC 2.3) and nothing reads them: leave PD11/PG9 in their reset
    // state (analog, no pull, no input buffer). G0-r2 S6, GF-r1 S5.
#else
    _switch_a.Init(seed::D26, 0);
    _switch_b.Init(seed::D27, 0);
#endif

    // --- LEDs ---

    infrasonic::Ws2812::Config led_cfg;
    led_cfg.num_leds    = kNumLeds;
    led_cfg.tim_pin     = kLEDDataPin;
    led_cfg.tim_periph  = TimerHandle::Config::Peripheral::TIM_3;
#if defined(AUDREY_BOARD_INTEGRATED)
    led_cfg.tim_channel = infrasonic::Ws2812::Config::CH1; // PC6 = TIM3_CH1
    leds.Init(led_cfg);
    // Default-USB cap until the CC lines are read (StartAdcs)
    _led_limit = IntegratedSeed::kLedCapUsbPort;
    leds.SetBrightnessLimit(_led_limit);
    // The LED rail takes about 2 s to discharge after power-off, and until then the
    // LEDs remember their last colours, showing them as soon as power returns. Send
    // black before LED power comes on, while they can't light, and until the rail is
    // up in case some LEDs missed it. leds.Init left the chain black; the driver
    // ignores Show while a frame is on its way.
    for(const uint32_t start = System::GetNow(); System::GetNow() - start < 5;)
        leds.Show();
    seed.SetLedPower(true);
    for(const uint32_t start = System::GetNow(); System::GetNow() - start < 30;)
        leds.Show();
#else
    led_cfg.tim_channel = infrasonic::Ws2812::Config::CH4;
    leds.Init(led_cfg);
    _led_limit = kLedLimitUsbPort; // raised in StartAdcs() if the source allows
    leds.SetBrightnessLimit(_led_limit);

    led_enable_.Init(kLEDEnablePin, GPIO::Mode::OUTPUT);
    led_enable_.Write(true);
#endif

    // --- GPIO - clk in/out ---

    GPIO::Config gpio_cfg;
    gpio_cfg.mode = GPIO::Mode::INPUT;
    gpio_cfg.pull = GPIO::Pull::NOPULL;

    gpio_cfg.pin = kClockInputPin;
    gate_in_.Init(gpio_cfg);

    gpio_cfg.mode = GPIO::Mode::OUTPUT;
    gpio_cfg.pin  = kClockOutputPin;
    gate_out_.Init(gpio_cfg);

    // --- MPR121 (I2C) ---

    _InitPads();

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
    adc_cfg[7].InitSingle(kPot7Pin, kAdcSpeed);
    adc_cfg[kAdcCc1].InitSingle(kUsbCc1Pin, kAdcSpeed);
    adc_cfg[kAdcCc2].InitSingle(kUsbCc2Pin, kAdcSpeed);

    seed.adc.Init(adc_cfg, kNumAdcChannels, kAdcOvs);

    // --- Analog Controls ---
    // Again this is verbose and clumsy - would normally do a loopable configuration mapping
    constexpr float kPotSmoothTime = 0.02f;

    // Audrey IV knobs (RVn = board reference). Mux X0 and X7 are GND.
    controls_[CTRL_FDBACK].Init( // RV7: feedback amount
        seed.adc.GetMuxPtr(0, 1), kProcessRate, false, false, kPotSmoothTime);
    controls_[CTRL_VERB_SEND].Init( // RV6: reverb
        seed.adc.GetMuxPtr(0, 2), kProcessRate, false, false, kPotSmoothTime);
    controls_[CTRL_INPUT].Init( // RV12: input feed
        seed.adc.GetMuxPtr(0, 3), kProcessRate, false, false, kPotSmoothTime);
    controls_[CTRL_FREQ].Init( // RV1: tune
        seed.adc.GetMuxPtr(0, 4), kProcessRate, false, false, kPotSmoothTime);
    controls_[CTRL_BODY].Init( // RV9: body
        seed.adc.GetMuxPtr(0, 5), kProcessRate, false, false, kPotSmoothTime);
    controls_[CTRL_HIGH_PASS].Init( // RV11: HPF
        seed.adc.GetMuxPtr(0, 6), kProcessRate, false, false, kPotSmoothTime);

    controls_[CTRL_LOW_PASS].Init( // RV14: LPF
        seed.adc.GetPtr(1), kProcessRate, false, false, kPotSmoothTime);
    controls_[CTRL_OUTPUT].Init( // RV15: output volume
        seed.adc.GetPtr(2), kProcessRate, false, false, kPotSmoothTime);
    controls_[CTRL_DLY_SEND].Init( // RV16: delay send
        seed.adc.GetPtr(3), kProcessRate, false, false, kPotSmoothTime);
    controls_[CTRL_DLY_SPEED].Init( // RV18: delay speed
        seed.adc.GetPtr(4), kProcessRate, false, false, kPotSmoothTime);
    controls_[CTRL_DLY_REPS].Init( // RV19: delay repeats
        seed.adc.GetPtr(5), kProcessRate, false, false, kPotSmoothTime);
    controls_[CTRL_FADER].Init( // RV20 (slide fader): envelope decay
        seed.adc.GetPtr(6), kProcessRate, false, false, kPotSmoothTime);
    controls_[CTRL_PUMP].Init( // RV2: pump
        seed.adc.GetPtr(7), kProcessRate, false, false, kPotSmoothTime);


    // --- SW controls ---

    swPush_.Init(kSwPushPin, 0, Switch::TYPE_MOMENTARY, Switch::POLARITY_INVERTED, GPIO::Pull::NOPULL);

    // --- UART MIDI ---
    MidiUartHandler::Config midi_cfg;
    midi_cfg.transport_config.periph = UartHandler::Config::Peripheral::USART_1;
    midi_cfg.transport_config.rx     = kMidiUartRxPin;
    midi_cfg.transport_config.tx     = kMidiUartTxPin;
    midi_uart.Init(midi_cfg);
    midi_uart.StartReceive();
    
    // --- USB MIDI ---
    #ifndef DEBUG
    MidiUsbHandler::Config midi_usb_cfg;
#ifdef AUDREY_BOARD_CORE
    // Audrey Core and the integrated board: USB is the MCU's internal
    // full-speed port (PA11/PA12)
    midi_usb_cfg.transport_config.periph = MidiUsbTransport::Config::Periph::INTERNAL;
    midi_usb.Init(midi_usb_cfg);
    core_board::UsbInternalNoVbus();
#else
    midi_usb_cfg.transport_config.periph = MidiUsbTransport::Config::Periph::EXTERNAL;
    midi_usb.Init(midi_usb_cfg);
#endif
    midi_usb.StartReceive();
    #endif

#ifndef AUDREY_BOARD_CORE
    // -- DAC --
    // Setup for polling write currently-
    // Recommend using DMA for production
    // (Not on Audrey Core: PA4/PA5 carry RV15 and RV20, and nothing writes the DAC.)
    DacHandle::Config config;
    config.chn        = DacHandle::Channel::BOTH;
    config.bitdepth   = DacHandle::BitDepth::BITS_12;
    config.mode       = DacHandle::Mode::POLLING;
    config.buff_state = DacHandle::BufferState::DISABLED;
    seed.dac.Init(config);
#endif
}

void Hardware::StartAdcs()
{
    seed.adc.Start();
    SetLedLimitFromUsb();
}

void Hardware::SetLedLimitFromUsb()
{
#ifdef AUDREY_BOARD_CORE
    while(System::GetNow() < kCcSettleMs) {}
#endif
    // Average a few readings; the CC lines are DC
    float cc1 = 0.f, cc2 = 0.f;
    for(int i = 0; i < 20; i++)
    {
        System::Delay(1);
        cc1 += seed.adc.GetFloat(kAdcCc1);
        cc2 += seed.adc.GetFloat(kAdcCc2);
    }
    // USB Type-C sink voltage on CC (5.1k Rd): default USB 0.25-0.61 V,
    // 1.5 A 0.70-1.16 V, 3 A 1.31-2.04 V. Only one CC line is driven.
#if defined(AUDREY_BOARD_INTEGRATED)
    // Same thresholds, in the board class (also used by the hardware test)
    _led_limit = IntegratedSeed::LedCapFor(
        IntegratedSeed::UsbOfferFromCc(cc1 * 3.3f / 20.f, cc2 * 3.3f / 20.f));
#else
    const float v = std::max(cc1, cc2) * 3.3f / 20.f;
    _led_limit = v >= 0.66f ? kLedLimitCharger : kLedLimitUsbPort;
#endif
    leds.SetBrightnessLimit(_led_limit);
}

void Hardware::ProcessAnalogControls()
{
    for(auto& control : controls_)
    {
        control.Process();
    }
}

void Hardware::ProcessDigitalControls()
{
    boot_btn_.Debounce();
    swPush_.Debounce();
#ifndef AUDREY_BOARD_CORE
    _switch_a.Debounce();
    _switch_b.Debounce();
#endif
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

uint32_t Hardware::GetBootButtonHeldTime() const
{
    return boot_btn_.TimeHeldMs();
}

bool Hardware::GetSwPushState()
{
    return swPush_.Pressed();
}

bool Hardware::GetGateInputState()
{
    return !gate_in_.Read();
}

// Pads (MPR121) ///////////////////////////////////////////////

bool Hardware::_Mpr121Write(uint8_t reg, uint8_t val)
{
    uint8_t buf[2] = { reg, val };
    return _pads_i2c.TransmitBlocking(kMpr121Addr, buf, 2, 10) == I2CHandle::Result::OK;
}

// Repeated start (register address, then read, no STOP in between). With a
// STOP in between, the MPR121 doesn't return the register that was asked for.
bool Hardware::_Mpr121ReadBurst(uint8_t start_reg, uint8_t* buffer, uint16_t size)
{
    return _pads_i2c.ReadDataAtAddress(kMpr121Addr, start_reg, 1, buffer, size, 10)
           == I2CHandle::Result::OK;
}

void Hardware::_InitPads()
{
    // No logging here: the log starts after Init.
    // Runs without pads if the faceplate doesn't answer; ProcessPads() retries.
    _pads_running    = _SetupPads();
    _pads_ready_at   = System::GetNow() + kPadSettleMs;
    _pads_last_check = System::GetNow();
}

bool Hardware::_SetupPads()
{
    I2CHandle::Config i2c_cfg;
    i2c_cfg.periph         = I2CHandle::Config::Peripheral::I2C_1;
    i2c_cfg.mode           = I2CHandle::Config::Mode::I2C_MASTER;
    i2c_cfg.speed          = I2CHandle::Config::Speed::I2C_400KHZ;
    i2c_cfg.pin_config.scl = kI2CSclPin;
    i2c_cfg.pin_config.sda = kI2CSdaPin;
    if (_pads_i2c.Init(i2c_cfg) != I2CHandle::Result::OK) return false;

    // Soft reset. Fails fast when the faceplate isn't plugged in (no ACK).
    if (!_Mpr121Write(0x80, 0x63)) return false;
    System::Delay(5);

    // Stop mode to configure registers
    uint8_t config2 = 0;
    bool ok = _Mpr121Write(kMprRegEcr, 0x00)
              && _Mpr121ReadBurst(kMprRegConfig2, &config2, 1)
              && config2 == kMprConfig2Reset;

    // Touch and Release thresholds for all 12 electrodes
    for (uint8_t i = 0; ok && i < 12; i++) {
        ok = _Mpr121Write(0x41 + i * 2, kPadTouchThreshold)      // ELEx Touch threshold
             && _Mpr121Write(0x42 + i * 2, kPadReleaseThreshold); // ELEx Release threshold
    }

    // Baseline Filter Configuration (NXP AN3891)
    // Rising baseline filter (quick recovery when finger releases)
    ok = ok && _Mpr121Write(0x2B, 0x01); // MHDR
    ok = ok && _Mpr121Write(0x2C, 0x01); // NHDR
    ok = ok && _Mpr121Write(0x2D, 0x0E); // NCLR
    ok = ok && _Mpr121Write(0x2E, 0x00); // FDLR

    // Falling baseline filter (slow adaptation prevents finger press from being absorbed)
    ok = ok && _Mpr121Write(0x2F, 0x01); // MHDF
    ok = ok && _Mpr121Write(0x30, 0x01); // NHDF
    ok = ok && _Mpr121Write(0x31, 0x10); // NCLF (16 consecutive samples)
    ok = ok && _Mpr121Write(0x32, 0x04); // FDLF

    // Touched baseline filter
    ok = ok && _Mpr121Write(0x33, 0x00); // NHDT
    ok = ok && _Mpr121Write(0x34, 0x00); // NCLT
    ok = ok && _Mpr121Write(0x35, 0x00); // FDLT

    // Debounce: 1 consecutive matching sample to confirm touch & release
    ok = ok && _Mpr121Write(0x5B, 0x11);

    // Analog Front-End (AFE) Configuration (NXP AN3889 / AN3890)
    // CONFIG1 (0x5C): FFI = 11 (34 filter iterations for maximum noise rejection), CDC = 16uA seed
    ok = ok && _Mpr121Write(0x5C, 0xD0);

    // CONFIG2 (0x5D): CDT = 1uS (0b010 in bits 7:5), SFI = 10 (10 samples in bits 4:3), ESI = 2ms (0b001 in bits 2:0)
    ok = ok && _Mpr121Write(kMprRegConfig2, 0x51);

    // Auto-Configuration Registers (NXP AN3889)
    ok = ok && _Mpr121Write(0x7D, 200); // USL: Upper search limit
    ok = ok && _Mpr121Write(0x7E, 130); // LSL: Lower search limit
    ok = ok && _Mpr121Write(0x7F, 180); // TL: Target level

    ok = ok && _Mpr121Write(0x7B, 0xCB); // Auto-configuration control 0
    ok = ok && _Mpr121Write(0x7C, 0x00); // Auto-configuration control 1

    // Run mode: the 8 plates, baseline tracking active. Read it back to be sure.
    uint8_t ecr = 0;
    return ok && _Mpr121Write(kMprRegEcr, kMprEcrRun)
           && _Mpr121ReadBurst(kMprRegEcr, &ecr, 1) && ecr == kMprEcrRun;
}

#ifdef AUDREY_BOARD_INTEGRATED
bool Hardware::ReadPadLevels(uint16_t (&levels)[kNumPads])
{
    if (!_pads_running || static_cast<int32_t>(System::GetNow() - _pads_ready_at) < 0) return false;
    uint8_t raw[kNumPads * 2]; // ELE0-7 filtered data, from 0x04, low byte first
    if (!_Mpr121ReadBurst(0x04, raw, sizeof(raw))) return false;
    for (uint16_t i = 0; i < kNumPads; i++)
        levels[i] = static_cast<uint16_t>((raw[i * 2 + 1] & 0x03) << 8) | raw[i * 2];
    return true;
}
#endif

void Hardware::RecalibratePads()
{
    _Mpr121Write(kMprRegEcr, 0x00);
    System::Delay(5);
    _Mpr121Write(kMprRegEcr, kMprEcrRun);
    System::Delay(80);
    _ReleasePads();
}

// Releases every pad whose touch was reported, so no note hangs, and clears the scan state
void Hardware::_ReleasePads()
{
    for (uint16_t i = 0; i < kNumPads; i++) {
        bool reported = (_pad_state & (1 << i)) && _pad_strike_window[i] == 0;
        if (reported && _on_pad_release) _on_pad_release(i);
    }
    _pad_state = 0;
    _pad_pressure.fill(0.0f);
    _pad_velocity.fill(0.0f);
    _pad_debounce_cnt.fill(0);
    _pad_strike_window.fill(0);
    _pad_strike_peak_delta.fill(0);
    _pad_release_lockout.fill(0);
}

void Hardware::_CheckPads()
{
    using infrasonic::Log;
    if (_pads_running) {
        // A reset (static shock, brown-out) clears ECR and stops sensing
        uint8_t ecr = 0;
        if (_Mpr121ReadBurst(kMprRegEcr, &ecr, 1) && (ecr & 0x0F) == kNumPads) return;
        _pads_resets++;
    }
    _ReleasePads();
    auto was_running = _pads_running;
    _pads_running    = _SetupPads();
    _pads_ready_at   = System::GetNow() + kPadSettleMs;
    if (_pads_running && !was_running) {
        Log::PrintLine("Pads: MPR121 running");
    }
    else if (!_pads_running && was_running) {
        Log::PrintLine("Pads: MPR121 not answering, retrying every second");
    }
}

void Hardware::ProcessPads()
{
    // Strike window, debounce and smoothing are tuned in scans, keep scan rate steady
    auto now = System::GetNow();
    if (now - _pads_last_scan < kPadScanIntervalMs) return;
    _pads_last_scan = now;

    if (now - _pads_last_check >= kPadCheckIntervalMs) {
        _pads_last_check = now;
        _CheckPads();
    }
    // Let the baselines settle after a (re)start before handling touches
    if (_pads_running && static_cast<int32_t>(now - _pads_ready_at) >= 0) _ScanPads();
}

float Hardware::_PadPressure(int32_t delta) const
{
    constexpr auto kRange = kPadPressureFull - kPadPressureStart;
    return infrasonic::unitclamp((static_cast<float>(delta) - kPadPressureStart) / kRange);
}

float Hardware::_PadStrikeVelocity(uint16_t pad) const
{
    auto norm = _PadPressure(_pad_strike_peak_delta[pad]);
    auto vel = 0.35f * norm + 0.65f * sqrtf(norm);
    return std::clamp(vel, 0.03f, 1.0f);
}

void Hardware::_ScanPads()
{
    uint8_t raw[42];
    if (!_Mpr121ReadBurst(0x00, raw, 42)) return;

    uint16_t raw_state = (static_cast<uint16_t>(raw[1] & 0x0F) << 8) | raw[0];
    uint16_t touch_events = 0, release_events = 0;

    for (uint16_t i = 0; i < kNumPads; i++) {
        uint16_t mask = 1 << i;
        bool raw_touched = (raw_state & mask) != 0;
        bool was_touched = (_pad_state & mask) != 0;
        bool state_changed = false;

        uint16_t filt = (static_cast<uint16_t>(raw[4 + i * 2 + 1] & 0x03) << 8) | raw[4 + i * 2];
        uint16_t base = static_cast<uint16_t>(raw[0x1E + i]) << 2;

        int32_t delta = std::max(static_cast<int32_t>(base) - static_cast<int32_t>(filt), int32_t { 0 });
        _pad_delta[i] = delta;

        // Anti-stuck guard: if measured delta has fallen below release threshold (< 3),
        // enforce raw_touched = false regardless of transient hardware register lag.
        if (delta < 3) raw_touched = false;

        if (_pad_release_lockout[i] > 0) _pad_release_lockout[i]--;

        if (raw_touched != was_touched) {
            if (raw_touched) {
                if (_pad_release_lockout[i] == 0) {
                    _pad_state |= mask;
                    state_changed = true;
                    _pad_debounce_cnt[i] = 0;
                    _pad_strike_window[i] = 4;
                    _pad_strike_peak_delta[i] = delta;
                }
            }
            else if (++_pad_debounce_cnt[i] >= 2) {
                _pad_debounce_cnt[i] = 0;
                _pad_state &= ~mask;
                state_changed = true;
            }
        }
        else {
            _pad_debounce_cnt[i] = 0;
        }

        if (_pad_state & mask) {
            const float target_p = _PadPressure(delta);
            if (_pad_strike_window[i] > 0) {
                // Track the strike peak for a few scans to measure velocity,
                // touch is reported once the peak has passed or the window closes
                _pad_strike_peak_delta[i] = std::max(_pad_strike_peak_delta[i], delta);
                _pad_pressure[i] = target_p;
                _pad_strike_window[i]--;

                bool peak_passed = _pad_strike_peak_delta[i] > 30 && delta < _pad_strike_peak_delta[i] - 12;
                if (_pad_strike_window[i] == 0 || peak_passed) {
                    _pad_strike_window[i] = 0;
                    _pad_velocity[i] = _PadStrikeVelocity(i);
                    touch_events |= mask;
                    if (_on_pad_touch) _on_pad_touch(i);
                }
            }
            else {
                _pad_pressure[i] += (target_p - _pad_pressure[i]) * 0.40f;
            }
        }
        else {
            // Quick tap released before strike window closed - still report it
            if (_pad_strike_window[i] > 0) {
                _pad_strike_window[i] = 0;
                if (_pad_strike_peak_delta[i] >= 6 && _pad_release_lockout[i] == 0) {
                    _pad_velocity[i] = _PadStrikeVelocity(i);
                    _pad_pressure[i] = 0.0f;
                    touch_events |= mask;
                    if (_on_pad_touch) _on_pad_touch(i);
                }
            }

            _pad_pressure[i] += (0.0f - _pad_pressure[i]) * 0.40f;
            if (_pad_pressure[i] < 0.01f) _pad_pressure[i] = 0.0f;

            if (state_changed && !raw_touched) {
                _pad_pressure[i] = 0.0f;
                _pad_release_lockout[i] = 3;
                release_events |= mask;
                if (_on_pad_release) _on_pad_release(i);
            }
        }
    }
    // if (touch_events | release_events) _LogPadEvents(touch_events, release_events);
}

// One line per scan with events: which electrodes were reported touched or
// released, and every electrode's delta (baseline - filtered) at that moment
void Hardware::_LogPadEvents(uint16_t touched, uint16_t released) const
{
    // Fits all 8 plates with 4-digit deltas (158 chars); a longer line is cut
    // off, never written past the buffer
    char line[160];
    size_t len = 0;
    auto append = [&](const char* fmt, auto... args) {
        if (len >= sizeof(line) - 1) return;
        const int n = snprintf(line + len, sizeof(line) - len, fmt, args...);
        if (n > 0) len = std::min(len + static_cast<size_t>(n), sizeof(line) - 1);
    };
    append("Pads:");
    for (uint16_t i = 0; i < kNumPads; i++) {
        if (touched & (1 << i)) append(" touch ELE%u", i);
        if (released & (1 << i)) append(" release ELE%u", i);
    }
    append(" | deltas");
    for (uint16_t i = 0; i < kNumPads; i++) {
        append(" %ld", static_cast<long>(_pad_delta[i]));
    }
    infrasonic::Log::PrintLine("%s", line);
}
