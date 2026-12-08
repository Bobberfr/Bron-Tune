// F0 estimation: YIN (cumulative mean normalised difference) on a decimated copy of the input,
// refined with parabolic interpolation at the full sample rate. Harmonics are rejected by taking
// the shortest period that explains the signal, not the strongest spectral peak.
#pragma once
#include "Common.h"

namespace bron {

struct Detection
{
    double hz = 0.0;
    double aperiodicity = 1.0;  // 0 = perfectly periodic
    double rms = 0.0;
    int    spanSamples = 0;     // length of audio the estimate was made from (full rate)
};

class PitchDetectionEngine
{
public:
    void prepare (double sampleRate);
    void reset();
    void setRange (double minHz, double maxHz, bool lowProtect);
    void push (double x);                         // call for every input sample
    Detection analyse (double previousHz, double octaveGuard);

    // Low-passed signal, also used to align pitch marks.
    double filtered (int64_t index) const { return full[(size_t) (index & kMask)]; }
    int decimation() const { return decim; }
    int64_t samples() const { return nFull; }

private:
    static constexpr int kSize = 1 << 16, kMask = kSize - 1;
    double sr = 48000, dsr = 12000, fmin = 65, fmax = 1100;
    int decim = 4, phase = 0;
    bool protect = false;
    Biquad hp, lp1, lp2;
    std::vector<double> full, small, diff, cmnd;
    int64_t nFull = 0, nSmall = 0;
};

} // namespace bron
