#pragma once

#include <assert.h>
#include "dev/sdram.h"
#include "daisy_seed.h"
#include "nocopy.h"
#include "config.h"

namespace synthux {


static const uint32_t kChannelsCount        { 2 };
static const uint32_t kSampleRate           { 48000 };

class SDRAMBuffer {
public:
    static SDRAMBuffer& pool() {
        static SDRAMBuffer instance;
        return instance;
    }

private:
    NOCOPY(SDRAMBuffer)

    SDRAMBuffer() = default;
    ~SDRAMBuffer() = default;
};
};
