#include "ParameterManager.h"

namespace bron {

juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    auto addFloat = [&] (const char* id, const char* name, NormalisableRange<float> range, float def,
                         const char* unit, int decimals)
    {
        const String suffix (unit);
        layout.add (std::make_unique<AudioParameterFloat> (
            ParameterID { id, 1 }, name, range, def,
            AudioParameterFloatAttributes()
                .withStringFromValueFunction ([suffix, decimals] (float v, int)
                    { return (decimals == 0 ? String (roundToInt (v)) : String (v, decimals)) + suffix; })
                .withValueFromStringFunction ([] (const String& s) { return s.getFloatValue(); })));
    };
    auto percent = [&] (const char* id, const char* name, float def, float max = 100.0f)
    { addFloat (id, name, { 0.0f, max, 0.1f }, def, " %", 0); };

    NormalisableRange<float> retuneRange (0.0f, 500.0f, 0.1f);
    retuneRange.setSkewForCentre (40.0f);
    addFloat ("retune", "Retune Speed", retuneRange, 10.0f, " ms", 1);
    percent ("humanize", "Humanize", 0);
    percent ("flex", "Flex Tune", 0);
    percent ("amount", "Correction Amount", 100);
    NormalisableRange<float> transitionRange (0.0f, 300.0f, 1.0f);
    transitionRange.setSkewForCentre (60.0f);
    addFloat ("transition", "Note Transition", transitionRange, 0.0f, " ms", 0);
    percent ("smoothing", "Pitch Smoothing", 15);
    percent ("sensitivity", "Detection Sensitivity", 50);
    percent ("naturalness", "Naturalness", 0);
    percent ("octaveGuard", "Octave Guard", 70);
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "lowProtect", 1 }, "Low Frequency Protection", false));
    percent ("preserve", "Formant Preserve", 100);
    addFloat ("formant", "Formant Shift", { -12.0f, 12.0f, 0.1f }, 0.0f, " st", 1);
    addFloat ("transpose", "Transpose", { -12.0f, 12.0f, 1.0f }, 0.0f, " st", 0);
    percent ("vibNatural", "Natural Vibrato", 0, 150);
    addFloat ("vibDepth", "Synth Vibrato Depth", { 0.0f, 100.0f, 1.0f }, 0.0f, " ct", 0);
    addFloat ("vibRate", "Synth Vibrato Rate", { 3.0f, 8.0f, 0.1f }, 5.5f, " Hz", 1);
    addFloat ("vibDelay", "Synth Vibrato Delay", { 0.0f, 1000.0f, 1.0f }, 250.0f, " ms", 0);

    StringArray keys, scales;
    for (auto* n : kNoteNames) keys.add (n);
    for (auto& s : kScales) scales.add (s.name);
    scales.add ("Custom");
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "key", 1 }, "Key", keys, 0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "scale", 1 }, "Scale", scales, 0));
    for (int i = 0; i < 12; ++i)
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { "note" + String (i), 1 },
                                                          "Custom Note " + String (kNoteNames[i]), true));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "targetMode", 1 }, "Target",
        StringArray { "Scale", "MIDI (any octave)", "MIDI (exact)", "Manual note" }, 0));
    layout.add (std::make_unique<AudioParameterInt> (ParameterID { "manualNote", 1 }, "Manual Note", 36, 84, 60,
        AudioParameterIntAttributes().withStringFromValueFunction ([] (int v, int)
            { return String (kNoteNames[v % 12]) + String (v / 12 - 1); })));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "range", 1 }, "Voice Range", kRangeNames, 0));
    addFloat ("minHz", "Custom Lowest Pitch", { 50.0f, 400.0f, 1.0f }, 80.0f, " Hz", 0);
    addFloat ("maxHz", "Custom Highest Pitch", { 200.0f, 1500.0f, 1.0f }, 800.0f, " Hz", 0);
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "quality", 1 }, "Processing Mode",
        StringArray { "Low Latency", "High Quality" }, 1));
    addFloat ("output", "Output Gain", { -18.0f, 18.0f, 0.1f }, 0.0f, " dB", 1);
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "bypass", 1 }, "Bypass", false));
    return layout;
}

ParameterManager::ParameterManager (juce::AudioProcessorValueTreeState& s) : state (s)
{
    auto raw = [&] (const juce::String& id)
    {
        auto* p = state.getRawParameterValue (id);
        jassert (p != nullptr);
        return p;
    };
    retune = raw ("retune"); humanize = raw ("humanize"); flex = raw ("flex"); amount = raw ("amount");
    transition = raw ("transition"); smoothing = raw ("smoothing"); sensitivity = raw ("sensitivity");
    naturalness = raw ("naturalness"); octaveGuard = raw ("octaveGuard"); lowProtect = raw ("lowProtect");
    preserve = raw ("preserve"); formant = raw ("formant"); transpose = raw ("transpose");
    vibNatural = raw ("vibNatural"); vibDepth = raw ("vibDepth"); vibRate = raw ("vibRate"); vibDelay = raw ("vibDelay");
    key = raw ("key"); scale = raw ("scale"); targetMode = raw ("targetMode"); manualNote = raw ("manualNote");
    range = raw ("range"); minHz = raw ("minHz"); maxHz = raw ("maxHz"); quality = raw ("quality");
    output = raw ("output"); bypass = raw ("bypass");
    for (int i = 0; i < 12; ++i) notes[i] = raw ("note" + juce::String (i));
}

unsigned ParameterManager::noteMask() const
{
    const int s = juce::roundToInt (get (scale));
    if (s < kCustomScale) return scaleMask (juce::roundToInt (get (key)), s);
    unsigned mask = 0;
    for (int i = 0; i < 12; ++i)
        if (get (notes[i]) > 0.5f) mask |= 1u << i;
    return mask;
}

void ParameterManager::toggleNote (int note)
{
    const unsigned mask = noteMask() ^ (1u << note);
    auto set = [&] (const juce::String& id, float value)
    {
        auto* p = state.getParameter (id);
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (value));
        p->endChangeGesture();
    };
    for (int i = 0; i < 12; ++i) set ("note" + juce::String (i), (mask >> i) & 1u ? 1.0f : 0.0f);
    set ("scale", (float) kCustomScale);
}

Parameters ParameterManager::read() const
{
    Parameters p;
    p.retuneMs = get (retune);
    p.humanize = get (humanize) / 100.0;
    p.flex = get (flex) / 100.0;
    p.amount = get (amount) / 100.0;
    p.transitionMs = get (transition);
    p.smoothing = get (smoothing) / 100.0;
    p.sensitivity = get (sensitivity) / 100.0;
    p.naturalness = get (naturalness) / 100.0;
    p.octaveGuard = get (octaveGuard) / 100.0;
    p.lowProtect = get (lowProtect) > 0.5f;
    p.formantPreserve = get (preserve) / 100.0;
    p.formantShiftSt = get (formant);
    p.transposeSt = get (transpose);
    p.vibratoNatural = get (vibNatural) / 100.0;
    p.vibratoCents = get (vibDepth);
    p.vibratoRateHz = get (vibRate);
    p.vibratoDelayMs = get (vibDelay);
    p.noteMask = noteMask();
    p.targetMode = (TargetMode) juce::roundToInt (get (targetMode));
    p.manualNote = juce::roundToInt (get (manualNote));
    const int r = juce::roundToInt (get (range));
    p.minHz = r < kCustomRange ? kRanges[r][0] : get (minHz);
    p.maxHz = r < kCustomRange ? kRanges[r][1] : get (maxHz);
    p.quality = get (quality) > 0.5f ? Quality::High : Quality::LowLatency;
    p.outputGainDb = get (output);
    p.bypass = get (bypass) > 0.5f;
    return p;
}

} // namespace bron
