#include "PitchDetectionEngine.h"

namespace bron {

void PitchDetectionEngine::prepare (double sampleRate)
{
    sr = sampleRate;
    decim = std::max (1, (int) (sr / 12000.0));
    dsr = sr / decim;
    full.assign (kSize, 0.0);
    small.assign (kSize, 0.0);
    diff.assign (4096, 0.0);
    cmnd.assign (4096, 1.0);
    lp1.set (0.33 * dsr, sr, 0.5412, false);   // 4th order Butterworth anti-alias
    lp2.set (0.33 * dsr, sr, 1.3066, false);
    setRange (fmin, fmax, protect);
    reset();
}

void PitchDetectionEngine::reset()
{
    std::fill (full.begin(), full.end(), 0.0);
    std::fill (small.begin(), small.end(), 0.0);
    hp.reset(); lp1.reset(); lp2.reset();
    nFull = nSmall = 0;
    phase = 0;
}

void PitchDetectionEngine::setRange (double minHz, double maxHz, bool lowProtect)
{
    fmin = clampd (minHz, 40.0, 1000.0);
    fmax = clampd (maxHz, fmin * 1.5, 1600.0);
    protect = lowProtect;
    hp.set (std::max (20.0, fmin * (protect ? 0.7 : 0.5)), sr, 0.707, true);
}

void PitchDetectionEngine::push (double x)
{
    const double y = lp2.process (lp1.process (hp.process (x)));
    full[(size_t) (nFull++ & kMask)] = y;
    if (++phase >= decim)
    {
        phase = 0;
        small[(size_t) (nSmall++ & kMask)] = y;
    }
}

Detection PitchDetectionEngine::analyse (double previousHz, double octaveGuard)
{
    Detection d;
    const int tauMin = std::max (2, (int) (dsr / fmax));
    const int tauMax = std::min ((int) diff.size() - 2, (int) std::ceil (dsr / fmin) + 1);
    const int w = std::max ((int) (0.012 * dsr), protect ? tauMax * 3 / 2 : tauMax);
    d.spanSamples = (w + tauMax) * decim;

    const int64_t start = nSmall - w - tauMax;
    auto at = [&] (int i) { return start + i < 0 ? 0.0 : small[(size_t) ((start + i) & kMask)]; };

    // Compare the NEWEST window against progressively older ones (keeps transitions responsive).
    double energy = 0;
    for (int i = tauMax; i < tauMax + w; ++i) energy += at (i) * at (i);
    d.rms = std::sqrt (energy / w);
    if (d.rms < 1.0e-6) return d;

    double running = 0;
    cmnd[0] = 1.0;
    for (int tau = 1; tau <= tauMax; ++tau)
    {
        double sum = 0;
        for (int i = tauMax; i < tauMax + w; ++i)
        {
            const double e = at (i) - at (i - tau);
            sum += e * e;
        }
        running += sum;
        cmnd[(size_t) tau] = running > 0 ? sum * tau / running : 1.0;
    }

    // Local minima are the candidate periods.
    double best = 10.0;
    for (int t = tauMin; t < tauMax; ++t) best = std::min (best, cmnd[(size_t) t]);
    const double accept = std::max (0.15, best + 0.08);

    int chosen = -1, nearPrev = -1;
    const double prevTau = previousHz > 0 ? dsr / previousHz : 0;
    for (int t = tauMin; t < tauMax; ++t)
    {
        const double c = cmnd[(size_t) t];
        if (c > cmnd[(size_t) (t - 1)] || c > cmnd[(size_t) (t + 1)]) continue;
        if (c <= accept && chosen < 0) chosen = t;
        if (prevTau > 0 && std::abs (std::log2 (t / prevTau)) < 0.25 && c <= accept + 0.12 * octaveGuard)
            if (nearPrev < 0 || c < cmnd[(size_t) nearPrev]) nearPrev = t;
    }
    // Octave guard: stay with the previous register unless the other candidate is clearly better.
    if (nearPrev >= 0 && (chosen < 0 || cmnd[(size_t) nearPrev] <= cmnd[(size_t) chosen] + 0.1 * octaveGuard))
        chosen = nearPrev;
    if (chosen < 0) return d;

    // Refine at the full sample rate.
    const int centre = chosen * decim;
    const int reach = decim + 1;
    const int fw = w * decim;
    auto fullDiff = [&] (int tau)
    {
        double sum = 0;
        for (int64_t i = nFull - fw; i < nFull; ++i)
        {
            if (i - tau < 0) continue;
            const double e = full[(size_t) (i & kMask)] - full[(size_t) ((i - tau) & kMask)];
            sum += e * e;
        }
        return sum;
    };
    double values[40];
    const int lo = std::max (2, centre - reach), count = std::min (40, 2 * reach + 1);
    int bi = 0;
    for (int k = 0; k < count; ++k)
    {
        values[k] = fullDiff (lo + k);
        if (values[k] < values[bi]) bi = k;
    }
    double period = lo + bi;
    if (bi > 0 && bi < count - 1)
    {
        const double a = values[bi - 1], b = values[bi], c = values[bi + 1], den = a - 2 * b + c;
        if (den > 0) period += 0.5 * (a - c) / den;
    }
    d.hz = sr / period;
    d.aperiodicity = clampd (cmnd[(size_t) chosen], 0.0, 1.0);
    return d;
}

} // namespace bron
