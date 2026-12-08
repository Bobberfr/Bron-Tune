#include "PluginProcessor.h"
#include "PluginEditor.h"

BronTuneProcessor::BronTuneProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      state (*this, nullptr, "BronTune", bron::createLayout()),
      parameters (state),
      presets (state)
{
    startTimerHz (10);
}

BronTuneProcessor::~BronTuneProcessor() { stopTimer(); }

bool BronTuneProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet();
    return in == layouts.getMainOutputChannelSet()
        && (in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo());
}

void BronTuneProcessor::prepareToPlay (double sampleRate, int)
{
    engine.prepare (sampleRate, parameters.read());
    engineLatency = engine.latency();
    setLatencySamples (engine.latency());
    prepared = true;
}

void BronTuneProcessor::reset()
{
    if (prepared) engine.reset();
}

// setLatencySamples talks to the host, so it is done here and never on the audio thread.
void BronTuneProcessor::timerCallback()
{
    const int latency = engineLatency.load();
    if (prepared && latency != getLatencySamples()) setLatencySamples (latency);
}

template <typename Sample>
void BronTuneProcessor::run (juce::AudioBuffer<Sample>& buffer, juce::MidiBuffer& midi, bool forceBypass)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    const int channels = juce::jmin (2, getTotalNumInputChannels(), buffer.getNumChannels());
    for (int c = channels; c < buffer.getNumChannels(); ++c) buffer.clear (c, 0, numSamples);
    if (! prepared || channels == 0 || numSamples == 0) return;

    auto params = parameters.read();
    params.bypass = params.bypass || forceBypass;

    auto notePeak = [&] (std::atomic<float>& peak)
    {
        float m = 0;
        for (int c = 0; c < channels; ++c) m = juce::jmax (m, (float) buffer.getMagnitude (c, 0, numSamples));
        if (m > peak.load()) peak.store (m);
    };
    notePeak (peakIn);

    // Split the block at MIDI events so note changes are sample accurate.
    int position = 0;
    auto renderTo = [&] (int end)
    {
        if (end <= position) return;
        Sample* data[2] = {};
        for (int c = 0; c < channels; ++c) data[c] = buffer.getWritePointer (c) + position;
        engine.process (data, channels, end - position, params, [this] (const bron::Frame& f) { pushFrame (f); });
        position = end;
    };
    for (const auto metadata : midi)
    {
        renderTo (juce::jlimit (0, numSamples, metadata.samplePosition));
        // Read the raw bytes: building a MidiMessage could allocate for sysex.
        if (metadata.numBytes < 3) continue;
        const int status = metadata.data[0] & 0xF0, d1 = metadata.data[1], d2 = metadata.data[2];
        if (status == 0x90 && d2 > 0)                          engine.noteOn (d1);
        else if (status == 0x80 || (status == 0x90 && d2 == 0)) engine.noteOff (d1);
        else if (status == 0xB0 && (d1 == 120 || d1 == 123))    engine.allNotesOff();
    }
    renderTo (numSamples);

    notePeak (peakOut);
    engineLatency = engine.latency();
}

void BronTuneProcessor::pushFrame (const bron::Frame& f)
{
    const auto scope = fifo.write (1);
    if (scope.blockSize1 > 0) queue[(size_t) scope.startIndex1] = f;
}

int BronTuneProcessor::readFrames (bron::Frame* dest, int max)
{
    const auto scope = fifo.read (juce::jmin (max, fifo.getNumReady()));
    int n = 0;
    for (int i = 0; i < scope.blockSize1; ++i) dest[n++] = queue[(size_t) (scope.startIndex1 + i)];
    for (int i = 0; i < scope.blockSize2; ++i) dest[n++] = queue[(size_t) (scope.startIndex2 + i)];
    return n;
}

void BronTuneProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto copy = state.copyState();
    copy.setProperty ("presetName", presets.currentName(), nullptr);
    if (auto xml = copy.createXml()) copyXmlToBinary (*xml, dest);
}

void BronTuneProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (state.state.getType()))
        {
            const auto name = xml->getStringAttribute ("presetName", "Custom");
            state.replaceState (juce::ValueTree::fromXml (*xml));
            presets.setCurrentName (name);
        }
}

juce::AudioProcessorEditor* BronTuneProcessor::createEditor() { return new BronTuneEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new BronTuneProcessor(); }
