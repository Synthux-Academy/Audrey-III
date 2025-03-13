#pragma once

#include <bitset>

namespace spotykach {

    struct Event {
        float start;
        float p1;
        float p2;
        
        bool start_on;
        bool p1_on;
        bool p2_on;

        bool on;
        bool one_shot;
        
    };

};
