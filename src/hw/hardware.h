#pragma once

#include "../common.h"
#include <functional>
#include "daisy_seed.h"
#include "ws2812.h"

namespace spotykach
{

class Hardware
{
  public:
    // LED indexes in order of chain
    static constexpr uint16_t kNumLedsPerRing = 32;

    enum LedId : uint16_t {
        LED_BODY,
        LED_ALT,
        LED_ENV_B,
        LED_LFO,
        LED_VERB_MIX,
        LED_VERB_SEND,

        // Reserved 32 LEDs starting at top of ring,
        // clockwise order - add desired offset (0 - 31)
        LED_RING_A,
        LED_RING_A_LAST = LED_RING_A + kNumLedsPerRing - 1,

        LED_VERB_DECAY,
        LED_FDBACK,
        LED_INPUT,
        LED_FREQ,
        LED_HIGH_PASS,
        LED_ENV_A,
        LED_LOW_PASS,

        LED_LAST
    };

    static constexpr size_t kNumLeds = LED_LAST;

    // Pots/sliders - these are on muxes
    enum AnalogControlId : uint16_t
    {
        // Multiplexer
        CTRL_VERB_DECAY,
        CTRL_FDBACK,
        CTRL_HIGH_PASS,
        CTRL_LOW_PASS,
        CTRL_FREQ,
        CTRL_ENV_LEN_A,
        CTRL_ENV_SHAPE_A,

        // non multiplexed
        CTRL_VERB_SEND,
        CTRL_VERB_MIX,
        CTRL_LFO_RATE,
        CTRL_BODY,
        CTRL_ENV_LEN_B,
        CTRL_ENV_SHAPE_B,

        CTRL_LAST
    };

    static constexpr size_t kNumAnalogControls = CTRL_LAST;

    enum class Pad: uint8_t {
        INPUT   = 2,
        LFO     = 3,
        ENV_A   = 11,
        PAD0    = 10,
        PAD1    = 9,
        PAD2    = 8,
        PAD3    = 7,
        PAD4    = 6,
        ALT     = 5,
        ENV_B   = 4,
    };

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

    // Process the pads.
    // This is a blocking call, don't do it in audiocallback
    void ProcessPads();

    inline void SetOnTouch(std::function<void(Pad)> on_touch) { _on_touch = on_touch; };
    inline void SetOnRelease(std::function<void(Pad)> on_release) { _on_release = on_release; };

    // Unipolar 0.0 - 1.0
    float GetAnalogControlValue(AnalogControlId id);

    // Adapter for direct use as PotMonitor Backend
    inline float GetPotValue(uint16_t pot_id)
    {
        return GetAnalogControlValue((AnalogControlId)pot_id);
    }

    bool GetSwPushState();
    bool GetSw1AState();
    bool GetSw1BState();

    uint32_t GetBootButtonHeldTime() const;

    inline uint16_t GetMpr121TouchStates() { return mpr121_.Touched(); }

    // Left public for easy direct handle access
    // but all core peripherals are initialized by this class
    daisy::DaisySeed seed;

    // Using device class directly, maybe easier
    // to wrap inside a helper for color/index management etc
    infrasonic::Ws2812 leds;

    daisy::MidiUartHandler midi_uart;

  private:

    daisy::Mpr121I2C mpr121_;
    uint16_t mpr121_state_;
    std::function<void(Pad pad)> _on_touch;
    std::function<void(Pad pad)> _on_release;

    daisy::Switch swPush_;
    daisy::Switch sw1A_;
    daisy::Switch sw1B_;

    daisy::Switch boot_btn_;

    daisy::AnalogControl controls_[kNumAnalogControls];

    Hardware(const Hardware& a)            = delete;
    Hardware& operator=(const Hardware& a) = delete;
};

} // namespace spotykach
