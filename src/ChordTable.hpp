#pragma once
#include <cstdint>

constexpr int kNumSets = 100;
constexpr int kNumKeys = 12;
constexpr int kMaxChordNotes = 4;

struct Chord {
    const char* name;               // may be empty
    int8_t notes[kMaxChordNotes];   // MIDI notes for a key in the C4 octave, low to high; -1 = unused
};

struct ChordSet {
    const char* genre;
    const char* shortGenre;         // fits a cell of the set picker
    Chord chords[kNumKeys];         // C, C#, ... B
};

extern const ChordSet kChordSets[kNumSets];
