// Drives the real AudioProcessor the way a DAW would.
#include "../Source/plugin/PluginEditor.h"
#include <cstdio>

static int failures = 0;
static void check (bool ok, const char* name)
{
    std::printf ("%s  %s\n", ok ? "PASS" : "FAIL", name);
    if (! ok) ++failures;
}

static float value (BronTuneProcessor& p, const char* id) { return p.state.getRawParameterValue (id)->load(); }
static void set (BronTuneProcessor& p, const char* id, float v)
{
    auto* q = p.state.getParameter (id);
    q->setValueNotifyingHost (q->convertTo0to1 (v));
}

// Feeds a 213 Hz tone and returns the output frequency from zero crossings.
template <typename Sample>
static double render (BronTuneProcessor& p, int channels, juce::MidiBuffer firstBlockMidi = {})
{
    juce::AudioBuffer<Sample> block (channels, 480);
    double phase = 0, previous = 0;
    std::vector<double> crossings;
    for (int b = 0; b < 150; ++b)
    {
        for (int i = 0; i < 480; ++i)
        {
            const double v = 0.4 * std::sin (phase) + 0.15 * std::sin (2 * phase);
            phase += 2.0 * juce::MathConstants<double>::pi * 213.0 / 48000.0;
            for (int c = 0; c < channels; ++c) block.setSample (c, i, (Sample) v);
        }
        juce::MidiBuffer midi;
        if (b == 0) midi = firstBlockMidi;
        p.processBlock (block, midi);
        for (int i = 0; i < 480; ++i)
        {
            const double v = (double) block.getSample (0, i);
            if (b > 60 && previous < 0 && v >= 0) crossings.push_back (b * 480 + i - 1 + previous / (previous - v));
            previous = v;
        }
    }
    if (crossings.size() < 3) return 0;
    return 48000.0 * (double) (crossings.size() - 1) / (crossings.back() - crossings.front());
}

static bool near (double a, double b) { return std::abs (1200.0 * std::log2 (a / b)) < 8.0; }

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    BronTuneProcessor p;
    p.setPlayConfigDetails (2, 2, 48000, 480);
    p.prepareToPlay (48000, 480);

    check (p.getLatencySamples() == bron::BronTuneEngine::latencyFor (48000, p.parameters.read()), "latency reported to host");

    set (p, "retune", 0);
    check (near (render<float> (p, 2), 207.65), "stereo float: 213 Hz tuned to G#3 (chromatic)");
    p.reset();
    check (near (render<double> (p, 2), 207.65), "double precision path");

    set (p, "key", 0);
    set (p, "scale", (float) bron::scaleIndex ("Major"));
    p.reset();
    check (near (render<float> (p, 2), 220.0), "C major: tuned to A3");

    p.parameters.toggleNote (9);       // switch A off
    check ((int) value (p, "scale") == bron::kCustomScale && (p.parameters.noteMask() & (1u << 9)) == 0, "note toggle makes a custom scale");
    p.reset();
    check (near (render<float> (p, 2), 196.0) || near (render<float> (p, 2), 246.94), "disabled note is never targeted");

    set (p, "targetMode", 2);
    p.reset();
    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::noteOn (1, 64, (juce::uint8) 100), 0);
    check (near (render<float> (p, 2, midi), 329.63), "MIDI input drives the target");
    set (p, "targetMode", 0);

    set (p, "bypass", 1);
    p.reset();
    check (near (render<float> (p, 2), 213.0), "bypass leaves pitch alone");
    set (p, "bypass", 0);

    // every factory preset really changes parameters
    const auto names = bron::PresetManager::factoryNames();
    std::vector<juce::String> seen;
    for (int i = 0; i < names.size(); ++i)
    {
        p.presets.loadFactory (i);
        juce::String fingerprint;
        for (auto* q : p.getParameters()) fingerprint << juce::String (q->getValue(), 4) << ",";
        seen.push_back (fingerprint);
    }
    bool unique = true;
    for (size_t i = 0; i < seen.size(); ++i)
        for (size_t j = i + 1; j < seen.size(); ++j) unique = unique && seen[i] != seen[j];
    check (names.size() == 9 && unique, "nine factory presets, all different");

    p.presets.loadFactory (1);
    set (p, "formant", 3.0f);
    juce::MemoryBlock saved;
    p.getStateInformation (saved);
    p.presets.loadFactory (5);
    p.setStateInformation (saved.getData(), (int) saved.getSize());
    check (std::abs (value (p, "formant") - 3.0f) < 0.05f && std::abs (value (p, "retune") - 28.0f) < 0.05f, "project state recall");

    const juce::String temp = "bron-test-" + juce::String (juce::Random::getSystemRandom().nextInt (1000000));
    check (p.presets.saveUser (temp), "save user preset");
    p.presets.loadFactory (0);
    check (p.presets.loadUser (temp) && std::abs (value (p, "formant") - 3.0f) < 0.05f, "load user preset");
    bron::PresetManager::userFolder().getChildFile (temp + ".brontune").deleteFile();

    set (p, "quality", 0);
    set (p, "range", 3);
    render<float> (p, 2);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
    check (p.getLatencySamples() == bron::BronTuneEngine::latencyFor (48000, p.parameters.read()), "latency updates after mode change");

    p.setPlayConfigDetails (1, 1, 44100, 64);
    p.prepareToPlay (44100, 64);
    juce::AudioBuffer<float> mono (1, 64);
    mono.clear();
    juce::MidiBuffer none;
    p.processBlock (mono, none);
    check (mono.getMagnitude (0, 64) == 0.0f, "mono layout, silence stays silent");

    // Optional: render the editor to a PNG (bron_plugin_tests ui.png)
    set (p, "quality", 1);
    set (p, "range", 0);
    p.setPlayConfigDetails (2, 2, 48000, 480);
    p.prepareToPlay (48000, 480);
    p.presets.loadFactory (3);
    set (p, "key", 9);
    set (p, "scale", (float) bron::scaleIndex ("Minor"));
    std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
    check (editor != nullptr, "editor opens");
    if (argc > 1 && editor != nullptr)
    {
        auto& panel = dynamic_cast<BronTuneEditor&> (*editor).mainPanel();
        juce::AudioBuffer<float> block (2, 480);
        double phase = 0;
        for (int b = 0; b < 260; ++b)
        {
            const double t = b * 0.01;
            const double notes[] = { 222, 262, 247, 294, 222 };
            const double hz = notes[(int) (t / 0.52) % 5] * std::pow (2.0, 0.3 * std::sin (t * 34.0) / 12.0);
            for (int i = 0; i < 480; ++i)
            {
                phase += 2.0 * juce::MathConstants<double>::pi * hz / 48000.0;
                for (int c = 0; c < 2; ++c) block.setSample (c, i, (float) (0.4 * std::sin (phase) + 0.15 * std::sin (2 * phase)));
            }
            p.processBlock (block, none);
            if (b % 20 == 19) panel.refresh();
        }
        panel.refresh();
        const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 2.0f);
        juce::File file = juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]);
        file.deleteFile();
        juce::FileOutputStream stream (file);
        juce::PNGImageFormat().writeImageToStream (image, stream);
    }
    editor.reset();

    std::printf ("\n%d failure(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
