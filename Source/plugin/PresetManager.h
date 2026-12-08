// Factory presets set real parameter values; user presets are saved as XML files.
#pragma once
#include "ParameterManager.h"

namespace bron {

class PresetManager : private juce::AudioProcessorValueTreeState::Listener
{
public:
    explicit PresetManager (juce::AudioProcessorValueTreeState& state);
    ~PresetManager() override;

    static juce::StringArray factoryNames();
    juce::StringArray userNames() const;
    static juce::File userFolder();

    void loadFactory (int index);
    bool loadUser (const juce::String& name);
    bool saveUser (const juce::String& name);

    // "Custom" as soon as any sound setting is changed.
    juce::String currentName() const;
    void setCurrentName (const juce::String& name) { loadedName = name; modified = false; }

private:
    void parameterChanged (const juce::String&, float) override { if (! loading) modified = true; }
    static bool isSessionSetting (const juce::String& id);
    void set (const juce::String& id, float value);

    juce::AudioProcessorValueTreeState& state;
    juce::String loadedName { "Init" };
    std::atomic<bool> modified { false }, loading { false };
};

} // namespace bron
