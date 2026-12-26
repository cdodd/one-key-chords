#pragma once
#include "DistrhoPlugin.hpp"
#include "Engine.hpp"
#include "HostMidi.hpp"

// Saved projects refer to parameters by position: only add new ones at the end
enum ParameterId : uint32_t {
    kParamChordSet,         // 1 to 100
    kParamEnabled,
    kParamTranspose,
    kParamVoice,            // 0 poly, 1 mono
    kParamVelocityMode,     // 0 played, 1 fixed
    kParamVelocity,
    kParamChannel,          // 0 omni, 1 to 16
    kParamCount
};

constexpr const char* kStateView = "view";    // "keys" or "map"

START_NAMESPACE_DISTRHO

class ChordPlugin : public Plugin, private MidiSink {
public:
    ChordPlugin();
    Engine engine;

protected:
    const char* getLabel() const override { return "OneKeyChords"; }
    const char* getDescription() const override { return "Play a chord with one key, from 100 chord sets."; }
    const char* getMaker() const override { return DISTRHO_PLUGIN_BRAND; }
    const char* getLicense() const override { return "MIT"; }
    uint32_t getVersion() const override { return d_version(PLUGIN_VERSION_MAJOR, PLUGIN_VERSION_MINOR, PLUGIN_VERSION_PATCH); }

    void initParameter(uint32_t index, Parameter& parameter) override;
    void initState(uint32_t index, State& state) override;
    float getParameterValue(uint32_t index) const override;
    void setParameterValue(uint32_t index, float value) override;
    void setState(const char*, const char*) override {}    // only the display uses it

    void activate() override;
    void sampleRateChanged(double rate) override { engine.setSampleRate(rate); }
    void run(const float** inputs, float** outputs, uint32_t frames,
             const MidiEvent* events, uint32_t eventCount) override;

private:
    void send(const MidiMessage& message) override { writeMidiEvent(HostMidi::toEvent(message)); }

    HostMidi fInput;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ChordPlugin)
};

END_NAMESPACE_DISTRHO
