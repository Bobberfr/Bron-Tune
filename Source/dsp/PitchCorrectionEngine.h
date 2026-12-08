// Turns a pitch track into a smooth correction trajectory, one value per analysis frame.
#pragma once
#include "NoteTargetSelector.h"
#include "VibratoProcessor.h"

namespace bron {

class PitchCorrectionEngine
{
public:
    NoteTargetSelector selector;

    void prepare (double frameRate) { dt = 1.0 / frameRate; vibrato.prepare (frameRate); reset(); }
    void reset()
    {
        selector.reset();
        silent = 1.0; corr = glide = decisionPitch = lastTarget = noteAge = phraseAge = historyCount = 0;
        vibrato.reset (0);
    }

    void process (Frame& f, const Parameters& p)
    {
        if (! f.voiced)
        {
            silent += dt;
            if (silent > 0.06) { selector.reset(); corr = 0; }
            f.shiftSt = 0; f.target = 0; f.outMidi = 0;
            return;
        }

        // Pitch smoothing: median of the last N measurements removes jitter and spikes.
        for (size_t i = history.size() - 1; i > 0; --i) history[i] = history[i - 1];
        history[0] = f.inMidi;
        const bool onset = silent > 0.06;
        if (onset) historyCount = 0;
        historyCount = std::min (historyCount + 1, (int) history.size());
        const int n = std::min (historyCount, 1 + 2 * (int) std::lround (p.smoothing * 4.0));
        std::array<double, 9> sorted = history;
        std::sort (sorted.begin(), sorted.begin() + n);
        const double midi = sorted[(size_t) (n / 2)];

        if (onset) { vibrato.reset (midi); decisionPitch = midi; phraseAge = noteAge = 0; corr = 0; }
        silent = 0;

        const double vib  = vibrato.extract (midi);
        const double base = midi - vib;
        decisionPitch = std::abs (base - decisionPitch) > 0.8 ? base
                        : decisionPitch + (base - decisionPitch) * onePole (dt, 0.012);

        double target = base;
        const bool haveTarget = selector.select (decisionPitch, p, target, phraseAge > 0.03);

        if (onset) { glide = target; lastTarget = target; }
        if (std::abs (target - lastTarget) > 0.01) { noteAge = 0; lastTarget = target; }
        glide += (target - glide) * onePole (dt, p.transitionMs * 0.001 / 3.0);

        double error = haveTarget ? glide - base : 0.0;
        if (p.flex > 0)
        {
            const double zone = 0.7 * p.flex;      // small deviations are left mostly alone
            error *= error * error / (error * error + zone * zone);
        }

        // Humanize slows retuning only once a note has been held for a while.
        const double sustain = clampd ((noteAge - 0.12) / 0.23, 0.0, 1.0);
        const double tau = p.retuneMs * 0.001 / 3.0 + p.humanize * sustain * 0.25;
        corr += (error - corr) * onePole (dt, tau);

        // Humanize also hands the singer's vibrato back on held notes.
        const double keep = p.vibratoNatural + std::max (0.0, 1.0 - p.vibratoNatural) * p.humanize * sustain;
        const double ease = p.naturalness <= 0 ? 1.0 : clampd (phraseAge / (0.25 * p.naturalness), 0.0, 1.0);
        const double shift = p.amount * (ease * corr)
                             + p.amount * (keep - 1.0) * vib
                             + vibrato.synth (p, noteAge)
                             + p.transposeSt;

        noteAge += dt;
        phraseAge += dt;
        f.target  = glide + p.transposeSt;
        f.shiftSt = clampd (shift, -24.0, 24.0);
        f.inMidi  = midi;                      // grains are spaced from the smoothed pitch
        f.hz      = midiToHz (midi);
        f.outMidi = midi + f.shiftSt;
        lagFrames = n / 2;
    }

private:
    VibratoProcessor vibrato;
    std::array<double, 9> history {};
    double dt = 1.0 / 375, silent = 1, corr = 0, glide = 0, decisionPitch = 0, lastTarget = 0,
           noteAge = 0, phraseAge = 0;
    int historyCount = 0, lagFrames = 0;

public:
    int lag() const { return lagFrames; }   // delay added by the median, in frames
};

} // namespace bron
