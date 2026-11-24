#pragma once 

namespace synthux::audrey {
    static constexpr const char* kVersion = "1.0.0";

    static constexpr auto kUseMIDIClockWhenAvailable = true;
    static constexpr auto kMIDIChannelAll = 0xff;
    static constexpr auto kMIDIChannel = kMIDIChannelAll; // All
};