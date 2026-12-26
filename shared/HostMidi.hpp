// Passes MIDI between the host and an engine.
#pragma once
#include "DistrhoPlugin.hpp"
#include "Midi.hpp"
#include <cstring>

START_NAMESPACE_DISTRHO

class HostMidi {
public:
    // Reads a block's messages, in time order
    void read(const MidiEvent* events, uint32_t eventCount)
    {
        fCount = 0;
        for (uint32_t i = 0; i < eventCount && fCount < kMaxMessages; ++i) {
            const MidiEvent& e = events[i];
            if (e.size < 1 || e.size > 3)
                continue;
            MidiMessage m = {e.frame, uint8_t(e.size), {e.data[0], uint8_t(e.size > 1 ? e.data[1] : 0),
                                                         uint8_t(e.size > 2 ? e.data[2] : 0)}};
            // The framework's VST3 code turns a full upward pitch bend into the invalid bytes 0, 128
            if ((m.data[0] & 0xF0) == 0xE0 && m.data[2] > 127)
                m.data[1] = m.data[2] = 127;

            // It can also put a controller at the wrong place among the notes of a block. Sort by time,
            // keeping the order of events on the same frame.
            uint32_t at = fCount++;
            for (; at > 0 && fMessages[at - 1].frame > m.frame; --at)
                fMessages[at] = fMessages[at - 1];
            fMessages[at] = m;
        }
    }
    const MidiMessage* messages() const { return fMessages; }
    uint32_t count() const { return fCount; }

    static MidiEvent toEvent(const MidiMessage& message)
    {
        MidiEvent e = {};
        e.frame = message.frame;
        e.size = message.size;
        std::memcpy(e.data, message.data, message.size);
        return e;
    }

private:
    static constexpr uint32_t kMaxMessages = 1024;
    MidiMessage fMessages[kMaxMessages];
    uint32_t fCount = 0;
};

END_NAMESPACE_DISTRHO
