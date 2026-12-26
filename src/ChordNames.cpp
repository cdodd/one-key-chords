#include "ChordNames.hpp"
#include "NoteNames.hpp"

namespace {
const char* const kFlats[12] = {"C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B"};

int letterPitch(char c)
{
    switch (c) {
    case 'C': return 0;
    case 'D': return 2;
    case 'E': return 4;
    case 'F': return 5;
    case 'G': return 7;
    case 'A': return 9;
    case 'B': return 11;
    default: return -1;
    }
}
}

std::string transposeChordName(const std::string& name, int semitones)
{
    if (semitones == 0)
        return name;
    std::string out;
    for (size_t i = 0; i < name.size(); ++i) {
        const bool startsNote = i == 0 || name[i - 1] == '/';
        int pitch = startsNote ? letterPitch(name[i]) : -1;
        if (pitch < 0) {
            out += name[i];
            continue;
        }
        bool flat = false;
        if (i + 1 < name.size() && (name[i + 1] == '#' || name[i + 1] == 'b')) {
            ++i;
            flat = name[i] == 'b';
            pitch += flat ? -1 : 1;
        }
        pitch = (pitch + semitones + 24) % 12;
        out += flat ? kFlats[pitch] : keyName(pitch);
    }
    return out;
}

std::pair<std::string, std::string> splitChordName(const std::string& name)
{
    size_t at = name.find_first_of("(/", 1);
    if (at == std::string::npos && name.size() > 6) {
        for (size_t i = 1; i + 1 < name.size(); ++i) {
            const char c = name[i], d = name[i + 1];
            if ((c == 'a' && d == 'd') || (c == 's' && d == 'u') || (c == '#' && d == '1' && i > 1)
                || (c == 'M' && d == '7' && i + 2 == name.size())) {
                at = i;
                break;
            }
        }
    }
    if (at == std::string::npos || name.empty())
        return {name, ""};
    return {name.substr(0, at), name.substr(at)};
}
