#include "driver.h"

using namespace synthux::audrey;
using namespace bleeptools;

Driver::Driver():
_divider { Divider(kPPQN, Every::_4th) }
{};

void Driver::init()
{
    using namespace std::placeholders;
    auto on_clock = std::bind(&Driver::_on_clock_tick, this, _1);
    _clock.init(2000, kPPQN);
    _clock.set_tempo(_tempo.bpm());
    _clock.set_on_tick(on_clock);
    _clock.run();
};

void Driver::tick(const bool external_tick)
{
    _clock.tick(external_tick);
    _tempo.process();
    _clock.set_tempo(_tempo.bpm());
};

void Driver::_on_clock_tick(const bool external_tick)
{
    if (_divider.tick() && _on_tick) _on_tick();
};
