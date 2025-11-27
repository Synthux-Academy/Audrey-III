#pragma once

#include "common.h"
#include "daisy_seed.h"
#include "ws2812.h"

namespace spotykach
{
class Hardware
{
  public:
    // LED indexes in order of chain
    static constexpr uint16_t kNumLedsPerRing = 32;

    enum LedId : uint16_t
    {
        LED_1,
        LED_2,
        LED_3,
        LED_4,
        LED_5,
        LED_6,

        // Reserved 32 LEDs starting at top of ring,
        // clockwise order - add desired offset (0 - 31)
        LED_RING_A,
        LED_RING_A_LAST = LED_RING_A + kNumLedsPerRing - 1,

        LED_7,
        LED_8,
        LED_9,
        LED_10,
        LED_11,
        LED_12,
        LED_13,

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

    Hardware()  = default;
    ~Hardware() = default;

    void Init(float sr, size_t blocksize);
    void StartAdcs();

    // Process the analog controls - do this in audiocallback,
    // it is not blocking
    void ProcessAnalogControls();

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


    // TODO: same as above, this is just quick code for testing - recommend
    //       implementing enumerated pad logic internal to hw class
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

    daisy::AnalogControl controls_[kNumAnalogControls];

    daisy::GPIO swPush_;
    daisy::GPIO sw1A_;
    daisy::GPIO sw1B_;


    Hardware(const Hardware& a)            = delete;
    Hardware& operator=(const Hardware& a) = delete;
};

} // namespace spotykach
