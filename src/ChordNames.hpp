// Text for chord names.
#pragma once
#include <string>
#include <utility>

// Move the root and the bass note of a chord name by some semitones: "Cadd9/E" + 2 = "Dadd9/F#"
std::string transposeChordName(const std::string& name, int semitones);

// Split a name over two lines: before the bass note or bracket or, when it is long, before its extension
std::pair<std::string, std::string> splitChordName(const std::string& name);
