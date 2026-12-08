#include "PluginEditor.h"

namespace bron {

Knob::Knob (juce::AudioProcessorValueTreeState& state, const juce::String& id, const juce::String& title, const juce::String& tip)
{
    label.setText (title, juce::dontSendNotification);
    label.setJustificationType (juce::Justification::centred);
    label.setColour (juce::Label::textColourId, colours::text);
    label.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (label);
    slider.setTooltip (tip + " Double-click to reset.");
    addAndMakeVisible (slider);
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, id, slider);
    auto* p = state.getParameter (id);
    slider.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
}

void Knob::resized()
{
    auto r = getLocalBounds();
    const bool big = getHeight() > 100;
    label.setFont (font (big ? 14.0f : 11.5f, true));
    label.setBounds (r.removeFromTop (big ? 18 : 14));
    // Small knobs put the value beside the dial so the dial stays easy to grab.
    slider.setTextBoxStyle (big ? juce::Slider::TextBoxBelow : juce::Slider::TextBoxRight, false,
                            big ? 84 : 62, big ? 18 : 16);
    slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    slider.setBounds (big ? r : r.withSizeKeepingCentre (112, r.getHeight()));
}

MainPanel::MainPanel (BronTuneProcessor& p) : processor (p), visual (p)
{
    auto& s = processor.state;
    addAndMakeVisible (visual);

    auto add = [&] (std::vector<std::unique_ptr<Knob>>& group, const char* id, const char* title, const char* tip)
    {
        group.push_back (std::make_unique<Knob> (s, id, title, tip));
        addAndMakeVisible (*group.back());
    };
    add (primary, "retune", "RETUNE SPEED", "How fast the voice moves to the note. 0 = instant hard tune.");
    add (primary, "humanize", "HUMANIZE", "Relaxes tuning on long held notes only, so they keep moving.");
    add (primary, "flex", "FLEX TUNE", "Leaves small pitch deviations alone.");
    add (primary, "amount", "CORRECTION", "Overall strength of pitch correction.");

    add (shaping, "preserve", "Formant Keep", "100% keeps your vocal character; 0% lets it follow the pitch.");
    add (shaping, "formant", "Formant", "Smaller (+) or bigger (-) voice without changing pitch.");
    add (shaping, "transpose", "Transpose", "Shift the whole vocal in semitones.");
    add (shaping, "transition", "Transition", "Glide time between target notes.");
    add (shaping, "naturalness", "Naturalness", "Keeps your scoops at the start of each phrase.");
    add (shaping, "smoothing", "Smoothing", "Filters jitter out of the pitch track.");
    add (shaping, "sensitivity", "Sensitivity", "Higher tracks quieter and breathier singing.");
    add (shaping, "octaveGuard", "Octave Guard", "Resists sudden octave jumps.");

    add (vibrato, "vibNatural", "Own Vibrato", "How much of your vibrato survives. 0 = flat.");
    add (vibrato, "vibDepth", "Add Depth", "Depth of added synthetic vibrato.");
    add (vibrato, "vibRate", "Add Rate", "Speed of added vibrato.");
    add (vibrato, "vibDelay", "Add Delay", "How long a note is held before added vibrato fades in.");

    setupCombo (key, "key", "Key");
    setupCombo (scale, "scale", "Scale");
    setupCombo (quality, "quality", "High Quality looks further ahead; Low Latency is for recording.");
    setupCombo (range, "range", "Pick your register: better tracking and less latency.");
    setupCombo (target, "targetMode", "What to tune to. With no MIDI keys held, the scale is used.");
    manual.setTooltip ("Note used in Manual mode.");
    for (int n = 36; n <= 84; ++n) manual.addItem (juce::String (kNoteNames[n % 12]) + juce::String (n / 12 - 1), n - 35);
    addAndMakeVisible (manual);
    comboAttachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (s, "manualNote", manual));

    preset.setTooltip ("Presets");
    preset.onChange = [this] { choosePreset(); };
    addAndMakeVisible (preset);
    fillPresetBox();
    save.onClick = [this] { savePreset(); };
    addAndMakeVisible (save);

    for (int i = 0; i < 12; ++i)
    {
        notes[(size_t) i].setButtonText (kNoteNames[i]);
        notes[(size_t) i].setTooltip ("Enable or disable this note (switches Scale to Custom).");
        notes[(size_t) i].onClick = [this, i] { processor.parameters.toggleNote (i); };
        addAndMakeVisible (notes[(size_t) i]);
    }

    auto setupSlider = [&] (juce::Slider& slider, const char* id, const char* tip)
    {
        slider.setSliderStyle (juce::Slider::LinearBar);
        slider.setTooltip (tip);
        addAndMakeVisible (slider);
        sliderAttachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (s, id, slider));
    };
    setupSlider (minHz, "minHz", "Lowest pitch to look for (Custom range).");
    setupSlider (maxHz, "maxHz", "Highest pitch to look for (Custom range).");
    setupSlider (output, "output", "Output gain.");

    lowProtect.setClickingTogglesState (true);
    lowProtect.setTooltip ("Longer analysis for steadier tracking of low voices.");
    bypass.setClickingTogglesState (true);
    addAndMakeVisible (lowProtect);
    addAndMakeVisible (bypass);
    lowAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (s, "lowProtect", lowProtect);
    bypassAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (s, "bypass", bypass);

    setSize (kWidth, kHeight);
    timerCallback();
    startTimerHz (30);
}

void MainPanel::setupCombo (juce::ComboBox& box, const juce::String& id, const juce::String& tip)
{
    auto* choice = dynamic_cast<juce::AudioParameterChoice*> (processor.state.getParameter (id));
    jassert (choice != nullptr);
    box.addItemList (choice->choices, 1);
    box.setTooltip (tip);
    addAndMakeVisible (box);
    comboAttachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (processor.state, id, box));
}

void MainPanel::fillPresetBox()
{
    preset.clear (juce::dontSendNotification);
    const auto factory = PresetManager::factoryNames();
    preset.addSectionHeading ("Factory");
    for (int i = 0; i < factory.size(); ++i) preset.addItem (factory[i], i + 1);
    userNames = processor.presets.userNames();
    if (! userNames.isEmpty())
    {
        preset.addSectionHeading ("Yours");
        for (int i = 0; i < userNames.size(); ++i) preset.addItem (userNames[i], 1000 + i);
    }
}

void MainPanel::choosePreset()
{
    const int id = preset.getSelectedId();
    if (id >= 1000) processor.presets.loadUser (userNames[id - 1000]);
    else if (id > 0) processor.presets.loadFactory (id - 1);
}

void MainPanel::savePreset()
{
    saveWindow = std::make_unique<juce::AlertWindow> ("Save preset", "Name your sound:", juce::MessageBoxIconType::NoIcon, this);
    saveWindow->addTextEditor ("name", "My Tune");
    saveWindow->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    saveWindow->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    addAndMakeVisible (*saveWindow);
    saveWindow->setCentrePosition (getWidth() / 2, getHeight() / 2);
    saveWindow->enterModalState (true, juce::ModalCallbackFunction::create (
        [safe = juce::Component::SafePointer<MainPanel> (this)] (int result)
        {
            if (safe == nullptr || safe->saveWindow == nullptr) return;
            safe->saveWindow->setVisible (false);
            if (result == 1 && safe->processor.presets.saveUser (safe->saveWindow->getTextEditorContents ("name")))
                safe->fillPresetBox();
        }), false);
}

void MainPanel::timerCallback()
{
    visual.update();
    const unsigned mask = processor.parameters.noteMask();
    for (int i = 0; i < 12; ++i)
        notes[(size_t) i].setToggleState ((mask >> i) & 1u, juce::dontSendNotification);

    const auto name = processor.presets.currentName();
    if (preset.getText() != name && ! preset.isPopupActive())
    {
        preset.setSelectedId (0, juce::dontSendNotification);
        preset.setText (name, juce::dontSendNotification);
    }

    const auto params = processor.parameters.read();
    const bool customRange = range.getSelectedItemIndex() == kCustomRange;
    minHz.setEnabled (customRange);
    maxHz.setEnabled (customRange);
    manual.setEnabled (params.targetMode == TargetMode::Manual);
    const double sr = processor.getSampleRate() > 0 ? processor.getSampleRate() : 48000.0;
    const int latency = BronTuneEngine::latencyFor (sr, params);
    const auto text = juce::String (1000.0 * latency / sr, 1) + " ms  (" + juce::String (latency) + " smp)";
    meterIn = juce::jmax (processor.takePeak (false), meterIn * 0.85f);
    meterOut = juce::jmax (processor.takePeak (true), meterOut * 0.85f);
    latencyText = text;
    repaint (0, 640, getWidth(), 80);
}

void MainPanel::drawBasketball (juce::Graphics& g, juce::Point<float> c, float r)
{
    const auto bounds = juce::Rectangle<float> (r * 2, r * 2).withCentre (c);
    g.setGradientFill (juce::ColourGradient (colours::purple.withAlpha (0.30f), c.x, c.y,
                                             colours::purple.withAlpha (0.0f), c.x + r * 1.35f, c.y, true));
    g.fillEllipse (bounds.expanded (r * 0.35f));

    juce::ColourGradient body (juce::Colour (0xfff08a3a), c.x - r * 0.4f, c.y - r * 0.45f,
                               juce::Colour (0xff5a2108), c.x + r * 0.9f, c.y + r * 0.9f, true);
    body.addColour (0.55, colours::ball);
    g.setGradientFill (body);
    g.fillEllipse (bounds);

    // Pebbled leather
    juce::Random random (23);
    g.setColour (juce::Colours::black.withAlpha (0.13f));
    for (int i = 0; i < 2600; ++i)
    {
        const float radius = r * 0.985f * std::sqrt (random.nextFloat());
        const float angle = random.nextFloat() * juce::MathConstants<float>::twoPi;
        g.fillEllipse (c.x + radius * std::cos (angle), c.y + radius * std::sin (angle), 2.4f, 2.4f);
    }

    juce::Path clip;
    clip.addEllipse (bounds);
    g.saveState();
    g.reduceClipRegion (clip);
    juce::Path seams;
    seams.startNewSubPath (c.x, c.y - r);
    seams.lineTo (c.x, c.y + r);
    seams.startNewSubPath (c.x - r, c.y);
    seams.lineTo (c.x + r, c.y);
    for (float side : { -1.0f, 1.0f })
    {
        seams.startNewSubPath (c.x + side * r * 0.72f, c.y - r * 0.72f);
        seams.cubicTo (c.x + side * r * 0.34f, c.y - r * 0.34f, c.x + side * r * 0.34f, c.y + r * 0.34f,
                       c.x + side * r * 0.72f, c.y + r * 0.72f);
    }
    g.setColour (colours::seam);
    g.strokePath (seams, juce::PathStrokeType (r * 0.028f, juce::PathStrokeType::curved));
    g.restoreState();
    g.drawEllipse (bounds, r * 0.02f);
}

void MainPanel::paint (juce::Graphics& g)
{
    g.fillAll (colours::background);
    drawBasketball (g, { 480.0f, 330.0f }, 272.0f);

    g.setColour (colours::text);
    g.setFont (font (30.0f, true));
    g.drawText ("BRON TUNE", 20, 10, 220, 34, juce::Justification::centredLeft);
    g.setColour (colours::violet);
    g.setFont (font (11.0f, true));
    g.drawText ("HACHITUNE  |  VOCAL PITCH ENGINE", 21, 43, 230, 14, juce::Justification::centredLeft);

    auto caption = [&] (const juce::String& t, int x, int y, int w)
    {
        g.setColour (colours::dim);
        g.setFont (font (10.0f, true));
        g.drawText (t, x, y, w, 12, juce::Justification::centredLeft);
    };
    caption ("PRESET", 262, 12, 100);
    caption ("KEY", 560, 12, 60);
    caption ("SCALE", 640, 12, 100);
    caption ("MODE", 806, 12, 100);

    // Panels
    auto panelAt = [&] (juce::Rectangle<float> r, float alpha)
    {
        g.setColour (juce::Colour (0xff15111e).withAlpha (alpha));
        g.fillRoundedRectangle (r, 10.0f);
        g.setColour (colours::outline);
        g.drawRoundedRectangle (r, 10.0f, 1.0f);
    };
    panelAt ({ 12, 378, 936, 130 }, 0.62f);
    panelAt ({ 12, 516, 622, 122 }, 0.86f);
    panelAt ({ 642, 516, 306, 122 }, 0.86f);
    panelAt ({ 12, 646, 936, 64 }, 0.92f);

    caption ("VOICE RANGE", 24, 654, 100);
    caption ("CUSTOM LOW / HIGH", 150, 654, 140);
    caption ("TARGET", 410, 654, 100);
    caption ("OUTPUT", 632, 654, 80);
    caption ("LATENCY", 740, 654, 80);
    g.setColour (colours::text);
    g.setFont (font (12.0f));
    g.drawText (latencyText, 740, 670, 130, 22, juce::Justification::centredLeft);

    auto level = [&] (const char* name, float peak, int y)
    {
        caption (name, 876, y - 3, 24);
        const float db = juce::Decibels::gainToDecibels (peak, -60.0f);
        g.setColour (colours::outline);
        g.fillRect (898, y, 40, 6);
        g.setColour (db > -0.5f ? colours::ball : colours::violet);
        g.fillRect (898, y, juce::roundToInt (40 * juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f)), 6);
    };
    level ("IN", meterIn, 670);
    level ("OUT", meterOut, 686);
}

void MainPanel::resized()
{
    preset.setBounds (262, 28, 200, 28);
    save.setBounds (468, 28, 60, 28);
    key.setBounds (560, 28, 72, 28);
    scale.setBounds (640, 28, 156, 28);
    quality.setBounds (806, 28, 138, 28);

    visual.setBounds (12, 68, 936, 262);
    for (int i = 0; i < 12; ++i) notes[(size_t) i].setBounds (12 + i * 78, 340, 76, 28);

    for (size_t i = 0; i < primary.size(); ++i) primary[i]->setBounds (60 + (int) i * 230, 384, 150, 120);
    for (size_t i = 0; i < shaping.size(); ++i)
        shaping[i]->setBounds (24 + (int) (i % 4) * 152, 519 + (int) (i / 4) * 59, 142, 58);
    for (size_t i = 0; i < vibrato.size(); ++i)
        vibrato[i]->setBounds (652 + (int) (i % 2) * 146, 519 + (int) (i / 2) * 59, 140, 58);

    range.setBounds (24, 670, 112, 26);
    minHz.setBounds (150, 670, 78, 26);
    maxHz.setBounds (232, 670, 78, 26);
    lowProtect.setBounds (320, 670, 80, 26);
    target.setBounds (410, 670, 140, 26);
    manual.setBounds (554, 670, 68, 26);
    output.setBounds (632, 670, 96, 26);
    bypass.setBounds (806, 650, 62, 18);
}

} // namespace bron

BronTuneEditor::BronTuneEditor (BronTuneProcessor& p) : AudioProcessorEditor (p), panel (p)
{
    setLookAndFeel (&lookAndFeel);
    addAndMakeVisible (panel);
    setResizable (true, true);
    setResizeLimits (720, 540, 1536, 1152);
    getConstrainer()->setFixedAspectRatio ((double) bron::MainPanel::kWidth / bron::MainPanel::kHeight);
    setSize (bron::MainPanel::kWidth, bron::MainPanel::kHeight);
}

BronTuneEditor::~BronTuneEditor() { setLookAndFeel (nullptr); }

void BronTuneEditor::resized()
{
    panel.setTransform (juce::AffineTransform::scale ((float) getWidth() / bron::MainPanel::kWidth));
}
