// Loads the built plugin as a host does, and plays it.
//   plugin_test path/to/OneKeyChords.vst3
#include "ChordTable.hpp"
#include "Vst3Host.hpp"

static Notes chord(int set, int key, int shift = 0)
{
    Notes notes;
    for (const int n : kChordSets[set].chords[key].notes)
        if (n >= 0)
            notes.push_back(n + shift);
    return notes;
}

int main(int argc, char** argv)
{
    need(argc == 2, "usage: plugin_test path/to/OneKeyChords.vst3");
    const Module module(argv[1], "One Key Chords");

    Instance p(module.factory, module.info.class_id);
    check(p.get("Chord Set") == 1 && p.get("Chord Mode") == 1 && p.get("Fixed Velocity") == 100, "default values");

    // Every chord of every set
    for (int s = 0; s < kNumSets; ++s) {
        p.set("Chord Set", s + 1);
        for (int k = 0; k < kNumKeys; ++k) {
            const std::string where = "set " + std::to_string(s + 1) + " key " + std::to_string(k);
            p.note(true, 60 + k);
            p.block();
            check(p.pitches(V3_EVENT_NOTE_ON) == chord(s, k), where);
            p.note(false, 60 + k);
            p.block();
            check(p.pitches(V3_EVENT_NOTE_OFF) == chord(s, k), where + " release");
        }
    }
    checkSilent(p);

    // Timing, velocity, transpose
    p.set("Chord Set", 1);
    p.set("Transpose", -5);
    p.note(true, 60, 0.5f, 77);
    p.block();
    check(p.pitches(V3_EVENT_NOTE_ON) == chord(0, 0, -5), "transpose");
    for (const v3_event& e : p.out.list)
        check(e.sample_offset == 77 && std::lround(e.note_on.velocity * 127) == 64 && e.note_on.note_id == -1, "timing, velocity and no note ID");
    p.set("Transpose", 0);

    // Controllers and notes in one block stay in time order: release, play again, controller, next chord
    p.controllerPoints(1, {{50, 0.1}, {100, 0.2}});
    p.note(false, 60, 0.f, 10);
    p.note(true, 60, 1.f, 40);
    p.note(true, 62, 1.f, 60);
    p.block();
    int previous = 0;
    bool inOrder = true;
    for (const v3_event& e : p.out.list) {
        inOrder = inOrder && e.sample_offset >= previous;
        previous = e.sample_offset;
    }
    check(inOrder, "events in time order");
    check(std::count_if(p.out.list.begin(), p.out.list.end(), [](const v3_event& e) { return e.type == V3_EVENT_LEGACY_MIDI_CC_OUT && e.midi_cc_out.cc_number == 1; }) == 2, "controllers pass through");
    p.note(false, 60);
    p.note(false, 62);
    p.block();
    Notes both = chord(0, 0);
    for (const int n : chord(0, 2))
        if (std::find(both.begin(), both.end(), n) == both.end())
            both.push_back(n);
    std::sort(both.begin(), both.end());
    check(p.pitches(V3_EVENT_NOTE_OFF) == both, "release afterwards");

    // Pitch bend: middle and both ends
    checkPitchBend(p);

    // Stopping and starting the plugin with a key held leaves nothing on
    p.note(true, 60);
    p.block();
    p.setActive(false);
    p.setActive(true);
    p.block();
    check(p.pitches(V3_EVENT_NOTE_OFF) == chord(0, 0), "restart releases held chords");

    // Save, then load into a second instance
    const std::map<std::string, double> saved = {{"Chord Set", 43}, {"Chord Mode", 1}, {"Transpose", 7}, {"Voice", 1},
                                                 {"Velocity Mode", 1}, {"Fixed Velocity", 33}, {"Input Channel", 1}};
    Instance q(module.factory, module.info.class_id);
    checkSaved(p, q, saved);
    q.note(true, 62);
    q.block();
    check(q.pitches(V3_EVENT_NOTE_ON) == chord(42, 2, 7), "chord after loading");
    check(!q.out.list.empty() && std::lround(q.out.list[0].note_on.velocity * 127) == 33, "velocity after loading");
    q.close();
    p.close();

    std::printf("plugin_test: %d failures\n", failures);
    return failures ? 1 : 0;
}
