#pragma once

#include <functional>

#include "infrasonic.utils.h"
#include "daisy_seed.h"
#include "sr_165.h"
#include "ws2812.h"

namespace synthux {
class Hardware {
  public:
    // LED indexes in order of chain
    static constexpr uint16_t kNumLedsPerRing = 32;

    enum LedId : uint16_t
    {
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
        // Multiplexer
        CTRL_INPUT,
        CTRL_FDBACK,
        CTRL_VERB_DECAY,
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

    void ProcessPads();
    void SetOnPadTouch(std::function<void(uint16_t)> on_touch) { _on_pad_touch = on_touch; };
    void SetOnPadRelease(std::function<void(uint16_t)> on_release) { _on_pad_release = on_release; };

    uint32_t GetBootButtonHeldTime() const;

    // TODO: same as above, this is just quick code for testing - recommend
    //       implementing enumerated pad logic internal to hw class
    inline uint16_t GetMpr121TouchStates() { return 0;/*mpr121_.Touched();*/ }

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
    daisy::Mpr121I2C mpr121_;
    uint16_t mpr121_state_;
    std::function<void(uint16_t)> _on_pad_touch;
    std::function<void(uint16_t)> _on_pad_release;

    daisy::AnalogControl controls_[kNumAnalogControls];

    daisy::Switch swPush_;
    daisy::Switch boot_btn_;

    daisy::Switch _switch_a;
    daisy::Switch _switch_b;

    daisy::GPIO gate_in_;
    daisy::GPIO gate_out_;

    Hardware(const Hardware& a)            = delete;
    Hardware& operator=(const Hardware& a) = delete;
};

}; // namespace synthux
