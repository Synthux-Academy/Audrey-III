#pragma once

#include <assert.h>
#include "dev/sdram.h"
#include "daisy_seed.h"
#include "nocopy.h"
#include "config.h"
#include "../core/track.h"

namespace spotykach {

static const uint32_t kDecksCount           { 2 };
static const uint32_t kBuffersPerDeckCount  { 1 };
static const uint32_t kChannelsCount        { 2 };
static const uint32_t kSampleRate           { 48000 };
static const uint32_t kSourceMaxSeconds     { 42 };

class SDRAMBuffer {
public:
    static SDRAMBuffer& pool() {
        static SDRAMBuffer instance;
        return instance;
    }

    float* testBuffer();

    float* sourceBuffer();
    size_t sourceBufferSize();

    Event* track_buffer_a() const;
    Event* track_buffer_b() const;

    size_t* slices_a() const;
    size_t* slices_b() const;

private:
    NOCOPY(SDRAMBuffer)

    SDRAMBuffer();
    ~SDRAMBuffer() = default;

    size_t _providedSourceBufCount { 0 };
};
};
