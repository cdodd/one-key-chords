#include "ChordPlugin.hpp"
#include <cmath>
#include <cstring>

START_NAMESPACE_DISTRHO

namespace {
void setChoices(Parameter& p, uint8_t count, float first)
{
    p.enumValues.count = count;
    p.enumValues.restrictedMode = true;
    p.enumValues.values = new ParameterEnumerationValue[count];    // the framework deletes it
    for (uint8_t i = 0; i < count; ++i)
        p.enumValues.values[i].value = first + i;
}
}

ChordPlugin::ChordPlugin() : Plugin(kParamCount, 0, 1) { engine.setSampleRate(getSampleRate()); }

void ChordPlugin::initParameter(uint32_t index, Parameter& p)
{
    p.hints = kParameterIsAutomatable | kParameterIsInteger;
    switch (index) {
    case kParamChordSet:
        p.name = "Chord Set";
        p.symbol = "chord_set";
        p.ranges = ParameterRanges(1, 1, kNumSets);
        setChoices(p, kNumSets, 1);
        for (int i = 0; i < kNumSets; ++i)
            p.enumValues.values[i].label = String(i + 1) + " - " + kChordSets[i].genre;
        break;
    case kParamEnabled:
        p.name = "Chord Mode";
        p.symbol = "chord_mode";
        p.hints |= kParameterIsBoolean;
        p.ranges = ParameterRanges(1, 0, 1);
        break;
    case kParamTranspose:
        p.name = "Transpose";
        p.symbol = "transpose";
        p.unit = "st";
        p.ranges = ParameterRanges(0, -12, 12);
        break;
    case kParamVoice:
        p.name = "Voice";
        p.symbol = "voice";
        p.ranges = ParameterRanges(0, 0, 1);
        setChoices(p, 2, 0);
        p.enumValues.values[0].label = "Poly";
        p.enumValues.values[1].label = "Mono";
        break;
    case kParamVelocityMode:
        p.name = "Velocity Mode";
        p.symbol = "velocity_mode";
        p.ranges = ParameterRanges(0, 0, 1);
        setChoices(p, 2, 0);
        p.enumValues.values[0].label = "Played";
        p.enumValues.values[1].label = "Fixed";
        break;
    case kParamVelocity:
        p.name = "Fixed Velocity";
        p.symbol = "fixed_velocity";
        p.ranges = ParameterRanges(100, 1, 127);
        break;
    case kParamChannel:
        p.name = "Input Channel";
        p.symbol = "input_channel";
        p.ranges = ParameterRanges(0, 0, 16);
        setChoices(p, 17, 0);
        p.enumValues.values[0].label = "Omni";
        for (int i = 1; i <= 16; ++i)
            p.enumValues.values[i].label = String("Channel ") + String(i);
        break;
    }
}

void ChordPlugin::initState(uint32_t, State& state)
{
    state.key = kStateView;
    state.defaultValue = "keys";
    state.label = "View";
    state.hints = kStateIsOnlyForUI;
}

float ChordPlugin::getParameterValue(uint32_t index) const
{
    switch (index) {
    case kParamChordSet: return float(engine.chordSet + 1);
    case kParamEnabled: return engine.enabled ? 1.f : 0.f;
    case kParamTranspose: return float(engine.transpose);
    case kParamVoice: return engine.mono ? 1.f : 0.f;
    case kParamVelocityMode: return engine.fixedVelocity ? 1.f : 0.f;
    case kParamVelocity: return float(engine.velocity);
    case kParamChannel: return float(engine.channel);
    default: return 0.f;
    }
}

void ChordPlugin::setParameterValue(uint32_t index, float value)
{
    const int v = int(std::lround(value));
    switch (index) {
    case kParamChordSet: engine.chordSet = v - 1; break;
    case kParamEnabled: engine.enabled = value > 0.5f; break;
    case kParamTranspose: engine.transpose = v; break;
    case kParamVoice: engine.mono = value > 0.5f; break;
    case kParamVelocityMode: engine.fixedVelocity = value > 0.5f; break;
    case kParamVelocity: engine.velocity = v; break;
    case kParamChannel: engine.channel = v; break;
    }
}

// Note-offs sent while the plugin was inactive never arrived, so start with nothing held
void ChordPlugin::activate() { engine.requestFlush(); }

void ChordPlugin::run(const float**, float** outputs, uint32_t frames, const MidiEvent* events, uint32_t eventCount)
{
    for (int i = 0; i < DISTRHO_PLUGIN_NUM_OUTPUTS; ++i)
        std::memset(outputs[i], 0, sizeof(float) * frames);

    fInput.read(events, eventCount);
    engine.process(fInput.messages(), fInput.count(), frames, *this);
}

Plugin* createPlugin() { return new ChordPlugin(); }

END_NAMESPACE_DISTRHO
