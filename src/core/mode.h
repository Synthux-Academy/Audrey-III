#pragma once

#include <stdint.h>

enum Mode: uint8_t {
    Loop,
    Slice, 
    Drift,
    Count
};
