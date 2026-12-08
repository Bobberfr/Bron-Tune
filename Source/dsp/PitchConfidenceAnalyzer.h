// Decides whether a measurement can be trusted. Unreliable frames hold the last good pitch
// briefly instead of jumping; sudden octave-sized leaps must persist before they are believed.
#pragma once
#include "PitchDetectionEngine.h"

namespace bron {

class PitchConfidenceAnalyzer
{
public:
    struct Result { bool voiced = false; double hz = 0.0; double confidence = 0.0; };

    void reset() { lastHz = 0; held = 0; pending = 0; }
    double previous() const { return lastHz; }

    Result process (const Detection& d, double sensitivity, double octaveGuard, double dt)
    {
        const double gateDb = -42.0 - 30.0 * sensitivity;      // -42 .. -72 dBFS
        const double maxAp  = 0.18 + 0.30 * sensitivity;       // breathier at higher sensitivity
        const double db = 20.0 * std::log10 (d.rms + 1.0e-12);
        const double confidence = clampd (1.0 - d.aperiodicity, 0.0, 1.0);
        // Hysteresis: easier to stay voiced than to become voiced.
        const bool good = d.hz > 0 && db > gateDb - (lastHz > 0 ? 6.0 : 0.0)
                          && d.aperiodicity < maxAp + (lastHz > 0 ? 0.1 : 0.0);
        if (! good)
        {
            held += dt;
            if (lastHz > 0 && held < 0.025 && db > gateDb - 6.0)
                return { true, lastHz, confidence };
            lastHz = 0; pending = 0;
            return { false, 0.0, confidence };
        }
        held = 0;
        if (lastHz > 0)
        {
            const double jump = std::abs (12.0 * std::log2 (d.hz / lastHz));
            if (jump > 10.0 && std::abs (jump - 12.0 * std::round (jump / 12.0)) < 1.0)
            {
                pending += dt;
                if (pending < 0.04 * octaveGuard)
                    return { true, lastHz, confidence * 0.5 };
            }
        }
        pending = 0;
        lastHz = d.hz;
        return { true, d.hz, confidence };
    }

private:
    double lastHz = 0, held = 0, pending = 0;
};

} // namespace bron
