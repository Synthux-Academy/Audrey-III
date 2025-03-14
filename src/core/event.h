#pragma once

#include <bitset>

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
    };

};
