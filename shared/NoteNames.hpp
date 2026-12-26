// Names of notes.
#pragma once
#include <string>

// "C", "C#", ... for a pitch class
inline const char* keyName(int pitchClass)
{
    static const char* const kNames[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    return kNames[pitchClass % 12];
}

// "C4" for MIDI note 60
inline std::string noteName(int note) { return keyName(note) + std::to_string(note / 12 - 1); }
