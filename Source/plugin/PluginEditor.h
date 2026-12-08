#pragma once
#include "LookAndFeel.h"
#include "PitchVisualization.h"
#include "PluginProcessor.h"

namespace bron {

struct Knob : public juce::Component
{
    Knob (juce::AudioProcessorValueTreeState&, const juce::String& id, const juce::String& title, const juce::String& tip);
    void resized() override;
    juce::Label label;
    juce::Slider slider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

// Everything is laid out at one base size and scaled to the window.
class MainPanel : public juce::Component, private juce::Timer
{
public:
    static constexpr int kWidth = 960, kHeight = 720;
    explicit MainPanel (BronTuneProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh() { timerCallback(); }

private:
    void timerCallback() override;
    void fillPresetBox();
    void choosePreset();
    void savePreset();
    void setupCombo (juce::ComboBox&, const juce::String& id, const juce::String& tip);
    static void drawBasketball (juce::Graphics&, juce::Point<float> centre, float radius);

    BronTuneProcessor& processor;
    PitchVisualization visual;
    std::vector<std::unique_ptr<Knob>> primary, shaping, vibrato;
    juce::ComboBox preset, key, scale, quality, range, target, manual;
    juce::TextButton save { "Save" }, lowProtect { "Low Protect" }, bypass { "Bypass" };
    std::array<juce::TextButton, 12> notes;
    juce::Slider minHz, maxHz, output;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>> comboAttachments;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>> sliderAttachments;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> lowAttachment, bypassAttachment;
    std::unique_ptr<juce::AlertWindow> saveWindow;
    juce::StringArray userNames;
    juce::String latencyText;
    float meterIn = 0, meterOut = 0;
};

} // namespace bron

class BronTuneEditor : public juce::AudioProcessorEditor
{
public:
    explicit BronTuneEditor (BronTuneProcessor&);
    ~BronTuneEditor() override;
    void paint (juce::Graphics& g) override { g.fillAll (bron::colours::background); }
    void resized() override;
    bron::MainPanel& mainPanel() { return panel; }

private:
    bron::LookAndFeel lookAndFeel;
    bron::MainPanel panel;
    juce::TooltipWindow tooltips { this, 600 };
};
