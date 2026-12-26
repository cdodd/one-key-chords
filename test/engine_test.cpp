// Checks the chord engine and the chord names. Exits with 1 if anything fails.
#include "ChordNames.hpp"
#include "Engine.hpp"
#include "NoteNames.hpp"
#include <algorithm>
#include <cstdio>
#include <map>
#include <memory>
#include <random>
#include <set>
#include <string>
#include <vector>

static int failures = 0;
static void check(bool ok, const std::string& what)
{
    if (!ok) {
        ++failures;
        std::printf("FAIL: %s\n", what.c_str());
    }
}

using Notes = std::vector<int>;

struct Rig : MidiSink {
    Engine engine;
    std::vector<MidiMessage> queue, out;

    void send(const MidiMessage& m) override { out.push_back(m); }

    Rig& midi(int a, int b, int c)
    {
        queue.push_back({0, 3, {uint8_t(a), uint8_t(b), uint8_t(c)}});
        return *this;
    }
    std::vector<MidiMessage>& block(uint32_t frames = 256)
    {
        out.clear();
        engine.process(queue.data(), uint32_t(queue.size()), frames, *this);
        queue.clear();
        return out;
    }
    std::vector<MidiMessage>& play(int a, int b, int c) { return midi(a, b, c).block(); }

    // What the display does: hold a key (-1 = none) and tick
    std::vector<MidiMessage>& mouse(int key)
    {
        engine.pressKey(key);
        engine.uiTick();
        return block();
    }
};

static bool isOn(const MidiMessage& m) { return (m.data[0] & 0xF0) == 0x90 && m.data[2] > 0; }
static bool isOff(const MidiMessage& m) { return (m.data[0] & 0xF0) == 0x80 || ((m.data[0] & 0xF0) == 0x90 && m.data[2] == 0); }
static bool is(const MidiMessage& m, int a, int b, int c) { return m.data[0] == a && m.data[1] == b && m.data[2] == c; }

static Notes pick(const std::vector<MidiMessage>& out, bool (*want)(const MidiMessage&))
{
    Notes notes;
    for (const MidiMessage& m : out)
        if (want(m))
            notes.push_back(m.data[1]);
    std::sort(notes.begin(), notes.end());
    return notes;
}
static Notes ons(const std::vector<MidiMessage>& out) { return pick(out, isOn); }
static Notes offs(const std::vector<MidiMessage>& out) { return pick(out, isOff); }

static Notes chord(int set, int key, int shift = 0)
{
    Notes notes;
    for (const int n : kChordSets[set].chords[key].notes)
        if (n >= 0)
            notes.push_back(n + shift);
    return notes;
}

static void testEveryChord()
{
    Rig r;
    for (int s = 0; s < kNumSets; ++s) {
        r.engine.chordSet = s;
        for (int k = 0; k < kNumKeys; ++k) {
            const std::string where = "set " + std::to_string(s + 1) + " key " + keyName(k);
            check(ons(r.play(0x90, 60 + k, 100)) == chord(s, k), where);
            check(std::all_of(r.out.begin(), r.out.end(), [](const MidiMessage& m) { return m.data[2] == 100; }), where + " velocity");
            check(r.engine.keysDown() == 1u << k && r.engine.lastChord().set == s, where + " display");
            check(offs(r.play(0x80, 60 + k, 0)) == chord(s, k), where + " release");
        }
    }
}

static void testOctavesAndTranspose()
{
    Rig r;
    check(ons(r.play(0x90, 48, 90)) == chord(0, 0, -12), "octave down");
    r.play(0x80, 48, 0);
    check(ons(r.play(0x90, 84, 90)) == chord(0, 0, 24), "two octaves up");
    r.play(0x80, 84, 0);
    r.engine.transpose = 5;
    check(ons(r.play(0x90, 60, 90)) == chord(0, 0, 5), "transpose");
    r.engine.transpose = -3;
    check(offs(r.play(0x80, 60, 0)) == chord(0, 0, 5), "release after the transpose changed");
    r.engine.transpose = -12;
    for (const int key : {0, 127}) {                 // out-of-range notes are dropped, not wrapped
        const Notes on = ons(r.play(0x90, key, 90));
        check(on.size() <= 4 && offs(r.play(0x80, key, 0)) == on, "edge of the MIDI range");
    }
}

static void testSharedNotes()
{
    Rig r;
    r.engine.chordSet = 15;                          // stacked fifths: C plays C4 G4, G plays G4 D5
    r.play(0x90, 60, 100);
    r.play(0x90, 67, 100);
    check(std::any_of(r.out.begin(), r.out.end(), [](const MidiMessage& m) { return is(m, 0x80, 67, 0); }), "shared note restarts");
    check(offs(r.play(0x80, 60, 0)) == Notes{60}, "shared note keeps sounding");
    check(r.engine.sounding(67) && !r.engine.sounding(60), "sounding notes on display");
    check(offs(r.play(0x80, 67, 0)) == Notes({67, 74}), "last release stops the shared note");
}

static void testMono()
{
    Rig r;
    r.engine.mono = true;
    r.play(0x90, 60, 100);
    const Notes off = offs(r.play(0x90, 62, 100));
    for (const int n : chord(0, 0))
        check(std::count(off.begin(), off.end(), n) == 1, "mono: a new key replaces the chord");
    check(r.play(0x80, 60, 0).empty(), "mono: releasing the replaced key does nothing");
    check(offs(r.play(0x80, 62, 0)) == chord(0, 2), "mono: releasing the current key");
}

static void testPassThrough()
{
    Rig r;
    r.midi(0xB0, 64, 127).midi(0xE0, 0, 64).block();
    check(r.out.size() == 2 && is(r.out[0], 0xB0, 64, 127) && is(r.out[1], 0xE0, 0, 64), "controllers pass through");
    r.queue.push_back({3, 2, {0xD0, 55, 0}});
    r.block();
    check(r.out.size() == 1 && r.out[0].size == 2 && r.out[0].frame == 3 && is(r.out[0], 0xD0, 55, 0), "channel pressure passes through");
    r.play(0x80, 60, 12);
    check(r.out.size() == 1 && is(r.out[0], 0x80, 60, 12), "unknown note-off passes through");

    r.engine.channel = 2;
    r.play(0x90, 60, 100);
    check(r.out.size() == 1 && is(r.out[0], 0x90, 60, 100), "other channels pass through");
    r.play(0x80, 60, 0);
    check(r.out.size() == 1 && is(r.out[0], 0x80, 60, 0), "other channels pass through (release)");
    r.play(0x91, 60, 100);
    check(ons(r.out) == chord(0, 0) && r.out[0].data[0] == 0x91, "chord on the chosen channel");
    r.play(0x81, 60, 0);
    r.engine.channel = 0;

    r.engine.enabled = false;
    r.play(0x90, 60, 100);
    check(r.out.size() == 1 && is(r.out[0], 0x90, 60, 100), "chord mode off passes notes through");
    r.engine.enabled = true;
    check(offs(r.play(0x80, 60, 0)) == Notes{60}, "chord mode switched while a key is held");

    r.engine.fixedVelocity = true;
    r.engine.velocity = 77;
    r.play(0x90, 60, 10);
    check(!r.out.empty() && std::all_of(r.out.begin(), r.out.end(), [](const MidiMessage& m) { return m.data[2] == 77; }), "fixed velocity");
}

static void testFlush()
{
    for (const int controller : {120, 123}) {
        Rig r;
        r.midi(0x90, 60, 100).midi(0x90, 64, 100).block();
        const auto& out = r.play(0xB0, controller, 0);
        check(offs(out).size() >= 4 && is(out.back(), 0xB0, controller, 0), "all notes off releases the chords");
        check(r.engine.keysDown() == 0, "all notes off clears the display");
    }
    Rig r;
    r.play(0x90, 60, 100);
    r.engine.requestFlush();
    check(offs(r.block()) == chord(0, 0), "restart releases held chords");
}

static void testMouse()
{
    Rig r;
    for (int k = 0; k < kNumKeys; ++k) {
        check(ons(r.mouse(k)) == chord(0, k), "click a key");
        check(offs(r.mouse(-1)) == chord(0, k), "let go of a key");
    }
    r.mouse(0);
    const Notes on = ons(r.mouse(2));
    check(on == chord(0, 2) && r.engine.keysDown() == 1u << 2, "drag to the next key");
    r.mouse(-1);

    // MIDI on a clicked key takes it over: letting go of the mouse must not cut it off
    r.mouse(0);
    r.play(0x90, 60, 100);
    check(r.mouse(-1).empty(), "mouse release after MIDI took over");
    check(offs(r.play(0x80, 60, 0)) == chord(0, 0), "MIDI release after MIDI took over");
    // and a click must not disturb a key held by MIDI
    r.play(0x90, 60, 100);
    check(r.mouse(0).empty() && r.mouse(-1).empty(), "click on a key held by MIDI");
    r.play(0x80, 60, 0);

    // the window disappears mid-click: released within about a second
    r.mouse(0);
    Notes off;
    for (int i = 0; i < 200; ++i)
        for (const int n : offs(r.block()))
            off.push_back(n);
    std::sort(off.begin(), off.end());
    check(off == chord(0, 0), "window closed mid-click");
}

// Random playing, clicking and settings changes must never leave a note on
static void testFuzz()
{
    for (unsigned seed = 1; seed <= 20; ++seed) {
        Rig r;
        std::mt19937 rng(seed);
        const auto random = [&](int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(rng); };
        std::map<int, bool> sounding;
        std::set<int> held;
        const auto apply = [&](const std::vector<MidiMessage>& out) {
            for (const MidiMessage& m : out) {
                const int id = (m.data[0] & 15) * 128 + m.data[1];
                if (isOn(m)) {
                    check(!sounding[id], "note-on without a note-off first");
                    sounding[id] = true;
                } else if (isOff(m)) {
                    sounding[id] = false;
                }
            }
        };
        for (int step = 0; step < 5000; ++step) {
            const int dice = random(0, 99);
            if (dice < 8) r.engine.chordSet = random(0, 99);
            else if (dice < 11) r.engine.transpose = random(-12, 12);
            else if (dice < 15) r.engine.mono = random(0, 1);
            else if (dice < 16) r.engine.enabled = random(0, 1);
            else if (dice < 17) r.engine.channel = random(0, 2);
            else if (dice < 36) apply(r.mouse(random(-1, 11)));

            if (!held.empty() && random(0, 99) < 45) {
                auto it = held.begin();
                std::advance(it, random(0, int(held.size()) - 1));
                const int id = *it;
                held.erase(it);
                apply(r.play(0x80 | id / 128, id % 128, 0));
            } else {
                const int id = random(0, 1) * 128 + random(0, 127);
                held.insert(id);                     // sometimes a repeated note-on
                apply(r.play(0x90 | id / 128, id % 128, random(1, 127)));
            }
        }
        for (const int id : held)
            apply(r.play(0x80 | id / 128, id % 128, 0));
        apply(r.mouse(-1));
        const auto stuck = std::count_if(sounding.begin(), sounding.end(), [](const auto& s) { return s.second; });
        check(stuck == 0, std::to_string(stuck) + " stuck notes, seed " + std::to_string(seed));
        check(r.engine.keysDown() == 0, "keys left down, seed " + std::to_string(seed));
    }
}

static void testNames()
{
    using Lines = std::pair<std::string, std::string>;
    check(noteName(60) == "C4" && noteName(49) == "C#3" && noteName(0) == "C-1", "note names");
    check(transposeChordName("Cadd9/E", 2) == "Dadd9/F#", "transpose a name");
    check(transposeChordName("Abm6addb13", 1) == "Am6addb13", "transpose a flat name");
    check(transposeChordName("Bb5add9/b13", -1) == "A5add9/b13", "only notes are transposed");
    check(transposeChordName("C#M9/C", -12) == "C#M9/C", "transpose by an octave");
    check(transposeChordName("", 3).empty(), "transpose an empty name");
    check(splitChordName("Cadd9/E") == Lines("Cadd9", "/E"), "split at the bass note");
    check(splitChordName("BM13(no3)") == Lines("BM13", "(no3)"), "split at a bracket");
    check(splitChordName("Ebm7add13") == Lines("Ebm7", "add13"), "split a long name");
    check(splitChordName("Dm7") == Lines("Dm7", "") && splitChordName("") == Lines("", ""), "short names stay whole");
    for (const ChordSet& s : kChordSets)
        for (const Chord& c : s.chords) {
            const auto lines = splitChordName(c.name);
            check(lines.first + lines.second == c.name, std::string("split ") + c.name);
        }
}

int main()
{
    testEveryChord();
    testOctavesAndTranspose();
    testSharedNotes();
    testMono();
    testPassThrough();
    testFlush();
    testMouse();
    testFuzz();
    testNames();
    std::printf("engine_test: %d failures\n", failures);
    return failures ? 1 : 0;
}
