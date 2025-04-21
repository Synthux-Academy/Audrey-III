#pragma once

#ifndef SCHEDULER_H
#define SCHEDULER_H

#include <stdint.h>
#include <array>

#include "../nocopy.h"
#include "synclock.h"
#include "divider.h"
#include "deck.h"
#include "click.h"
#include "tempo.h"

namespace spotykach {

class Driver {
public:
    Driver(Deck* deck_a, Deck* deck_b, Click& click);
    ~Driver() {};

    void init(const float sample_rate, const float buffer_size);

    void toggle_play(const Deck::Ref deck);
    
    float tempo() { return _clock.Tempo(); }
    void tap() { _tempo.tap(); }
    void toggle_external_sync() { _clock.SetExternalClock(!_clock.ExternalClock()); }
    bool is_external_sync() const { return _clock.ExternalClock(); };

    void toggle_buffer_armed(Deck::Ref);
    void set_buffer_armed(const bool, Deck::Ref);

    void toggle_sequence_armed(Deck::Ref);
    void set_sequence_armed(const bool, Deck::Ref);

    void tick(const bool external_tick);
    
    void set_on_tick(std::function<void()> on_tick) { _on_tick = on_tick; }

private:
    NOCOPY(Driver)

    void _on_clock_tick(const bool external_tick);
    void _toggle_clock();
    
    SynClock    _clock;
    Divider     _divider;
    Click&      _click;
    Tempo       _tempo; 

    std::function<void()> _on_tick;
    std::array<Deck*, Deck::Count> _deck;

    int8_t _reset_count;
    int8_t _tick_count;
    bool _tap;
};

};

#endif
