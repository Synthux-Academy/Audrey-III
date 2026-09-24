#include "hardware.h"
#include <algorithm>
#include <cmath>

using namespace daisy;
using namespace synthux;

namespace synthux {
static constexpr Pin kLEDDataPin = seed::D17;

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

static constexpr size_t kNumAdcChannels = 8; // 7 POTs + 1 Mux

} // namespace synthux

void Hardware::Init(float sr, size_t blocksize)
{
    const float kProcessRate = sr / blocksize;

    seed.Init(true);

    boot_btn_.Init(seed::D2, 0, Switch::TYPE_MOMENTARY, Switch::POLARITY_INVERTED, GPIO::Pull::NOPULL);

    _switch_a.Init(seed::D26, 0);
    _switch_b.Init(seed::D27, 0);

    // --- LEDs ---

    infrasonic::Ws2812::Config led_cfg;
    led_cfg.num_leds    = kNumLeds;
    led_cfg.tim_pin     = kLEDDataPin;
    led_cfg.tim_periph  = TimerHandle::Config::Peripheral::TIM_3;
    led_cfg.tim_channel = infrasonic::Ws2812::Config::CH4;
    leds.Init(led_cfg);
    // leds.SetBrightnessLimit(0.7f);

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

    seed.adc.Init(adc_cfg, kNumAdcChannels, kAdcOvs);

    // --- Analog Controls ---
    // Again this is verbose and clumsy - would normally do a loopable configuration mapping
    constexpr float kPotSmoothTime = 0.02f;

    controls_[CTRL_VERB_DECAY].Init(
        seed.adc.GetMuxPtr(0, 0), kProcessRate, false, false, kPotSmoothTime);
    controls_[CTRL_FDBACK].Init(
        seed.adc.GetMuxPtr(0, 1), kProcessRate, false, false, kPotSmoothTime);
    controls_[CTRL_INPUT].Init(
        seed.adc.GetMuxPtr(0, 2), kProcessRate, false, false, kPotSmoothTime);
    controls_[CTRL_VERB_SEND].Init(
        seed.adc.GetMuxPtr(0, 3), kProcessRate, false, false, kPotSmoothTime);
    controls_[CTRL_FREQ].Init(
        seed.adc.GetMuxPtr(0, 4), kProcessRate, false, false, kPotSmoothTime);
    controls_[CTRL_BODY].Init(
        seed.adc.GetMuxPtr(0, 5), kProcessRate, false, false, kPotSmoothTime);
    controls_[CTRL_HIGH_PASS].Init(
        seed.adc.GetMuxPtr(0, 6), kProcessRate, false, false, kPotSmoothTime);

    controls_[CTRL_LOW_PASS].Init(
        seed.adc.GetPtr(1), kProcessRate, false, false, kPotSmoothTime);
    controls_[CTRL_OUTPUT].Init(
        seed.adc.GetPtr(2), kProcessRate, false, false, kPotSmoothTime);
    controls_[CTRL_DLY_SEND].Init(
        seed.adc.GetPtr(3), kProcessRate, false, false, kPotSmoothTime);
    controls_[CTRL_DLY_SPEED].Init(
        seed.adc.GetPtr(4), kProcessRate, false, false, kPotSmoothTime);
    controls_[CTRL_DLY_REPS].Init(
        seed.adc.GetPtr(5), kProcessRate, false, false, kPotSmoothTime);
    controls_[CTRL_FADER].Init(
        seed.adc.GetPtr(6), kProcessRate, false, false, kPotSmoothTime);
    controls_[CTRL_PUMP].Init(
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
    midi_usb_cfg.transport_config.periph = MidiUsbTransport::Config::Periph::EXTERNAL;
    midi_usb.Init(midi_usb_cfg);
    midi_usb.StartReceive();
    #endif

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

void Hardware::ProcessDigitalControls()
{
    boot_btn_.Debounce();
    swPush_.Debounce();
    _switch_a.Debounce();
    _switch_b.Debounce();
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

void Hardware::_Mpr121Write(uint8_t reg, uint8_t val)
{
    uint8_t buf[2] = { reg, val };
    _pads_i2c.TransmitBlocking(kMpr121Addr, buf, 2, 10);
}

bool Hardware::_Mpr121ReadBurst(uint8_t start_reg, uint8_t* buffer, uint16_t size)
{
    if (_pads_i2c.TransmitBlocking(kMpr121Addr, &start_reg, 1, 10) != I2CHandle::Result::OK) {
        return false;
    }
    return _pads_i2c.ReceiveBlocking(kMpr121Addr, buffer, size, 10) == I2CHandle::Result::OK;
}

void Hardware::_InitPads()
{
    _pad_max_delta.fill(kDefaultPadMaxDelta);

    I2CHandle::Config i2c_cfg;
    i2c_cfg.periph         = I2CHandle::Config::Peripheral::I2C_1;
    i2c_cfg.mode           = I2CHandle::Config::Mode::I2C_MASTER;
    i2c_cfg.speed          = I2CHandle::Config::Speed::I2C_400KHZ;
    i2c_cfg.pin_config.scl = kI2CSclPin;
    i2c_cfg.pin_config.sda = kI2CSdaPin;
    _pads_i2c.Init(i2c_cfg);

    // Soft reset
    _Mpr121Write(0x80, 0x63);
    System::Delay(5);

    // Stop mode to configure registers
    _Mpr121Write(0x5E, 0x00);

    // Touch and Release thresholds for all 12 electrodes
    for (uint8_t i = 0; i < kNumPads; i++) {
        _Mpr121Write(0x41 + i * 2, 6); // ELEx Touch threshold
        _Mpr121Write(0x42 + i * 2, 3); // ELEx Release threshold
    }

    // Baseline Filter Configuration (NXP AN3891)
    // Rising baseline filter (quick recovery when finger releases)
    _Mpr121Write(0x2B, 0x01); // MHDR
    _Mpr121Write(0x2C, 0x01); // NHDR
    _Mpr121Write(0x2D, 0x0E); // NCLR
    _Mpr121Write(0x2E, 0x00); // FDLR

    // Falling baseline filter (slow adaptation prevents finger press from being absorbed)
    _Mpr121Write(0x2F, 0x01); // MHDF
    _Mpr121Write(0x30, 0x01); // NHDF
    _Mpr121Write(0x31, 0x10); // NCLF (16 consecutive samples)
    _Mpr121Write(0x32, 0x04); // FDLF

    // Touched baseline filter
    _Mpr121Write(0x33, 0x00); // NHDT
    _Mpr121Write(0x34, 0x00); // NCLT
    _Mpr121Write(0x35, 0x00); // FDLT

    // Debounce: 1 consecutive matching sample to confirm touch & release
    _Mpr121Write(0x5B, 0x11);

    // Analog Front-End (AFE) Configuration (NXP AN3889 / AN3890)
    // CONFIG1 (0x5C): FFI = 11 (34 filter iterations for maximum noise rejection), CDC = 16uA seed
    _Mpr121Write(0x5C, 0xD0);

    // CONFIG2 (0x5D): CDT = 1uS (0b010 in bits 7:5), SFI = 10 (10 samples in bits 4:3), ESI = 2ms (0b001 in bits 2:0)
    _Mpr121Write(0x5D, 0x51);

    // Auto-Configuration Registers (NXP AN3889)
    _Mpr121Write(0x7D, 200); // USL: Upper search limit
    _Mpr121Write(0x7E, 130); // LSL: Lower search limit
    _Mpr121Write(0x7F, 180); // TL: Target level

    _Mpr121Write(0x7B, 0xCB); // Auto-configuration control 0
    _Mpr121Write(0x7C, 0x00); // Auto-configuration control 1

    // Run mode: 12 electrodes enabled, baseline tracking active
    _Mpr121Write(0x5E, 0x8C);
    System::Delay(80);

    // Warm up baseline tracking so capacitance settles before handling touches
    for (int i = 0; i < 40; i++) {
        _ScanPads();
        System::Delay(3);
    }
}

void Hardware::RecalibratePads()
{
    _Mpr121Write(0x5E, 0x00);
    System::Delay(5);
    _Mpr121Write(0x5E, 0x8C);
    System::Delay(80);
    _pad_state = 0;
    _pad_pressure.fill(0.0f);
    _pad_velocity.fill(0.0f);
    _pad_debounce_cnt.fill(0);
    _pad_strike_window.fill(0);
    _pad_strike_peak_delta.fill(0);
    _pad_release_lockout.fill(0);
}

void Hardware::ProcessPads()
{
    // Strike window, debounce and smoothing are tuned in scans, keep scan rate steady
    auto now = System::GetNow();
    if (now - _pads_last_scan < kPadScanIntervalMs) return;
    _pads_last_scan = now;
    _ScanPads();
}

float Hardware::_PadStrikeVelocity(uint16_t pad) const
{
    auto effective_max = std::max(_pad_max_delta[pad] - 5.0f, 30.0f);
    auto norm = infrasonic::unitclamp(static_cast<float>(_pad_strike_peak_delta[pad] - 5) / effective_max);
    auto vel = 0.35f * norm + 0.65f * sqrtf(norm);
    return std::clamp(vel, 0.03f, 1.0f);
}

void Hardware::_ScanPads()
{
    uint8_t raw[42];
    if (!_Mpr121ReadBurst(0x00, raw, 42)) return;

    uint16_t raw_state = (static_cast<uint16_t>(raw[1] & 0x0F) << 8) | raw[0];

    for (uint16_t i = 0; i < kNumPads; i++) {
        uint16_t mask = 1 << i;
        bool raw_touched = (raw_state & mask) != 0;
        bool was_touched = (_pad_state & mask) != 0;
        bool state_changed = false;

        uint16_t filt = (static_cast<uint16_t>(raw[4 + i * 2 + 1] & 0x03) << 8) | raw[4 + i * 2];
        uint16_t base = static_cast<uint16_t>(raw[0x1E + i]) << 2;

        int32_t delta = std::max(static_cast<int32_t>(base) - static_cast<int32_t>(filt), int32_t { 0 });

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
            float target_p = 0.0f;
            if (delta >= 6) {
                auto effective_max = std::max(_pad_max_delta[i] - 5.0f, 30.0f);
                auto norm = infrasonic::unitclamp(static_cast<float>(delta - 5) / effective_max);
                target_p = norm * norm;
            }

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
                    if (_on_pad_touch) _on_pad_touch(i);
                }
            }

            _pad_pressure[i] += (0.0f - _pad_pressure[i]) * 0.40f;
            if (_pad_pressure[i] < 0.01f) _pad_pressure[i] = 0.0f;

            if (state_changed && !raw_touched) {
                _pad_pressure[i] = 0.0f;
                _pad_release_lockout[i] = 3;
                if (_on_pad_release) _on_pad_release(i);
            }
        }
    }
}
