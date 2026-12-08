// Chooses the note to tune towards: scale / custom notes, held MIDI notes, or a manual note.
#pragma once
#include "Common.h"

namespace bron {

class NoteTargetSelector
{
public:
    void reset() { current = -1; }
    void clearMidi() { numHeld = 0; }

    void noteOn (int note)
    {
        noteOff (note);
        if (numHeld < (int) held.size()) held[(size_t) numHeld++] = note;
    }
    void noteOff (int note)
    {
        int w = 0;
        for (int i = 0; i < numHeld; ++i)
            if (held[(size_t) i] != note) held[(size_t) w++] = held[(size_t) i];
        numHeld = w;
    }

    // Returns false if there is nothing to correct towards (no notes enabled).
    bool select (double midi, const Parameters& p, double& target, bool settled)
    {
        if (p.targetMode == TargetMode::Manual) { target = p.manualNote; return true; }

        const bool useMidi = (p.targetMode == TargetMode::MidiAnyOctave || p.targetMode == TargetMode::MidiExact)
                             && numHeld > 0;   // with no keys held, fall back to the scale
        if (useMidi)
        {
            const int note = held[(size_t) (numHeld - 1)];
            target = p.targetMode == TargetMode::MidiExact ? note : note + 12.0 * std::round ((midi - note) / 12.0);
            return true;
        }
        if ((p.noteMask & 0xFFF) == 0) return false;

        int best = -1;
        double bestDist = 1.0e9;
        const int centre = (int) std::lround (midi);
        for (int n = centre - 12; n <= centre + 12; ++n)
        {
            if (! enabled (n, p.noteMask)) continue;
            const double dist = std::abs (midi - n);
            if (dist < bestDist) { bestDist = dist; best = n; }
        }
        // Hysteresis stops flickering when the singer sits halfway between two notes.
        if (settled && current >= 0 && enabled (current, p.noteMask) && std::abs (midi - current) < bestDist + 0.2)
            best = current;
        current = best;
        target = best;
        return best >= 0;
    }

private:
    static bool enabled (int note, unsigned mask) { return (mask >> (((note % 12) + 12) % 12)) & 1u; }
    std::array<int, 32> held {};
    int numHeld = 0, current = -1;
};

} // namespace bron
