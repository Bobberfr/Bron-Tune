// All automatable parameters, and the translation from them to the engine's plain struct.
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "../dsp/Common.h"
#include "../dsp/Scales.h"

namespace bron {

inline const juce::StringArray kRangeNames { "Auto", "Low", "Baritone", "Tenor", "Alto", "Soprano", "Custom" };
inline constexpr float kRanges[6][2] = { { 65, 1100 }, { 60, 350 }, { 80, 450 }, { 110, 600 }, { 150, 800 }, { 220, 1200 } };
inline constexpr int kCustomRange = 6;
inline constexpr int kCustomScale = kNumScales;

juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

class ParameterManager
{
public:
    explicit ParameterManager (juce::AudioProcessorValueTreeState& state);
    Parameters read() const;               // safe on the audio thread
    unsigned noteMask() const;
    void toggleNote (int note);            // message thread only

private:
    float get (std::atomic<float>* a) const { return a->load (std::memory_order_relaxed); }
    juce::AudioProcessorValueTreeState& state;
    std::atomic<float> *retune, *humanize, *flex, *amount, *transition, *smoothing, *sensitivity, *naturalness,
        *octaveGuard, *lowProtect, *preserve, *formant, *transpose, *vibNatural, *vibDepth, *vibRate, *vibDelay,
        *key, *scale, *targetMode, *manualNote, *range, *minHz, *maxHz, *quality, *output, *bypass;
    std::atomic<float>* notes[12];
};

} // namespace bron
