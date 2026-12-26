// The MIDI messages that go in and out of the engines.
#pragma once
#include <cstdint>

struct MidiMessage {
    uint32_t frame;
    uint8_t size;           // 1 to 3
    uint8_t data[3];
};

class MidiSink {
public:
    virtual ~MidiSink() = default;
    virtual void send(const MidiMessage& message) = 0;
};
