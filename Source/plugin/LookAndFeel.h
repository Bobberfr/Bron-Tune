#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace bron {

namespace colours
{
    inline const juce::Colour background { 0xff0d0b12 }, panel { 0xcc15111e }, outline { 0xff2e2640 },
        purple { 0xff7a3df0 }, violet { 0xffb58cff }, text { 0xfff1ecff }, dim { 0xff9b92b3 },
        ball { 0xffd9661f }, seam { 0xff050308 };
}

inline juce::Font font (float size, bool bold = false)
{
    return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
}

class LookAndFeel : public juce::LookAndFeel_V4
{
public:
    LookAndFeel()
    {
        using namespace colours;
        setColour (juce::Slider::textBoxTextColourId, text);
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::thumbColourId, violet);
        setColour (juce::Slider::trackColourId, purple);
        setColour (juce::Slider::backgroundColourId, outline);
        setColour (juce::ComboBox::backgroundColourId, juce::Colour (0xee191424));
        setColour (juce::ComboBox::outlineColourId, outline);
        setColour (juce::ComboBox::textColourId, text);
        setColour (juce::ComboBox::arrowColourId, violet);
        setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff191424));
        setColour (juce::PopupMenu::highlightedBackgroundColourId, purple);
        setColour (juce::PopupMenu::textColourId, text);
        setColour (juce::TextButton::buttonColourId, juce::Colour (0xee191424));
        setColour (juce::TextButton::buttonOnColourId, purple);
        setColour (juce::TextButton::textColourOffId, text);
        setColour (juce::TextButton::textColourOnId, juce::Colours::white);
        setColour (juce::TooltipWindow::backgroundColourId, juce::Colour (0xff221b31));
        setColour (juce::TooltipWindow::textColourId, text);
        setColour (juce::AlertWindow::backgroundColourId, juce::Colour (0xff191424));
        setColour (juce::AlertWindow::textColourId, text);
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                           float start, float end, juce::Slider& s) override
    {
        const auto bounds = juce::Rectangle<int> (x, y, w, h).toFloat().reduced (4.0f);
        const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
        const auto c = bounds.getCentre();
        const float angle = start + pos * (end - start);
        const float thickness = juce::jmax (3.0f, radius * 0.13f);
        const float arc = radius - thickness * 0.5f;

        g.setColour (juce::Colour (0xf0120e1a));
        g.fillEllipse (juce::Rectangle<float> (radius * 2, radius * 2).withCentre (c));
        juce::Path track, value;
        track.addCentredArc (c.x, c.y, arc, arc, 0, start, end, true);
        g.setColour (colours::outline);
        g.strokePath (track, juce::PathStrokeType (thickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // Bipolar controls (formant, transpose, gain) fill from the centre.
        const bool bipolar = s.getMinimum() < 0;
        const float from = bipolar ? (start + end) * 0.5f : start;
        value.addCentredArc (c.x, c.y, arc, arc, 0, juce::jmin (from, angle), juce::jmax (from, angle), true);
        g.setColour (colours::purple.withAlpha (0.30f));
        g.strokePath (value, juce::PathStrokeType (thickness * 2.1f));
        g.setColour (colours::violet);
        g.strokePath (value, juce::PathStrokeType (thickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        const juce::Point<float> dir (std::sin (angle), -std::cos (angle));
        g.setColour (colours::text);
        g.drawLine (juce::Line<float> (c + dir * (radius * 0.28f), c + dir * (radius * 0.68f)), juce::jmax (2.0f, radius * 0.08f));
    }
};

} // namespace bron
