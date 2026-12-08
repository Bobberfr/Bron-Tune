#pragma once
#include "ParameterManager.h"
#include "PresetManager.h"
#include "../dsp/BronTuneEngine.h"

class BronTuneProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    BronTuneProcessor();
    ~BronTuneProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout&) const override;

    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer& m) override          { run (b, m, false); }
    void processBlock (juce::AudioBuffer<double>& b, juce::MidiBuffer& m) override         { run (b, m, false); }
    void processBlockBypassed (juce::AudioBuffer<float>& b, juce::MidiBuffer& m) override  { run (b, m, true); }
    void processBlockBypassed (juce::AudioBuffer<double>& b, juce::MidiBuffer& m) override { run (b, m, true); }
    bool supportsDoublePrecisionProcessing() const override { return true; }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Bron Tune"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    juce::AudioProcessorParameter* getBypassParameter() const override { return state.getParameter ("bypass"); }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // Lock-free hand-over of analysis frames to the editor.
    int readFrames (bron::Frame* dest, int max);
    float takePeak (bool outputSide) { return (outputSide ? peakOut : peakIn).exchange (0.0f); }

    juce::AudioProcessorValueTreeState state;
    bron::ParameterManager parameters;
    bron::PresetManager presets;

private:
    template <typename Sample>
    void run (juce::AudioBuffer<Sample>&, juce::MidiBuffer&, bool forceBypass);
    void timerCallback() override;
    void pushFrame (const bron::Frame&);

    bron::BronTuneEngine engine;
    std::atomic<int> engineLatency { 0 };
    std::atomic<float> peakIn { 0 }, peakOut { 0 };
    static constexpr int kQueue = 2048;
    juce::AbstractFifo fifo { kQueue };
    std::array<bron::Frame, kQueue> queue {};
    bool prepared = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BronTuneProcessor)
};
