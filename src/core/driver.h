#pragma once

#include <functional>

#include "nocopy.h"
#include "config.h"
#include "synclock.h"
#include "tempo.h"
#include "divider.h"

namespace synthux {
namespace audrey {

class Driver {
public:
  Driver();
  ~Driver() = default;

  void init();

  void set_on_tick(std::function<void()> on_tick) { _on_tick = on_tick; }

  void tick(const bool external_tick);

  void tap_tempo() { _tempo.tap(); }
  float tempo() { return _clock.tempo(); }

  void toggle_external_sync() { _clock.set_external_clock(!_clock.external_clock()); }
  bool is_external_sync() const { return _clock.external_clock(); }

private:
  NOCOPY(Driver)

  void _on_clock_tick(const bool external_tick);

  bleeptools::SynClock  _clock;
  bleeptools::Divider   _divider;
  Tempo                 _tempo;
  std::function<void()> _on_tick;
};

}
}
