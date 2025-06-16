#pragma once

#include <daisy_seed.h>
#include <functional>
#include "ui/color.h"
#include "../common.h"
#include "nocopy.h"
#include "hardware.h"

namespace spotykach {

class Tester
{
  public:
    Tester(Hardware&);
    ~Tester() = default;

    bool ShouldTest();

    void Run(std::function<void()> on_finish);
    void Process();

    void SetOnFinish(std::function<void()>&& on_finish) {
      _on_finish = on_finish;
    }

    void ProcessAudio(daisy::AudioHandle::InputBuffer  in,
                      daisy::AudioHandle::OutputBuffer out,
                      size_t                    size);

    inline float CVOut() const { return _cv_out; }
    
    inline bool IsRunning() const { return _is_running; }

  private:
    NOCOPY(Tester)

    enum class SDCardTestState: uint8_t {
      idle,
      write_queued,
      write,
      read_queued,
      read,
      failed,
      done
    };

    std::function<void()> _on_finish;

    Hardware&       _hw;
    daisy::StopwatchTimer led_timer;
    daisy::StopwatchTimer midi_timer;

    daisy::UiEventQueue ui_queue;

    daisy::PotMonitor<Hardware, Hardware::kNumAnalogControls> pot_monitor;

    uint16_t last_pot_moved_a;
    uint16_t last_pot_moved_b;

    bool    test_note_on;
    bool    midi_in_note_on;
    uint8_t midi_in_nn;

    float _cv_out;

    bool _is_running;

    daisysp::Oscillator osc[8];

    void processUIQueue();
    void processMidi();

    void drawRainbowRoad();
    void drawTestState();

    SDCardTestState _card_state;
    void testWrite();
    void testRead();
};
};
