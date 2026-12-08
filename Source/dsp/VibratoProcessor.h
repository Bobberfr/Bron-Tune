// Separates the singer's own vibrato (about 4-8 Hz) from the pitch track, and generates
// the optional synthetic vibrato.
#pragma once
#include "Common.h"

namespace bron {

class VibratoProcessor
{
public:
    void prepare (double frameRate)
    {
        rate = frameRate;
        const double w = 2.0 * kPi * 5.5 / frameRate, al = std::sin (w) / (2.0 * 0.9), a0 = 1 + al;
        b0 = al / a0; a1 = -2 * std::cos (w) / a0; a2 = (1 - al) / a0;
        reset (0);
    }
    void reset (double midi) { restart (midi); recent.fill (midi); moving = false; }

    // The vibrato component of the pitch track, in semitones.
    double extract (double midi)
    {
        // A note change (jump or quick slide) is not vibrato: it moves further in 30 ms than
        // vibrato can. Without this the filter rings and the target arrives late.
        const double earlier = recent[(size_t) index];
        recent[(size_t) index] = midi;
        index = (index + 1) % (int) recent.size();
        const double moved = std::abs (midi - earlier);
        moving = moved > (moving ? 0.35 : 0.8);
        if (moving) restart (midi);
        const double y = b0 * (midi - x2) - a1 * y1 - a2 * y2;
        x2 = x1; x1 = midi; y2 = y1; y1 = std::abs (y) < 1.0e-18 ? 0 : y;
        return clampd (y, -2.0, 2.0);
    }

    double synth (const Parameters& p, double noteAge)
    {
        phase += 2.0 * kPi * p.vibratoRateHz / rate;
        if (phase > 2.0 * kPi) phase -= 2.0 * kPi;
        const double fade = clampd ((noteAge - p.vibratoDelayMs * 0.001) / 0.2, 0.0, 1.0);
        return std::sin (phase) * fade * p.vibratoCents * 0.01;
    }

private:
    void restart (double midi) { x1 = x2 = midi; y1 = y2 = 0; }
    std::array<double, 11> recent {};
    int index = 0;
    bool moving = false;
    double rate = 375, b0 = 0, a1 = 0, a2 = 0, x1 = 0, x2 = 0, y1 = 0, y2 = 0, phase = 0;
};

} // namespace bron
