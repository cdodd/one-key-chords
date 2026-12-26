#include "Engine.hpp"
#include <cstring>

namespace {
constexpr auto relaxed = std::memory_order_relaxed;
int clampInt(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
}

Engine::Engine() { std::memset(fPlayed, -1, sizeof(fPlayed)); }

void Engine::send(uint32_t frame, int status, int note, int velocityOut)
{
    fOut->send({frame, 3, {uint8_t(status), uint8_t(note), uint8_t(velocityOut)}});
}

void Engine::startNote(uint32_t frame, int channelIndex, int note, int velocityIn)
{
    uint16_t& count = fCount[channelIndex * 128 + note];
    if (count > 0)
        send(frame, 0x80 | channelIndex, note, 0);   // restart a shared note
    ++count;
    send(frame, 0x90 | channelIndex, note, velocityIn);
}

void Engine::release(uint32_t frame, int slot)
{
    const int channelIndex = slot / 128;
    for (int8_t& note : fPlayed[slot]) {
        if (note < 0)
            continue;
        uint16_t& count = fCount[channelIndex * 128 + note];
        if (count > 0 && --count == 0)
            send(frame, 0x80 | channelIndex, note, 0);
        note = -1;
    }
    if (fHeld[slot] == kChord)
        --fKeyCount[(slot % 128) % 12];
    fHeld[slot] = kFree;
}

void Engine::playChord(uint32_t frame, int slot, int velocityIn)
{
    const int channelIndex = slot / 128, key = slot % 128, pitchClass = key % 12;
    fLast.key = pitchClass;
    fLast.set = clampInt(chordSet.load(relaxed), 0, kNumSets - 1);
    fLast.transpose = clampInt(transpose.load(relaxed), -12, 12);

    // Keys from C4 to B4 play the voicing as listed; other octaves shift it by whole octaves
    const int shift = (key / 12 - 5) * 12 + fLast.transpose;
    if (fixedVelocity.load(relaxed))
        velocityIn = clampInt(velocity.load(relaxed), 1, 127);

    const Chord& chord = kChordSets[fLast.set].chords[pitchClass];
    for (int i = 0; i < kMaxChordNotes; ++i) {
        fLast.notes[i] = -1;
        if (chord.notes[i] < 0)
            continue;
        const int note = chord.notes[i] + shift;
        if (note < 0 || note > 127)
            continue;                                // out of range: dropped, not wrapped
        startNote(frame, channelIndex, note, velocityIn);
        fPlayed[slot][i] = int8_t(note);
        fLast.notes[i] = note;
    }
    fHeld[slot] = kChord;
    ++fKeyCount[pitchClass];
}

// A passed-through note is counted like a one-note chord, so it can safely overlap chord notes and
// chord mode can be switched while keys are held
void Engine::playThrough(uint32_t frame, int slot, int velocityIn)
{
    startNote(frame, slot / 128, slot % 128, velocityIn);
    fPlayed[slot][0] = int8_t(slot % 128);
    fHeld[slot] = kThrough;
}

void Engine::noteOn(uint32_t frame, int slot, int velocityIn, bool asChord)
{
    if (fHeld[slot] != kFree)
        release(frame, slot);                        // repeated note-on
    if (!asChord) {
        playThrough(frame, slot, velocityIn);
        return;
    }
    if (mono.load(relaxed) && fCurrentMono >= 0 && fHeld[fCurrentMono] == kChord) {
        release(frame, fCurrentMono);
        fHeld[fCurrentMono] = kReplaced;
    }
    playChord(frame, slot, velocityIn);
    fCurrentMono = slot;
}

void Engine::noteOff(uint32_t frame, int slot)
{
    if (fHeld[slot] == kReplaced) {
        fHeld[slot] = kFree;
        return;
    }
    release(frame, slot);
    if (fCurrentMono == slot)
        fCurrentMono = -1;
}

void Engine::flush(uint32_t frame)
{
    for (int slot = 0; slot < kSlots; ++slot)
        if (fHeld[slot] != kFree)
            release(frame, slot);
    fCurrentMono = -1;
    fMouseSlot = -1;
}

void Engine::handleMouseKey(uint32_t frames)
{
    fMouseIdle = fUiAlive.exchange(false, relaxed) ? 0.0 : fMouseIdle + frames;
    const int wanted = fMouseIdle > fSampleRate ? -1 : clampInt(fUiKey.load(relaxed), -1, kNumKeys - 1);
    if (wanted == fMouseKey)
        return;
    if (fMouseSlot >= 0)
        noteOff(0, fMouseSlot);
    fMouseSlot = -1;
    fMouseKey = wanted;
    if (wanted < 0)
        return;
    const int channelIndex = clampInt(channel.load(relaxed) - 1, 0, 15);
    const int slot = channelIndex * 128 + 60 + wanted;
    if (fHeld[slot] == kFree) {                      // leave a key held by MIDI alone
        noteOn(0, slot, 100, enabled.load(relaxed));
        fMouseSlot = slot;
    }
}

void Engine::process(const MidiMessage* messages, uint32_t count, uint32_t frames, MidiSink& out)
{
    fOut = &out;
    if (fFlushPending) {
        fFlushPending = false;
        flush(0);
    }
    handleMouseKey(frames);

    for (uint32_t i = 0; i < count; ++i) {
        const MidiMessage& m = messages[i];
        const int status = m.data[0] & 0xF0, channelIndex = m.data[0] & 0x0F;
        const bool isNote = m.size == 3 && (status == 0x80 || status == 0x90);

        if (isNote) {
            const int slot = channelIndex * 128 + (m.data[1] & 0x7F);
            if (slot == fMouseSlot)
                fMouseSlot = -1;                     // MIDI takes over a clicked key
            if (status == 0x90 && m.data[2] > 0) {
                const int listen = channel.load(relaxed);
                const bool channelOk = listen == 0 || listen - 1 == channelIndex;
                noteOn(m.frame, slot, m.data[2] & 0x7F, channelOk && enabled.load(relaxed));
            } else if (fHeld[slot] != kFree) {
                noteOff(m.frame, slot);
            } else {
                out.send(m);                         // not one of ours
            }
            continue;
        }
        if (m.size == 3 && status == 0xB0 && (m.data[1] == 120 || m.data[1] == 123))
            flush(m.frame);                          // all sound off, all notes off
        out.send(m);
    }
    publish();
    fOut = nullptr;
}

void Engine::publish()
{
    uint32_t keys = 0;
    for (int k = 0; k < kNumKeys; ++k)
        if (fKeyCount[k] > 0)
            keys |= 1u << k;
    fKeysDown.store(keys, relaxed);

    uint64_t bits[2] = {0, 0};
    for (int slot = 0; slot < kSlots; ++slot)
        if (fCount[slot] > 0)
            bits[(slot % 128) / 64] |= uint64_t(1) << (slot % 64);
    fSounding[0].store(bits[0], relaxed);
    fSounding[1].store(bits[1], relaxed);

    // One word, so the display never sees half of a change
    uint64_t packed = uint64_t(uint8_t(fLast.key)) << 56 | uint64_t(uint8_t(fLast.set)) << 48
                    | uint64_t(uint8_t(fLast.transpose + 12)) << 40;
    for (int i = 0; i < kMaxChordNotes; ++i)
        packed |= uint64_t(uint8_t(fLast.notes[i])) << (8 * i);
    fLastPacked.store(packed, relaxed);
}

Engine::LastChord Engine::lastChord() const
{
    const uint64_t packed = fLastPacked.load(relaxed);
    LastChord last;
    last.key = int8_t(packed >> 56);
    if (last.key < 0)
        return last;
    last.set = uint8_t(packed >> 48);
    last.transpose = int(uint8_t(packed >> 40)) - 12;
    for (int i = 0; i < kMaxChordNotes; ++i)
        last.notes[i] = int8_t(packed >> (8 * i));
    return last;
}

bool Engine::sounding(int note) const
{
    return (fSounding[note / 64].load(relaxed) >> (note % 64)) & 1;
}
