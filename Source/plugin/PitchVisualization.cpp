#include "PitchVisualization.h"

namespace bron {

juce::String PitchVisualization::noteName (double midi)
{
    const int n = juce::roundToInt (midi);
    return juce::String (kNoteNames[((n % 12) + 12) % 12]) + juce::String (n / 12 - 1);
}

void PitchVisualization::update()
{
    std::array<Frame, 256> incoming;
    bool any = false;
    for (int n; (n = processor.readFrames (incoming.data(), (int) incoming.size())) > 0;)
    {
        any = true;
        for (int i = 0; i < n; ++i)
        {
            latest = incoming[(size_t) i];
            history[(size_t) head] = latest;
            head = (head + 1) % kHistory;
            if (latest.voiced) viewCentre += (latest.inMidi - viewCentre) * 0.004;
        }
    }
    if (any) idle = 0;
    else if (++idle > 8) latest.voiced = false;   // transport stopped
    repaint();
}

void PitchVisualization::paint (juce::Graphics& g)
{
    auto area = getLocalBounds().toFloat();
    g.setColour (juce::Colour (0x9915111e));     // translucent so the ball shows through
    g.fillRoundedRectangle (area, 10.0f);
    g.setColour (colours::outline);
    g.drawRoundedRectangle (area.reduced (0.5f), 10.0f, 1.0f);

    auto side = area.removeFromRight (190.0f).reduced (14.0f, 10.0f);
    auto plot = area.reduced (8.0f);
    auto keys = plot.removeFromLeft (34.0f);

    const double span = 14.0;                    // semitones shown
    const double low = viewCentre - span * 0.5;
    auto yFor = [&] (double midi) { return plot.getBottom() - (float) ((midi - low) / span) * plot.getHeight(); };

    const unsigned mask = processor.parameters.noteMask();
    g.saveState();
    g.reduceClipRegion (plot.getUnion (keys).toNearestInt());
    g.setFont (font (10.5f));
    for (int n = (int) low - 1; n <= (int) (low + span) + 1; ++n)
    {
        const bool on = (mask >> (((n % 12) + 12) % 12)) & 1u;
        const float y = yFor (n);
        g.setColour (colours::violet.withAlpha (on ? 0.20f : 0.05f));
        g.drawHorizontalLine (juce::roundToInt (y), plot.getX(), plot.getRight());
        g.setColour (on ? colours::text.withAlpha (0.85f) : colours::dim.withAlpha (0.45f));
        g.drawText (noteName (n), juce::Rectangle<float> (keys.getX(), y - 7, keys.getWidth(), 14), juce::Justification::centredLeft);
    }

    juce::Path in, out, target;
    bool drawing = false;
    for (int i = 0; i < kHistory; ++i)
    {
        const auto& f = history[(size_t) ((head + i) % kHistory)];
        const float x = plot.getX() + plot.getWidth() * (float) i / (float) (kHistory - 1);
        if (! f.voiced) { drawing = false; continue; }
        if (! drawing)
        {
            in.startNewSubPath (x, yFor (f.inMidi));
            out.startNewSubPath (x, yFor (f.outMidi));
            target.startNewSubPath (x, yFor (f.target));
            drawing = true;
        }
        else
        {
            in.lineTo (x, yFor (f.inMidi));
            out.lineTo (x, yFor (f.outMidi));
            target.lineTo (x, yFor (f.target));
        }
    }
    g.setColour (colours::ball.withAlpha (0.55f));
    g.strokePath (target, juce::PathStrokeType (5.0f));
    g.setColour (colours::text.withAlpha (0.55f));
    g.strokePath (in, juce::PathStrokeType (1.4f));
    g.setColour (colours::violet);
    g.strokePath (out, juce::PathStrokeType (2.4f));
    g.restoreState();

    // Legend
    float lx = plot.getX() + 6;
    auto legend = [&] (juce::Colour c, const char* label)
    {
        g.setColour (c);
        g.fillRect (lx, plot.getY() + 7, 14.0f, 3.0f);
        g.setColour (colours::dim);
        g.setFont (font (10.5f));
        g.drawText (label, juce::Rectangle<float> (lx + 18, plot.getY() + 2, 60, 13), juce::Justification::centredLeft);
        lx += 82;
    };
    legend (colours::text.withAlpha (0.6f), "your voice");
    legend (colours::violet, "output");
    legend (colours::ball, "target");

    // Readouts
    g.setColour (colours::outline);
    g.drawVerticalLine ((int) side.getX() - 10, side.getY(), side.getBottom());
    const bool voiced = latest.voiced;
    auto caption = [&] (const char* t)
    {
        g.setColour (colours::dim);
        g.setFont (font (10.5f, true));
        g.drawText (t, side.removeFromTop (13), juce::Justification::centredLeft);
    };
    caption ("DETECTED");
    g.setColour (colours::text);
    g.setFont (font (34.0f, true));
    g.drawText (voiced ? noteName (latest.inMidi) : juce::String ("--"), side.removeFromTop (38), juce::Justification::centredLeft);
    g.setColour (colours::dim);
    g.setFont (font (12.0f));
    g.drawText (voiced ? juce::String (latest.hz, 1) + " Hz" : juce::String ("no pitch"), side.removeFromTop (15), juce::Justification::centredLeft);
    side.removeFromTop (8);
    caption ("TARGET");
    g.setColour (colours::violet);
    g.setFont (font (24.0f, true));
    g.drawText (voiced ? noteName (latest.target) : juce::String ("--"), side.removeFromTop (28), juce::Justification::centredLeft);
    side.removeFromTop (8);

    auto meter = [&] (const char* title, const juce::String& value, double amount, bool centred)
    {
        auto row = side.removeFromTop (13);
        g.setColour (colours::dim);
        g.setFont (font (10.5f, true));
        g.drawText (title, row, juce::Justification::centredLeft);
        g.setColour (colours::text);
        g.drawText (value, row, juce::Justification::centredRight);
        auto bar = side.removeFromTop (6);
        g.setColour (colours::outline);
        g.fillRoundedRectangle (bar, 3.0f);
        g.setColour (colours::violet);
        if (centred)
        {
            const float mid = bar.getCentreX();
            const float to = mid + (float) juce::jlimit (-1.0, 1.0, amount) * bar.getWidth() * 0.5f;
            g.fillRect (juce::jmin (mid, to), bar.getY(), juce::jmax (2.0f, std::abs (to - mid)), bar.getHeight());
        }
        else
            g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * (float) juce::jlimit (0.0, 1.0, amount)), 3.0f);
        side.removeFromTop (9);
    };
    const double deviation = voiced ? (latest.inMidi - latest.target) * 100.0 : 0.0;
    const double applied = voiced ? latest.shiftSt * 100.0 : 0.0;
    meter ("OFF NOTE", juce::String (juce::roundToInt (deviation)) + " ct", deviation / 100.0, true);
    meter ("CORRECTION", juce::String (juce::roundToInt (applied)) + " ct", applied / 100.0, true);
    meter ("CONFIDENCE", juce::String (voiced ? juce::roundToInt (latest.confidence * 100) : 0) + " %",
           voiced ? latest.confidence : 0.0, false);
}

} // namespace bron
