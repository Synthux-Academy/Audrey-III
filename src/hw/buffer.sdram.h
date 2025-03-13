#pragma once

#include <assert.h>
#include "dev/sdram.h"
#include "daisy_seed.h"
#include "../nocopy.h"
#include "../core/track.h"

namespace spotykach {

static const uint32_t kDecksCount           { 2 };
static const uint32_t kBuffersPerDeckCount  { 2 };
static const uint32_t kChannelsCount        { 2 };
static const uint32_t kSampleRate           { 48000 };
static const uint32_t kSourceMaxSeconds     { 42 };

static const size_t kSourceBufferLength = kSourceMaxSeconds * kSampleRate;

static float DSY_SDRAM_BSS _srcBuf1L[kSourceBufferLength];
static float DSY_SDRAM_BSS _srcBuf1R[kSourceBufferLength];

static float DSY_SDRAM_BSS _srcBuf2L[kSourceBufferLength];
static float DSY_SDRAM_BSS _srcBuf2R[kSourceBufferLength];

static float DSY_SDRAM_BSS _srcBuf3L[kSourceBufferLength];
static float DSY_SDRAM_BSS _srcBuf3R[kSourceBufferLength];

static float DSY_SDRAM_BSS _srcBuf4L[kSourceBufferLength];
static float DSY_SDRAM_BSS _srcBuf4R[kSourceBufferLength];

static Event DSY_SDRAM_BSS _trackBufA[Track::kLength];
static Event DSY_SDRAM_BSS _trackBufB[Track::kLength];

class SDRAMBuffer {
public:
    static SDRAMBuffer& pool() {
        static SDRAMBuffer instance;
        return instance;
    }

    float* sourceBuffer() {
        assert(_providedSourceBufCount < _srcBufsCount);
        return _srcBufs[_providedSourceBufCount++];
    };

    size_t sourceBufferSize() {
        return kSourceBufferLength;
    }

    Event* track_buffer_a() const { return _trackBufA; }
    Event* track_buffer_b() const { return _trackBufB; }

private:
    NOCOPY(SDRAMBuffer)

    SDRAMBuffer() {
        auto srcbs = kSourceBufferLength * sizeof(float);
        for (size_t i = 0; i < _srcBufsCount; i++) std::memset(_srcBufs[i], 0, srcbs);
    };

    int _providedSourceBufCount { 0 };
    static const int _srcBufsCount = kDecksCount * kBuffersPerDeckCount * kChannelsCount;
    float* _srcBufs[_srcBufsCount] = {
        _srcBuf1L,
        _srcBuf1R,
        _srcBuf2L,
        _srcBuf2R,
        _srcBuf3L,
        _srcBuf3R,
        _srcBuf4L,
        _srcBuf4R
    };
};

};
