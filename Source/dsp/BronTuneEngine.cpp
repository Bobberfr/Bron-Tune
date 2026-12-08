#include "BronTuneEngine.h"

namespace bron {

void BronTuneEngine::prepare (double sampleRate, const Parameters& p)
{
    sr = sampleRate;
    hop = std::max (16, (int) std::lround (sr * 0.00267));
    fadeStep = 1.0 / (0.01 * sr);
    detector.prepare (sr);
    correction.prepare (sr / hop);
    shifter.prepare (sr);
    rangeMin = rangeMax = 0;
    delay = latencyFor (sr, p);
    configure (p);
    gain = std::pow (10.0, p.outputGainDb / 20.0);
    bypassMix = p.bypass ? 1.0 : 0.0;
    reset();
}

void BronTuneEngine::reset()
{
    detector.reset();
    confidence.reset();
    correction.reset();
    correction.selector.clearMidi();
    shifter.reset();
    shifter.setDelay (delay);
    time = 0;
    hopCount = 0;
    fadeIn = 1.0;
    lastFrame = {};
}

void BronTuneEngine::configure (const Parameters& p)
{
    if (p.minHz != rangeMin || p.maxHz != rangeMax || p.lowProtect != rangeProtect)
    {
        rangeMin = p.minHz; rangeMax = p.maxHz; rangeProtect = p.lowProtect;
        detector.setRange (rangeMin, rangeMax, rangeProtect);
    }
    const int wanted = latencyFor (sr, p);
    if (wanted != delay)
    {
        // A latency change has to restart the buffers; fade back in so it does not click.
        delay = wanted;
        reset();
        fadeIn = 0;
    }
    shifter.setDelay (delay);
}

void BronTuneEngine::analyse (const Parameters& p)
{
    const double dt = hop / sr;
    const Detection d = detector.analyse (confidence.previous(), p.octaveGuard);
    const auto c = confidence.process (d, p.sensitivity, p.octaveGuard, dt);

    Frame f;
    // The estimate describes the middle of the analysed audio, so stamp it there.
    f.time = std::max<int64_t> (0, time - d.spanSamples / 2);
    f.voiced = c.voiced;
    f.hz = c.hz;
    f.inMidi = c.voiced ? hzToMidi (c.hz) : 0.0;
    f.confidence = c.confidence;
    correction.process (f, p);
    if (f.voiced) f.time = std::max<int64_t> (0, f.time - (int64_t) correction.lag() * hop);
    shifter.addFrame (f);
    lastFrame = f;
}

} // namespace bron
