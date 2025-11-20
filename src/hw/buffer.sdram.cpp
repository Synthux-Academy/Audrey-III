#include "buffer.sdram.h"

using namespace spotykach;

static const size_t kSourceBufferLength = kSourceMaxSeconds * kSampleRate;

static float DSY_SDRAM_BSS _srcBuf1L[kSourceBufferLength];
static float DSY_SDRAM_BSS _srcBuf1R[kSourceBufferLength];

static float DSY_SDRAM_BSS _srcBuf2L[kSourceBufferLength];
static float DSY_SDRAM_BSS _srcBuf2R[kSourceBufferLength];

static size_t DSY_SDRAM_BSS _slices_a[kMaxSlicePointCount];
static size_t DSY_SDRAM_BSS _slices_b[kMaxSlicePointCount];


// static float DSY_SDRAM_BSS _srcBuf3L[kSourceBufferLength];
// static float DSY_SDRAM_BSS _srcBuf3R[kSourceBufferLength];

// static Event DSY_SDRAM_BSS _trackBufA[Track::kLength];
// static Event DSY_SDRAM_BSS _trackBufB[Track::kLength];

static constexpr size_t _srcBufsCount = kDecksCount * kBuffersPerDeckCount * kChannelsCount;
static float* _srcBufs[_srcBufsCount] = {
    _srcBuf1L,
    _srcBuf1R,
    _srcBuf2L,
    _srcBuf2R
};

SDRAMBuffer::SDRAMBuffer() 
{
    auto srcbs = kSourceBufferLength * sizeof(float);
    for (size_t i = 0; i < _srcBufsCount; i++) {
        std::memset(_srcBufs[i], 0, srcbs);
    }
};

float* SDRAMBuffer::testBuffer() 
{
    return _srcBuf1L;
}

float* SDRAMBuffer::sourceBuffer() 
{
    assert(_providedSourceBufCount < _srcBufsCount);
    return _srcBufs[_providedSourceBufCount++];
};

size_t SDRAMBuffer::sourceBufferSize() 
{
    return kSourceBufferLength;
}

// Event* SDRAMBuffer::track_buffer_a() const 
// { 
//     return _trackBufA; 
// }

// Event* SDRAMBuffer::track_buffer_b() const 
// { 
//     return _trackBufB; 
// }

size_t* SDRAMBuffer::slices_a() const
{
    return _slices_a;
}

size_t* SDRAMBuffer::slices_b() const
{
    return _slices_b;
}
