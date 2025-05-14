#include "driver.h"
#include <functional>

#include "ppqn.h"
#include "mode.h"
#include "../expose.h"

using namespace spotykach;

Driver::Driver(Deck* deck_a, Deck* deck_b, Click& click):
_divider         { Divider(kPPQN) },
_click           { click },
_deck            { { deck_a, deck_b } },
_reset_count     { -1 },
_tap             { false }
{};

void Driver::init(const float sample_rate, const float buffer_size) 
{
    _clock.Init(5000, kPPQNExtern, kPPQN); //5000 mks => 200Hz (see Spotykach.cpp)

    using namespace std::placeholders;

    auto on_clock = std::bind(&Driver::_on_clock_tick, this, _1);
    _clock.SetTempo(_tempo.bpm());
    _clock.SetOnTick(on_clock);
};

void Driver::toggle_external_sync() 
{ 
    _clock.SetExternalClock(!_clock.ExternalClock()); 
    if (_clock.ExternalClock()) _clock.Run();
    else _clock.Stop();
}

void Driver::toggle_buffer_armed(Deck::Ref ref) 
{
    set_buffer_armed(!_deck[ref]->is_buf_armed(), ref);
};  

void Driver::set_buffer_armed(const bool on, Deck::Ref ref) 
{
    _deck[ref]->set_buf_armed(on);
    _toggle_clock();
};

void Driver::toggle_sequence_armed(Deck::Ref ref) 
{
    set_sequence_armed(!_deck[ref]->track().is_recording(), ref);
};

void Driver::set_sequence_armed(const bool on, Deck::Ref ref) 
{
    _deck[ref]->track().set_recording(on);
    _toggle_clock();
};

void Driver::tick(const bool external_tick) 
{
    if (external_tick) _clock.Process(true);
    else _clock.Tick(); 
    _tempo.process();
    _clock.SetTempo(_tempo.bpm());
};

void Driver::toggle_play(Deck::Ref deck) {    
    _deck[deck]->toggle_play(_clock.IsRunning());
    _toggle_clock();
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

    volatile auto tick = _divider.tick();
    if (tick && _on_tick && _tick_count-- == 0) {
        _click.trigger();
        _on_tick();
        _tick_count = 3;
    }   

    deck_a->set_tempo(_clock.Tempo());
    deck_b->set_tempo(_clock.Tempo());

    deck_a->tick(tick);
    deck_b->tick(tick);
};

void Driver::_toggle_clock() {
    bool is_active = false;
    for (auto d: _deck) { 
        is_active = is_active || d->is_active(); 
    }
    if (is_active && !_clock.IsRunning()) { 
        _tick_count = 0;
        _clock.Run(); 
    }
    else if (!is_active && _clock.IsRunning()) { 
        _clock.Stop(); 
        _click.reset();
        _divider.reset();
        _reset_count = -1;
    }
};
