#pragma once

#include <functional>
#include <array>

#include "infrasonic.utils.h"
#include "daisy_seed.h"
#include "sr_165.h"
#include "ws2812.h"

namespace synthux {
class Hardware {
  public:
    // LED indexes in order of chain
    static constexpr uint16_t kNumBoardLeds   = 8;
    static constexpr uint16_t kNumLedsPerRing = 32;

    enum LedId : uint16_t
    {
        // 8 LEDs on the main board, chain order D5, D8, D9, D10, D11, D13, D14, D16
        LED_BOARD,
        LED_BOARD_LAST = LED_BOARD + kNumBoardLeds - 1,

        // Reserved 32 LEDs starting at top of ring,
        // clockwise order - add desired offset (0 - 31)
        LED_RING_A,
        LED_RING_A_LAST = LED_RING_A + kNumLedsPerRing - 1,
        LED_LAST
    };

    static constexpr size_t kNumLeds = LED_LAST;

    // Pots/sliders - these are on muxes
    enum AnalogControlId : uint16_t
    {
        // Multiplexer. Audrey IV has no reverb decay knob (mux X0 and X7 are
        // tied to GND); the UI sets the decay to a fixed value instead.
        CTRL_INPUT,
        CTRL_FDBACK,
        CTRL_BODY,
        CTRL_HIGH_PASS,
        CTRL_VERB_SEND,
        CTRL_FREQ,

        // non multiplexed
        CTRL_PUMP,
        CTRL_LOW_PASS,
        CTRL_OUTPUT,
        CTRL_DLY_SPEED,
        CTRL_DLY_SEND,
        CTRL_DLY_REPS,
        CTRL_FADER,

        CTRL_LAST
    };

    static constexpr uint8_t kNumAnalogControls = CTRL_LAST;

    // Audrey IV faceplate: plate N = electrode ELE(N-1); ELE8-11 aren't connected
    static constexpr uint16_t kNumPads = 8;
    // How a plate's delta (baseline - filtered) turns into pressure 0..1:
    // ((delta - start) / (full - start)) ^ curve, clamped. Bring-up deltas:
    // idle 0, a whole finger pressed down 96-155; a touch counts from
    // kPadTouchThreshold. With hover, pressure also follows a finger that
    // isn't touching yet, so a start below the touch threshold senses it
    // above the plate.
    struct PadResponse {
        float start; // delta where pressure leaves 0
        float full;  // delta that maps to full pressure (and velocity)
        float curve; // above 1 needs a firmer press, below 1 rises early
        bool hover;  // pressure without a touch too
    };
    static constexpr PadResponse kDefaultPadResponse = { 8.0f, 80.0f, 1.0f, false };

    uint8_t mpr_res = 0;

    Hardware()  = default;
    ~Hardware() = default;

    void Init(float sr, size_t blocksize);
    void StartAdcs();

    // Process the analog controls - do this in audiocallback,
    // it is not blocking
    void ProcessAnalogControls();

    // Process the shift register etc.
    // This is a blocking call, don't do it in audiocallback
    void ProcessDigitalControls();

    // Unipolar 0.0 - 1.0
    float GetAnalogControlValue(AnalogControlId id);

    // Adapter for direct use as PotMonitor Backend
    inline float GetPotValue(uint16_t pot_id)
    {
        return GetAnalogControlValue((AnalogControlId)pot_id);
    }

    bool GetGateInputState();
    inline void SetGateOut(bool state) { gate_out_.Write(state); }

    bool GetSwPushState();

    // Blocking I2C read, internally rate limited to kPadScanIntervalMs.
    // About once a second also checks the MPR121 and sets it up again after a
    // reset (e.g. a static shock), or retries when the faceplate didn't answer.
    void ProcessPads();
    void RecalibratePads();
    void SetOnPadTouch(std::function<void(uint16_t)> on_touch) { _on_pad_touch = on_touch; };
    void SetOnPadRelease(std::function<void(uint16_t)> on_release) { _on_pad_release = on_release; };

    // Pad sensitivity, all plates
    void SetPadsResponse(const PadResponse& response) { _pad_response = response; }

    // 0.0 .. 1.0
    bool IsPadTouched(uint16_t pad) const { return (_pad_state & (1 << pad)) != 0; }
    float GetPadPressure(uint16_t pad) const { return pad < kNumPads ? _pad_pressure[pad] : 0.0f; }
    float GetPadVelocity(uint16_t pad) const { return pad < kNumPads ? _pad_velocity[pad] : 0.0f; }

    uint32_t GetBootButtonHeldTime() const;

    // Lowest brightness that still lights an LED under the current brightness
    // cap (the driver's 8-bit gamma turns anything below it off)
    float GetLedVisibleFloor() const { return 26.f / (255.f * _led_limit); }

    // TODO: same as above, this is just quick code for testing - recommend
    //       implementing enumerated pad logic internal to hw class
    inline uint16_t GetMpr121TouchStates() { return _pad_state; }

    inline bool GetSwitchA() const
    {
        return _switch_a.Pressed();
    }

    inline bool GetSwitchB() const
    {
        return _switch_b.Pressed();
    }

    // Left public for easy direct handle access
    // but all core peripherals are initialized by this class
    daisy::DaisySeed seed;

    // Using device class directly, maybe easier
    // to wrap inside a helper for color/index management etc
    infrasonic::Ws2812 leds;

    daisy::MidiUartHandler midi_uart;
    daisy::MidiUsbHandler midi_usb;

  private:
    static constexpr uint8_t kMpr121Addr = 0x5A;
    static constexpr uint32_t kPadScanIntervalMs = 4;
    static constexpr uint32_t kPadCheckIntervalMs = 1000;
    // Time for the baselines to settle after a (re)start before touches count
    static constexpr uint32_t kPadSettleMs = 200;

    // Touch / release thresholds, the same on every electrode. Tune from the
    // plate test numbers (bring-up: idle max 0, touched max 96-155).
    static constexpr uint8_t kPadTouchThreshold   = 12;
    static constexpr uint8_t kPadReleaseThreshold = 6;

    void _InitPads();
    bool _SetupPads();
    void _CheckPads();
    void _ReleasePads();
    void _ScanPads();
    void _LogPadEvents(uint16_t touched, uint16_t released) const;
    bool _Mpr121Write(uint8_t reg, uint8_t val);
    bool _Mpr121ReadBurst(uint8_t start_reg, uint8_t* buffer, uint16_t size);
    float _PadPressure(int32_t delta) const;
    float _PadStrikeVelocity(uint16_t pad) const;

    void SetLedLimitFromUsb();
    float _led_limit = 1.f;

    daisy::I2CHandle _pads_i2c;
    bool _pads_running = false;
    uint32_t _pads_ready_at = 0;
    uint32_t _pads_last_check = 0;
    uint32_t _pads_resets = 0;
    uint32_t _pads_last_scan = 0;
    uint16_t _pad_state = 0;
    PadResponse _pad_response = kDefaultPadResponse;
    std::array<float, kNumPads> _pad_pressure {};
    std::array<float, kNumPads> _pad_velocity {};
    std::array<uint8_t, kNumPads> _pad_debounce_cnt {};
    std::array<uint8_t, kNumPads> _pad_strike_window {};
    std::array<int32_t, kNumPads> _pad_strike_peak_delta {};
    std::array<uint8_t, kNumPads> _pad_release_lockout {};
    std::array<int32_t, kNumPads> _pad_delta {}; // last scan, for the log
    std::function<void(uint16_t)> _on_pad_touch;
    std::function<void(uint16_t)> _on_pad_release;

    daisy::AnalogControl controls_[kNumAnalogControls];

    daisy::Switch swPush_;
    daisy::Switch boot_btn_;

    daisy::Switch _switch_a;
    daisy::Switch _switch_b;

    daisy::GPIO gate_in_;
    daisy::GPIO gate_out_;
    daisy::GPIO led_enable_;

    Hardware(const Hardware& a)            = delete;
    Hardware& operator=(const Hardware& a) = delete;
};

}; // namespace synthux
