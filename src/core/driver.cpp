#include "driver.h"
#include <functional>

#include "ppqn.h"
#include "mode.h"
#include "../expose.h"

using namespace spotykach;

Driver::Driver(Deck* deck_a, Deck* deck_b, Click& click):
_divider         { Divider(kPPQN) },
_deck            { { deck_a, deck_b } },
_click           { click },
_reset_count     { -1 }
{};

void Driver::init(const float sample_rate, const float buffer_size) {
    _clock.Init(5000, kPPQNExtern, kPPQN); //5000 mks => 200Hz (see Spotykach.cpp)

    using namespace std::placeholders;

    auto on_clock = std::bind(&Driver::_on_clock_tick, this, _1);
    _clock.SetTempo(_tempo.bpm());
    _clock.SetOnTick(on_clock);
};

void Driver::toggle_armed(Deck::Ref deck) {
    set_armed(!_deck[deck]->is_buf_armed(), deck);
};  

void Driver::set_armed(const bool on, Deck::Ref deck) {
    _deck[deck]->set_buf_armed(on);
    _toggle_clock();
};

void Driver::tick(const bool external_tick) {
    if (external_tick) _clock.Process(true);
    else _clock.Tick(); 
    _tempo.process();
    _clock.SetTempo(_tempo.bpm());
}

void Driver::toggle_play(Deck::Ref deck) {    
    _deck[deck]->toggle_play(_clock.IsRunning());
    _toggle_clock();
};

void Driver::reset() {
    _mutex_flip = false;
    _clock.Stop();
    _reset_count = -1;
    _click.reset();
};

void Driver::_on_clock_tick(const bool external_tick) { 
    if (external_tick) {
        if (++_reset_count == 16) _reset_count = 0;
        if (_reset_count == 0) {
            _divider.reset();
        }
    }

    auto deck_a = _deck[Deck::A];
    auto deck_b = _deck[Deck::B];

    auto tick = _divider.tick();
    static uint8_t tick_count = 1;
    if (tick && _on_tick && tick_count-- == 0) {
        _click.trigger();
        _on_tick();
        tick_count = 3;
    }

    deck_a->set_tempo(_clock.Tempo());
    deck_b->set_tempo(_clock.Tempo());

    deck_a->tick(tick);
    deck_b->tick(tick);
};

void Driver::_toggle_clock() {
    bool is_active = true;
    for (auto d: _deck) is_active = is_active || d->is_active();
    if (is_active && !_clock.IsRunning()) _clock.Run();
    else if (!is_active && _clock.IsRunning()) _clock.Stop();
}
