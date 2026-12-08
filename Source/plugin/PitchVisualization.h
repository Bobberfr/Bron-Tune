// Scrolling pitch display fed only by frames from the audio engine.
#pragma once
#include "LookAndFeel.h"
#include "PluginProcessor.h"

namespace bron {

class PitchVisualization : public juce::Component
{
public:
    explicit PitchVisualization (BronTuneProcessor& p) : processor (p) {}

    void update();                       // called by the editor's timer
    void paint (juce::Graphics&) override;

private:
    static juce::String noteName (double midi);
    BronTuneProcessor& processor;
    static constexpr int kHistory = 900; // about 2.4 seconds
    std::array<Frame, kHistory> history {};
    int head = 0, idle = 0;
    double viewCentre = 60.0;
    Frame latest;
};

} // namespace bron
