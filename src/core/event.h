#pragma once

#include <cstring>

namespace spotykach {

    struct Event {
        float p1;
        float p2;
        float p3;
        float p4;

        bool p1_on;
        bool p2_on;
        bool p3_on;
        bool p4_on;

        bool on;
        bool one_shot;
        bool hold;
        bool wrap;
    };

    inline Event make_event(const bool one_shot = false) {
        Event e;
        std::memset(&e, 0, sizeof(Event));
        e.on = true;
        e.one_shot = one_shot;
        return e;
    };

};
