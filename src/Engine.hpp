// The chord engine: MIDI in, chords out. It knows nothing about plugin formats or the display.
//
// Threads: process() and requestFlush() belong to the audio side. Everything in "Settings" and
// "Display" is atomic, so the display and the host can use it from any thread.
#pragma once
#include "ChordTable.hpp"
#include "Midi.hpp"
#include <atomic>
#include <cstdint>

class Engine {
public:
    // ---- Settings
    std::atomic<int> chordSet{0};           // 0 to 99
    std::atomic<bool> enabled{true};        // off: notes pass through unchanged
    std::atomic<int> transpose{0};          // -12 to 12 semitones
    std::atomic<bool> mono{false};          // a new key replaces the current chord
    std::atomic<bool> fixedVelocity{false};
    std::atomic<int> velocity{100};         // 1 to 127, used when fixedVelocity is on
    std::atomic<int> channel{0};            // 0 = omni, 1 to 16 = only that channel

    // ---- Display
    struct LastChord {
        int key = -1;                       // 0 to 11, -1 = nothing played yet
        int set = 0;
        int transpose = 0;
        int notes[kMaxChordNotes] = {-1, -1, -1, -1};
    };
    LastChord lastChord() const;
    uint32_t keysDown() const { return fKeysDown.load(std::memory_order_relaxed); }    // bit k = key k holds a chord
    bool sounding(int note) const;          // on any channel

    // The key (0 to 11) the mouse is holding, or -1. The display must also call uiTick() at least
    // once a second: if it stops, for example because its window closed mid-click, the key is let go.
    void pressKey(int key) { fUiKey.store(key, std::memory_order_relaxed); }
    void uiTick() { fUiAlive.store(true, std::memory_order_relaxed); }

    // ---- Audio side
    void setSampleRate(double rate) { fSampleRate = rate; }
    void requestFlush() { fFlushPending = true; }    // release everything at the start of the next block
    void process(const MidiMessage* messages, uint32_t count, uint32_t frames, MidiSink& out);

private:
    static constexpr int kSlots = 16 * 128;          // one per channel and note

    enum Held : uint8_t {
        kFree,
        kChord,         // plays a chord
        kReplaced,      // mono: the key is still down, but another key's chord took over
        kThrough,       // passed through unchanged
    };

    void release(uint32_t frame, int slot);
    void playChord(uint32_t frame, int slot, int velocityIn);
    void playThrough(uint32_t frame, int slot, int velocityIn);
    void noteOn(uint32_t frame, int slot, int velocityIn, bool asChord);
    void noteOff(uint32_t frame, int slot);
    void startNote(uint32_t frame, int channelIndex, int note, int velocityIn);
    void flush(uint32_t frame);
    void handleMouseKey(uint32_t frames);
    void publish();
    void send(uint32_t frame, int status, int note, int velocityOut);

    MidiSink* fOut = nullptr;
    double fSampleRate = 48000.0;
    bool fFlushPending = false;

    // Notes are counted, so overlapping chords that share a note never cut each other off
    int8_t fPlayed[kSlots][kMaxChordNotes];          // output notes of each held key, -1 = none
    uint16_t fCount[kSlots] = {};                    // how many held keys use each output note
    Held fHeld[kSlots] = {};
    int fKeyCount[kNumKeys] = {};
    int fCurrentMono = -1;                           // slot of the latest chord

    int fMouseKey = -1;                              // the request handled last
    int fMouseSlot = -1;                             // slot owned by the mouse
    double fMouseIdle = 0.0;                         // frames since the display last ticked

    LastChord fLast;
    std::atomic<uint64_t> fLastPacked{~uint64_t(0)};
    std::atomic<uint32_t> fKeysDown{0};
    std::atomic<uint64_t> fSounding[2] = {};
    std::atomic<int> fUiKey{-1};
    std::atomic<bool> fUiAlive{false};

public:
    Engine();
};
