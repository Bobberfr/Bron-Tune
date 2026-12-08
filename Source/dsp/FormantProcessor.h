// In pitch-synchronous overlap-add the spectral envelope (formants) lives inside each grain.
// Playing a grain at its original speed keeps the formants; resampling it moves them, without
// changing the pitch (which is set only by how far apart grains are placed).
#pragma once
#include "Common.h"

namespace bron {

struct FormantProcessor
{
    // Read-speed factor for grains: 1 = formants exactly as sung.
    static double grainRate (double pitchRatio, const Parameters& p)
    {
        const double follow = std::pow (pitchRatio, 1.0 - p.formantPreserve);
        return clampd (follow * std::pow (2.0, p.formantShiftSt / 12.0), 0.5, 2.0);
    }
};

} // namespace bron
