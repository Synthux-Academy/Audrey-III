#include "core.ui.h"

#include "expose.h"

using namespace spotykach;
using namespace infrasonic;
using namespace daisy;

int16_t _flip(const uint16_t value) { 
    return std::clamp(255 - value / 248, 0, 255); 
}

CoreUI::CoreUI(Hardware& hw, Core& core):
_hw     { hw },
_core   { core }
{};

void CoreUI::init() {
    _hw.StartAdcs();

    _led_timer.Init();
    _midi_timer.Init();
    _blink_timer.Init();
    _rotate_play_timer.Init();
    _play_inc_a = 15;
    _play_inc_b = 15;

    _hold_clear_a.init();
    _hold_clear_b.init();

    _test_note_on = false;

    _deck_a_mix.Set(.5f);
    _deck_b_mix.Set(.5f);

    _deck_a_feedback.Set(.3f);
    _deck_b_feedback.Set(.3f);
    
    _click_mix.Set(0.f);

    _pot_monitor.Init(_ui_queue, _hw, 500, 0.005f, 0.002f);
    _last_pot_moved_a = 0;
    _last_pot_moved_b = 0;

    using namespace std::placeholders;
    auto on_touch = std::bind(&CoreUI::_on_pad_touch, this, _1);
    auto on_release = std::bind(&CoreUI::_on_pad_release, this, _1);
    _hw.SetOnTouch(on_touch);
    _hw.SetOnRelease(on_release);

    auto on_tick = std::bind(&CoreUI::_on_tick, this);
    _core.driver().set_on_tick(on_tick);
};

void CoreUI::process() 
{
    _hw.ProcessDigitalControls();
    _pot_monitor.Process();
    _hw.ProcessPads();
    _process_ui_queue();
    _process_midi();
    _process_switches();
    
    // Every 500ms toggle MIDI note out and gate outs
    if(_midi_timer.HasPassedMs(500))
    {
        _midi_timer.Restart();
        _test_note_on = !_test_note_on;
        if(_test_note_on)
        {
            _hw.midi_uart.EnqueueMessage(MidiTxMessage::NoteOn(0, 60, 127));
        }
        else
        {
            _hw.midi_uart.EnqueueMessage(MidiTxMessage::NoteOff(0, 60, 64));
        }
        _hw.SetGateOutA(_test_note_on);
        _hw.SetGateOutB(_test_note_on);
    }

    // Modified libDaisy MIDI handlers require explicit call to transmit
    // enqueued messages instead of blocking every time a message is sent
    _hw.midi_uart.TransmitEnqueuedMessages();

    if (_hold_clear_a.process()) {
        _hold_clear_a.end();
        _core.deck(Deck::A).clear_sequence();
    }

    if (_hold_clear_b.process()) {
        _hold_clear_b.end();
        _core.deck(Deck::B).clear_sequence();
    }

    _hold_click_mix.process();
    _core.set_click_mix(_click_mix.Value());
    _core.deck(Deck::A).set_inout_mix(_deck_a_mix.Value()); 
    _core.deck(Deck::A).set_feedback(_deck_a_feedback.Value());

    _core.deck(Deck::B).set_inout_mix(_deck_b_mix.Value());
    _core.deck(Deck::B).set_feedback(_deck_b_feedback.Value());

    // The LED refresh should run at least 200Hz for temporal dithering,
    // but faster is better
    if(_led_timer.HasPassedMs(2))
    {
        _led_timer.Restart();
        _hw.leds.Clear();

        // uncomment this and comment out drawTestState()
        // for rainbow cycle on all LEDs
        // drawRainbowRoad();
        _show_leds();

        _hw.leds.Show();
    }
};

void CoreUI::read_cv() {
    auto pos_size_mod_a = _hw.GetControlVoltageValue(Hardware::CV_SIZE_POS_A);
    auto speed_mod_a = _hw.GetControlVoltageValue(Hardware::CV_V_OCT_A);
    auto mix_mod_a = _hw.GetControlVoltageValue(Hardware::CV_MIX_A);
    auto& deck_a = _core.deck(Deck::A);
    deck_a.inout_mix_mod_in(mix_mod_a);
    deck_a.length_mod_in(pos_size_mod_a);
    deck_a.slices().pitch_speed_mod_in(speed_mod_a);
    deck_a.slices().start_mod_in(pos_size_mod_a);

    auto pos_size_mod_b = _hw.GetControlVoltageValue(Hardware::CV_SIZE_POS_B);
    auto speed_mod_b = _hw.GetControlVoltageValue(Hardware::CV_V_OCT_B);
    auto mix_mod_b = _hw.GetControlVoltageValue(Hardware::CV_MIX_B);
    auto& deck_b = _core.deck(Deck::B);
    deck_b.inout_mix_mod_in(mix_mod_b);
    deck_b.length_mod_in(pos_size_mod_b);
    deck_b.slices().start_mod_in(pos_size_mod_b);
    deck_b.slices().pitch_speed_mod_in(speed_mod_b);

    auto mix_mod = _hw.GetControlVoltageValue(Hardware::CV_SPOTYKACH);
    _core.mix_mod_in(mix_mod);
}

void CoreUI::_process_ui_queue()
{
    auto& deck_a = _core.deck(Deck::A); 
    auto& deck_b = _core.deck(Deck::B);

    while(!_ui_queue.IsQueueEmpty())
    {
        auto event = _ui_queue.GetAndRemoveNextEvent();
        if (event.type == UiEventQueue::Event::EventType::potMoved) {
            auto val = event.asPotMoved.newPosition;
            switch (event.asPotMoved.id) {
                // DECK A //////////////////////////////////////
                case Hardware::CTRL_SOS_A: 
                    _click_mix.Process(val, _hold_click_mix.passed());
                    _deck_a_mix.Process(val, !_hold_click_mix.passed() && !_is_alt_touched);
                    _deck_a_feedback.Process(val, _is_alt_touched);
                    break;

                case Hardware::CTRL_SIZE_A:
                    deck_a.set_length(val);
                    break;

                case Hardware::CTRL_POS_A:
                    if (deck_a.mode() == Mode::Drift) {
                        deck_a.drifter().set_drift(val);
                    }
                    else deck_a.slices().set_start(val);
                    break;

                case Hardware::CTRL_ENV_A: 
                    deck_a.slices().set_shape(val);
                    break;

                case Hardware::CTRL_PITCH_A:
                    if (deck_a.mode() == Mode::Slice) deck_a.slices().set_pitch(val);
                    else _middle_pitch_a = deck_a.slices().set_speed(val);
                    break;

                case Hardware::CTRL_MODFREQ_A: 
                    _core.set_lfo_a_freq_norm(val);
                    break;

                case Hardware::CTRL_MOD_AMT_A: 
                    _core.set_lfo_a_amp_norm(val);
                    break;

                // DECK B //////////////////////////////////////
                case Hardware::CTRL_SOS_B:
                    _deck_b_mix.Process(val, !_is_alt_touched);
                    _deck_b_feedback.Process(val, _is_alt_touched);
                    break;

                case Hardware::CTRL_SIZE_B: 
                    deck_b.set_length(val);
                    break;

                case Hardware::CTRL_POS_B: 
                    if (deck_b.mode() == Mode::Drift) {
                        deck_b.drifter().set_drift(val);
                    }
                    else deck_b.slices().set_start(val, _is_alt_touched);
                    break;

                case Hardware::CTRL_ENV_B: 
                    deck_b.slices().set_shape(val);
                    break;
                
                case Hardware::CTRL_PITCH_B:
                    if (deck_b.mode() == Mode::Slice) deck_b.slices().set_pitch(val);
                    else _middle_pitch_b = deck_b.slices().set_speed(val);
                    break;

                case Hardware::CTRL_MODFREQ_B: 
                    _core.set_lfo_b_freq_norm(val);
                    break;

                case Hardware::CTRL_MOD_AMT_B: 
                    _core.set_lfo_b_amp_norm(val);
                    break;

                case Hardware::CTRL_SPOTYKACH:
                    _core.set_mix(val);
                    break;
            }

            //LEDs
            if (event.asPotMoved.id <= Hardware::CTRL_ENV_A)
                _last_pot_moved_a = event.asPotMoved.id;
            else if (event.asPotMoved.id <= Hardware::CTRL_ENV_B)
                _last_pot_moved_b = event.asPotMoved.id;
        }
    }
}

void CoreUI::_process_midi()
{
    _hw.midi_uart.Listen();
    while(_hw.midi_uart.HasEvents())
    {
        auto event = _hw.midi_uart.PopEvent();
        switch(event.type)
        {
            case MidiMessageType::NoteOn:
                _midi_in_note_on = true;
                _midi_in_nn      = event.AsNoteOn().note;
                break;

            case MidiMessageType::NoteOff:
                if(event.AsNoteOff().note == _midi_in_nn) {
                    _midi_in_note_on = false;
                }
                break;

            default: break;
        }
    }
}

void CoreUI::_process_switches() 
{
    auto& deck_a = _core.deck(Deck::A);
    auto& deck_b = _core.deck(Deck::B);

    // If boot button held for 3s, reset into bootloader mode for update
    if (_hw.GetBootButtonHeldTime() >= 3000)
    {
        System::ResetToBootloader(System::BootloaderMode::DAISY_INFINITE_TIMEOUT);
    }

    // construct into 8-bit set from inverted bitmask state
    // (all inputs are inverted due to pullups)
    std::bitset<8> sr1 = ~_hw.GetShiftRegState(0);
    std::bitset<8> sr2 = ~_hw.GetShiftRegState(1);

    // Mode A/B/C switch (mutex)
    if(sr1.test(2)) _core.set_route(Route::GenerativeStereo);
    else if(sr1.test(3)) _core.set_route(Route::DoubleMono);
    else _core.set_route(Route::Stereo);

    // Mod A Type switch
    if(sr1.test(0)) _core.set_lfo_a_type(LFO::Type::square); //square 
    else if(sr1.test(1)) _core.set_lfo_a_type(LFO::Type::follow); //follow
    else _core.set_lfo_a_type(LFO::Type::random);

    // Mode A switch
    if(sr1.test(6))         deck_a.set_mode(Mode::Slice); //Drift
    else if(sr1.test(7))    deck_a.set_mode(Mode::Loop);
    else                    deck_a.set_mode(Mode::Slice);

    // Size/Pos A switch
    deck_a.slices().set_start_mod_on(sr1.test(5) || !sr1.test(4));
    deck_a.set_length_mod_on(sr1.test(4) || !sr1.test(5));

    // Mod B Type switch
    if(sr2.test(4)) _core.set_lfo_b_type(LFO::Type::saw); //saw
    else if(sr2.test(5)) _core.set_lfo_b_type(LFO::Type::follow); //follow
    else _core.set_lfo_b_type(LFO::Type::sine); //sine

    // Mode B switch
    if(sr2.test(2))         deck_b.set_mode(Mode::Slice); //Drift
    else if(sr2.test(3))    deck_b.set_mode(Mode::Loop);
    else                    deck_b.set_mode(Mode::Slice);

    // Size/Pos B switch
    deck_b.slices().set_start_mod_on(sr2.test(1) || !sr2.test(0));
    deck_b.set_length_mod_on(sr2.test(0) || !sr2.test(1));

    // Manual tempo tap switch
    if(sr2.test(6)) {
        if (_was_tapped) return;
        _was_tapped = true;
        if (_is_alt_touched) {
            _core.driver().toggle_external_sync();
        }
        else {
            _core.driver().tap();
            if (!_hold_click_mix.is_holding()) {
                _hold_click_mix.begin();
            }
        }
    }
    else {
        _was_tapped = false;
        _hold_click_mix.end();
    }
}

void CoreUI::show_rec() {
    static auto led_count = 0;
    if (_led_on) {
        led_count ++;
        if (led_count == 10) {
            _led_on = false;
            led_count = 0;
        }
    }
}

void CoreUI::_show_leds() 
{
    // --- Gate I/O ---
    // if(_hw.GetClockInputState())
    // {
    //     _hw.leds.Set(Hardware::LED_CLOCK_IN, 0xff0000, 1.0f);
    // }
    // if(_hw.GetGateInputAState())
    // {
    //     _hw.leds.Set(Hardware::LED_GATE_OUT_A, 0xff0000, 1.0f);
    // }
    // if(_hw.GetGateInputBState())
    // {
    //     _hw.leds.Set(Hardware::LED_GATE_OUT_B, 0xff0000, 1.0f);
    // }

    // --- Switches (Shift registers) ---

    // construct into 8-bit set from inverted bitmask state
    // (all inputs are inverted due to pullups)
    // std::bitset<8> sr1 = ~_hw.GetShiftRegState(0);
    // std::bitset<8> sr2 = ~_hw.GetShiftRegState(1);

    // Mod A Type switch
    // if(sr1.test(0))
    // {
    //     _hw.leds.Set(Hardware::LED_CYCLE_A, 0x00ff00, 1.0f); //square
    // }
    // else if(sr1.test(1))
    // {
    //     _hw.leds.Set(Hardware::LED_CYCLE_A, 0x0000ff, 1.0f); //follow
    // }
    // else
    // {
    //     _hw.leds.Set(Hardware::LED_CYCLE_A, 0xff0000, 1.0f); //S&H
    // }

    // Mode A switch
    // if(sr1.test(6))
    // {
    //     _hw.leds.Set(Hardware::LED_ORBIT_A, 0x00ff00, 1.0f); //delay
    // }
    // else if(sr1.test(7))
    // {
    //     _hw.leds.Set(Hardware::LED_ORBIT_A, 0x0000ff, 1.0f); //loop
    // }
    // else
    // {
    //     _hw.leds.Set(Hardware::LED_ORBIT_A, 0xff0000, 1.0f); //slice
    // }

    // Size/Pos A switch
    // if(sr1.test(4))
    // {
    //     _hw.leds.Set(Hardware::LED_MOD_A, 0x00ff00, 1.0f);
    // }
    // else if(sr1.test(5))
    // {
    //     _hw.leds.Set(Hardware::LED_MOD_A, 0x0000ff, 1.0f);
    // }
    // else
    // {
    //     _hw.leds.Set(Hardware::LED_MOD_A, 0xff0000, 1.0f);
    // }

    // Mod B Type switch
    // if(sr2.test(4))
    // {
    //     _hw.leds.Set(Hardware::LED_CYCLE_B, 0x00ff00, 1.0f); //saw
    // }
    // else if(sr2.test(5))
    // {
    //     _hw.leds.Set(Hardware::LED_CYCLE_B, 0x0000ff, 1.0f); //follow
    // }
    // else
    // {
    //     _hw.leds.Set(Hardware::LED_CYCLE_B, 0xff0000, 1.0f); //sine
    // }

    // Mode B switch
    // if(sr2.test(2))
    // {
    //     _hw.leds.Set(Hardware::LED_ORBIT_B, 0x00ff00, 1.0f); //delay
    // }
    // else if(sr2.test(3))
    // {
    //     _hw.leds.Set(Hardware::LED_ORBIT_B, 0x0000ff, 1.0f); //slice
    // }
    // else
    // {
    //     _hw.leds.Set(Hardware::LED_ORBIT_B, 0xff0000, 1.0f); //loop
    // }

    // Size/Pos B switch
    // if(sr2.test(0))
    // {
    //     _hw.leds.Set(Hardware::LED_MOD_B, 0x00ff00, 1.0f);
    // }
    // else if(sr2.test(1))
    // {
    //     _hw.leds.Set(Hardware::LED_MOD_B, 0x0000ff, 1.0f);
    // }
    // else
    // {
    //     _hw.leds.Set(Hardware::LED_MOD_B, 0xff0000, 1.0f);
    // }

    int mode_color_a;
    switch (_core.deck(Deck::A).mode()) {
        case Mode::Slice: mode_color_a = kSliceColor; break;
        case Mode::Drift: mode_color_a = kDriftColor; break;
        default: mode_color_a = kReelColor; break;
    }
    _hw.leds.Set(Hardware::LED_ORBIT_A, mode_color_a, 0.25f);
    _hw.leds.Set(Hardware::LED_DRIFT_A, mode_color_a, 0.25f);
    _hw.leds.Set(Hardware::LED_GATE_OUT_A, mode_color_a, 0.25f);
    _hw.leds.Set(Hardware::LED_SPOTY_SLIDER_A, 0xffffff, 1.f - _core.mix());
    
    _hw.leds.Set(Hardware::LED_CYCLE_A, mode_color_a, _lfo_a);

    int mode_color_b;
    switch (_core.deck(Deck::B).mode()) {
        case Mode::Slice: mode_color_b = kSliceColor; break;
        case Mode::Drift: mode_color_b = kDriftColor; break;
        default: mode_color_b = kReelColor; break;
    }
    _hw.leds.Set(Hardware::LED_ORBIT_B, mode_color_b, 0.25f);
    _hw.leds.Set(Hardware::LED_DRIFT_B, mode_color_b, 0.25f);
    _hw.leds.Set(Hardware::LED_GATE_OUT_B, mode_color_b, 0.25f);
    _hw.leds.Set(Hardware::LED_SPOTY_SLIDER_B, 0xffffff, _core.mix());

    _hw.leds.Set(Hardware::LED_CYCLE_B, mode_color_b, _lfo_b);

    // Mode A/B/C switch (mutex)
    switch (_core.route()) {
        case Route::DoubleMono: _hw.leds.Set(Hardware::LED_MODE_LEFT, 0xffffff, 1.f); break;
        case Route::Stereo: _hw.leds.Set(Hardware::LED_MODE_CENTER, 0xffffff, 1.f); break;
        case Route::GenerativeStereo: _hw.leds.Set(Hardware::LED_MODE_RIGHT, 0xffffff, 1.f); break;
    }

    // Manual tempo tap switch
    if(_led_on) {
        auto clock_color = _core.driver().is_external_sync() ? 0xff0000 : 0xffffff;
        _hw.leds.Set(Hardware::LED_CLOCK_IN, clock_color, 1.0f);
    }

    // LED RINGS / POTS
    // const uint16_t ring_val_a
    //     = _hw.GetAnalogControlValue((Hardware::AnalogControlId)_last_pot_moved_a)
    //       * Hardware::kNumLedsPerRing;
    // const uint16_t ring_val_b
    //     = _hw.GetAnalogControlValue((Hardware::AnalogControlId)_last_pot_moved_b)
    //       * Hardware::kNumLedsPerRing;
    // for(uint16_t i = 0; i < Hardware::kNumLedsPerRing; i++)
    // {
    //     // start at bottom, wrap clockwise
    //     uint16_t ledidx_a = Hardware::LED_RING_A;
    //     uint16_t ledidx_b = Hardware::LED_RING_B;
    //     // = is_on_left ? Hardware::LED_RING_A : Hardware::LED_RING_B;
    //     if(i <= 16)
    //     {
    //         ledidx_a += (Hardware::kNumLedsPerRing / 2) - i;
    //         ledidx_b += (Hardware::kNumLedsPerRing / 2) - i;
    //     }
    //     else
    //     {
    //         ledidx_a += Hardware::kNumLedsPerRing - 1;
    //         ledidx_a -= (i - (Hardware::kNumLedsPerRing / 2 + 1));

    //         ledidx_b += Hardware::kNumLedsPerRing - 1;
    //         ledidx_b -= (i - (Hardware::kNumLedsPerRing / 2 + 1));
    //     }
    //     if(ring_val_a > i)
    //     {
    //         _hw.leds.Set(ledidx_a, 0x00ff00, 0.5f);
    //     }
    //     if(ring_val_b > i)
    //     {
    //         _hw.leds.Set(ledidx_b, 0x00ff00, 0.5f);
    //     }
    // }

    if (_rotate_play_timer.HasPassedMs(50)) {
        if (_core.deck(Deck::A).slices().is_reverse()) {
            if (_play_inc_a++ == 15) _play_inc_a = 0;    
        }
        else {
            if (_play_inc_a-- == 0) _play_inc_a = 15;
        }
        if (_core.deck(Deck::B).slices().is_reverse()) {
            if (_play_inc_b++ == 15) _play_inc_b = 0;
        }
        else {
            if (_play_inc_b-- == 0) _play_inc_b = 15;
        }
        _rotate_play_timer.Restart();
    }

    auto color_a = _middle_pitch_a ? mode_color_a : 0xffffff;
    auto color_b = _middle_pitch_b ? mode_color_b : 0xffffff;

    auto& deck_a = _core.deck(Deck::A);
    auto& deck_b = _core.deck(Deck::B);

    for(uint16_t i = 0; i < Hardware::kNumLedsPerRing; i++)
    {
        // start at bottom, wrap clockwise
        uint16_t ledidx_a = Hardware::LED_RING_A + _play_inc_a;
        uint16_t ledidx_b = Hardware::LED_RING_B + _play_inc_b;
        // = is_on_left ? Hardware::LED_RING_A : Hardware::LED_RING_B;
        if(i <= 16)
        {
            ledidx_a += (Hardware::kNumLedsPerRing / 2) - i;
            ledidx_b += (Hardware::kNumLedsPerRing / 2) - i;
        }
        else
        {
            ledidx_a += Hardware::kNumLedsPerRing - 1;
            ledidx_a -= (i - (Hardware::kNumLedsPerRing / 2 + 1));

            ledidx_b += Hardware::kNumLedsPerRing - 1;
            ledidx_b -= (i - (Hardware::kNumLedsPerRing / 2 + 1));
        }
        
        if(deck_a.is_playing())
        {
            if (!(i % 16)) _hw.leds.Set(ledidx_a, color_a, 0.6f);
        }
        else {
            _hw.leds.Set(Hardware::LED_RING_A + i, mode_color_a, 0.25f);
        }
        
        if(deck_b.is_playing())
        {
            if (!(i % 16)) _hw.leds.Set(ledidx_b, color_b, 1.f);
        }
        else {
            _hw.leds.Set(Hardware::LED_RING_B + i, mode_color_b, 0.25f);
        }
    }

    // if (_core.deck(Deck::A).is_free()) {
    //     _hw.leds.Set(Hardware::LED_ORBIT_A, 0xffffff, 1.f);
    // }

    // if (_core.deck(Deck::B).is_free()) {
    //     _hw.leds.Set(Hardware::LED_ORBIT_B, 0xffffff, 1.f);
    // }

    // Spotykach Slider
    // float skval = _hw.GetAnalogControlValue(Hardware::CTRL_SPOTYKACH)
    //               + _hw.GetControlVoltageValue(Hardware::CV_SPOTYKACH);
    // _hw.leds.Set(Hardware::LED_SPOTYKACH,
    //             skval >= 0.0f ? 0xff0000 : 0x0000ff,
    //             fabsf(skval));

    // --- CV INPUTS ---

    // For these we just add together the 3 CVs on each side and
    // render to drift LEDs
    // float cv_a = _hw.GetControlVoltageValue(Hardware::CV_ENV_IN_A);
    // cv_a += _hw.GetControlVoltageValue(Hardware::CV_V_OCT_A);
    // cv_a += _hw.GetControlVoltageValue(Hardware::CV_SIZE_POS_A);
    // _hw.leds.Set(
    //     Hardware::LED_DRIFT_A, cv_a >= 0.0f ? 0xff0000 : 0x0000ff, fabsf(cv_a));

    // float cv_b = _hw.GetControlVoltageValue(Hardware::CV_ENV_IN_B);
    // cv_b += _hw.GetControlVoltageValue(Hardware::CV_V_OCT_B);
    // cv_b += _hw.GetControlVoltageValue(Hardware::CV_SIZE_POS_B);
    // _hw.leds.Set(
    //     Hardware::LED_DRIFT_B, cv_b >= 0.0f ? 0xff0000 : 0x0000ff, fabsf(cv_b));


    // --- MIDI INPUT ---
    // if(_midi_in_note_on)
    //     _hw.leds.Set(Hardware::LED_SHIFT, 0xff0000);

    // --- TOUCH PADS ---

    // These will override the corresponding LED of the touchpad with WHITE if the pad
    // is being pressed, otherwise default behavior from above
    // std::bitset<16> touch = _hw.GetMpr121TouchStates();

    // Mapping from pad bit position (electrode) to LED
    // for illuminating on touch for test purposes
    // Bit position acts as index into array
    // constexpr Hardware::LedId kPadMapping[11] = {
    //     Hardware::LED_PLAY_A,
    //     Hardware::LED_MOD_A,
    //     Hardware::LED_ORBIT_A,
    //     Hardware::LED_DRIFT_A,
    //     Hardware::LED_CYCLE_A,
    //     Hardware::LED_CYCLE_B,
    //     Hardware::LED_DRIFT_B,
    //     Hardware::LED_ORBIT_B,
    //     Hardware::LED_MOD_B,
    //     Hardware::LED_PLAY_B,
    //     Hardware::LED_ALT_A
    // };
    
    if (_blink_timer.HasPassedMs(200)) {
        _show_rec_a = !_show_rec_a;
        _show_rec_b = !_show_rec_b;
        _blink_timer.Restart();
    }

    if (_hold_clear_a.is_holding()) {
        _hw.leds.Set(Hardware::LED_PLAY_A, 0xffffff, _hold_clear_a.inidcate() ? 1.f : 0.f);
    }
    else if (_core.deck(Deck::A).is_buf_armed()) {
        if (_core.deck(Deck::A).is_buf_recording()) {
            _show_rec_a = true;
        }

        if (_show_rec_a) {
            _hw.leds.Set(Hardware::LED_PLAY_A, 0xff0000);
        }
    }
    else if (_core.deck(Deck::A).is_playing()) {
        if (deck_a.slices().is_reverse()) {
            _hw.leds.Set(Hardware::LED_REV_A, mode_color_a);
        }
        else {
            _hw.leds.Set(Hardware::LED_PLAY_A, mode_color_a);
        }
    }

    if (_hold_clear_b.is_holding()) {
        _hw.leds.Set(Hardware::LED_PLAY_B, 0xffffff, _hold_clear_b.inidcate() ? 1.f : 0.f);
    }
    else if (_core.deck(Deck::B).is_buf_armed()) {
        if (_core.deck(Deck::B).is_buf_recording()) {
            _show_rec_b = true;
        }

        if (_show_rec_b) {
            _hw.leds.Set(Hardware::LED_PLAY_B, 0xff0000);
        }
    }
    else if (_core.deck(Deck::B).is_playing()) {
        if (deck_b.slices().is_reverse()) {
            _hw.leds.Set(Hardware::LED_REV_B, mode_color_b);
        }
        else {
            _hw.leds.Set(Hardware::LED_PLAY_B, mode_color_b);
        }
    }

    if (_is_alt_touched) {
        _hw.leds.Set(Hardware::LED_ALT_A, 0x0000ff);
        _hw.leds.Set(Hardware::LED_ALT_B, 0x0000ff);
    }

    // for(uint16_t i = 0; i < 12; i++)
    // {
    //     if(touch.test(i))
    //     {
    //         _hw.leds.Set(kPadMapping[i], 0xffffff);
    //         if(i == 11)
    //         {
    //             // Alt pads share the same touch electrode
    //             _hw.leds.Set(Hardware::LED_ALT_B, 0xffffff);
    //         }
    //     }
    // }
}

void CoreUI::_on_pad_touch(Hardware::Pad pad) 
{
    auto& driver = _core.driver();
    auto& deck_a = _core.deck(Deck::A);
    auto& deck_b = _core.deck(Deck::B);
    using P = Hardware::Pad;
    switch (pad) {
        case P::PlayA:
            if (_is_alt_touched) { 
                _core.set_source(Deck::Source::external, Deck::A);
                driver.toggle_buffer_armed(Deck::A);
            }
            else {
                driver.set_buffer_armed(false, Deck::A);
                if (!deck_a.is_playing() || !deck_a.slices().is_reverse()) {
                    _core.driver().toggle_play(Deck::A);
                }
                deck_a.slices().set_reverse(false);
            }
            break;
            
        case P::RevA:
            if (_is_alt_touched) {
                _core.set_source(Deck::Source::internal, Deck::A);
                driver.toggle_buffer_armed(Deck::A);
            }
            else {
                driver.set_buffer_armed(false, Deck::A);
                if (!deck_a.is_playing() || deck_a.slices().is_reverse()) {
                    _core.driver().toggle_play(Deck::A);
                }
                deck_a.slices().set_reverse(true);
            }
            break;

        case P::DriftA:
            // if (_is_alt_touched) deck_a.plus_retrigger();
            // else deck_a.toggle_euclid();
            break;

        case P::OrbitA:
            // if (_is_alt_touched) deck_a.minus_retrigger();
            // else deck_a.toggle_straight();
            break;
            
        
        case P::PlayB:
            if (_is_alt_touched) {
                _core.set_source(Deck::Source::external, Deck::B);
                driver.toggle_buffer_armed(Deck::B);
            }
            else {
                driver.set_buffer_armed(false, Deck::B);
                if (!deck_b.is_playing() || !deck_b.slices().is_reverse()) {
                    _core.driver().toggle_play(Deck::B);
                }
                deck_b.slices().set_reverse(false);
            }
            break;

        case P::RevB: 
            if (_is_alt_touched) {
                _core.set_source(Deck::Source::internal, Deck::B);
                driver.toggle_buffer_armed(Deck::B);
            }
            else {
                driver.set_buffer_armed(false, Deck::B);
                if (!deck_b.is_playing() || deck_b.slices().is_reverse()) {
                    _core.driver().toggle_play(Deck::B);
                }
                deck_b.slices().set_reverse(true);
            }
            break;
        
        case P::DriftB: 
            // if (_is_alt_touched) deck_b.minus_retrigger();
            // else deck_b.toggle_euclid();
            break;

        case P::OrbitB: 
            // if (_is_alt_touched) deck_b.plus_retrigger();
            // else deck_b.toggle_straight();
            break;

        case P::ModSrcA: {
            _touched.set(ModSrcA);
            if (_is_alt_touched) {
                driver.toggle_sequence_armed(Deck::A);
                _hold_clear_a.begin();
            }
            else {
                auto e = make_event(deck_a.mode() == Mode::Slice);
                deck_a.trigger(&e);
            }
            break;
        }
        case P::ModSrcB: {
            _touched.set(ModSrcB); 
            if (_is_alt_touched) {
                driver.toggle_sequence_armed(Deck::B);
                _hold_clear_b.begin();
            }
            else {
                auto e = make_event(deck_b.mode() == Mode::Slice);
                deck_b.trigger(&e);    
            }
            break;
        }
        case P::Alt: 
            _is_alt_touched = true;
            if (deck_a.track().is_recording()) {
                driver.set_sequence_armed(false, Deck::A);
            }
            if (deck_b.track().is_recording()) {
                driver.set_sequence_armed(false, Deck::B);
            }
            break;

        default: break;
    }
};
void CoreUI::_on_pad_release(Hardware::Pad pad) 
{   
    using P = Hardware::Pad;
    switch (pad) {
        case P::ModSrcA: 
            _touched.reset(ModSrcA); 
            _hold_clear_a.end();
            break;

        case P::ModSrcB:
            _touched.reset(ModSrcB); 
            _hold_clear_b.end();
            break;

        case P::Alt: 
            _is_alt_touched = false; 
            break;
        
        default: break;
    }
};

void CoreUI::_on_tick() {
    _led_on = true;
}