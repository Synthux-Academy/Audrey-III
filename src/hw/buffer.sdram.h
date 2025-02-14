#pragma once

#include <assert.h>
#include "dev/sdram.h"
#include "daisy_seed.h"
#include "../nocopy.h"

namespace spotykach {

static const uint32_t kDecksCount       { 2 };
static const uint32_t kChannelsCount    { 2 };
static const uint32_t kSampleRate       { 48000 };
static const uint32_t kSourceMaxSeconds { 30 };
static const uint32_t kDlyMaxSeconds    { 30 };

static const size_t kSourceBufferLength = kSourceMaxSeconds * kSampleRate;
static const size_t kDlyBufferLength = kDlyMaxSeconds * kSampleRate;

static float DSY_SDRAM_BSS _srcBuf1L[kSourceBufferLength];
static float DSY_SDRAM_BSS _srcBuf1R[kSourceBufferLength];

static float DSY_SDRAM_BSS _srcBuf2L[kSourceBufferLength];
static float DSY_SDRAM_BSS _srcBuf2R[kSourceBufferLength];

static float DSY_SDRAM_BSS _dlyBuf1L[kDlyBufferLength];
static float DSY_SDRAM_BSS _dlyBuf1R[kDlyBufferLength];

static float DSY_SDRAM_BSS _dlyBuf2L[kDlyBufferLength];
static float DSY_SDRAM_BSS _dlyBuf2R[kDlyBufferLength];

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

    float* dlyBuffer() {
        assert(_providedDlyBufCount < _dlyBufsCount);
        return _dlyBufs[_providedDlyBufCount++];
    };

    size_t dlyBufferSize() {
        return kDlyBufferLength;
    }

private:
    NOCOPY(SDRAMBuffer)

    SDRAMBuffer() {
        auto srcbs = kSourceBufferLength * sizeof(float);
        for (size_t i = 0; i < _srcBufsCount; i++) memset(_srcBufs[i], 0, srcbs);
    };

    int _providedSourceBufCount { 0 };
    int _providedDlyBufCount    { 0 };
    static const int _srcBufsCount = kDecksCount * kChannelsCount;
    float* _srcBufs[_srcBufsCount] = {
        _srcBuf1L,
        _srcBuf1R,
        _srcBuf2L,
        _srcBuf2R
    };
    static const int _dlyBufsCount = kDecksCount * kChannelsCount;
    float* _dlyBufs[_dlyBufsCount] = {
        _dlyBuf1L,
        _dlyBuf1R,
        _dlyBuf2L,
        _dlyBuf2R
    };
};

};
