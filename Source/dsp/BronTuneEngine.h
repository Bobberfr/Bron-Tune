// The complete signal chain: detect -> judge confidence -> pick note -> correct -> shift.
// prepare() allocates; process() never allocates, locks or blocks.
#pragma once
#include "PitchConfidenceAnalyzer.h"
#include "PitchCorrectionEngine.h"
#include "PitchShifter.h"

namespace bron {

class BronTuneEngine
{
public:
    void prepare (double sampleRate, const Parameters& p);
    void reset();
    void noteOn (int n)  { correction.selector.noteOn (n); }
    void noteOff (int n) { correction.selector.noteOff (n); }
    void allNotesOff()   { correction.selector.clearMidi(); }

    static int latencyFor (double sampleRate, const Parameters& p)
    {
        const double longest = sampleRate / clampd (p.minHz, 40.0, 1000.0);
        const double periods = p.quality == Quality::High ? 2.5 : 1.25;
        return (int) std::ceil (longest * periods);
    }
    int latency() const { return delay; }

    // In-place. Parameters are applied at the start of the block.
    template <typename Sample, typename FrameSink>
    void process (Sample* const* data, int channels, int numSamples, const Parameters& p, FrameSink&& sink)
    {
        configure (p);
        channels = std::min (channels, PitchShifter::kMaxChannels);
        if (channels <= 0) return;
        const double gainTarget = std::pow (10.0, p.outputGainDb / 20.0);
        const double bypassTarget = p.bypass ? 1.0 : 0.0;
        const double smooth = onePole (1.0 / sr, 0.005);

        for (int i = 0; i < numSamples; ++i)
        {
            double in[2] = {}, out[2] = {}, dry[2] = {};
            double mono = 0;
            for (int c = 0; c < channels; ++c)
            {
                in[c] = (double) data[c][i];
                if (! std::isfinite (in[c])) in[c] = 0;
                mono += in[c];
            }
            detector.push (mono / channels);
            ++time;
            if (++hopCount >= hop) { hopCount = 0; analyse (p); sink (lastFrame); }

            shifter.process (in, out, dry, channels, detector, p);
            gain += (gainTarget - gain) * smooth;
            bypassMix += (bypassTarget - bypassMix) * smooth;
            fadeIn = std::min (1.0, fadeIn + fadeStep);
            for (int c = 0; c < channels; ++c)
                data[c][i] = (Sample) (fadeIn * (out[c] * gain * (1.0 - bypassMix) + dry[c] * bypassMix));
        }
    }

private:
    void configure (const Parameters& p);
    void analyse (const Parameters& p);

    double sr = 48000, gain = 1, bypassMix = 0, fadeIn = 1, fadeStep = 0.001;
    double rangeMin = 0, rangeMax = 0;
    bool rangeProtect = false;
    int delay = 1024, hop = 128, hopCount = 0;
    int64_t time = 0;
    Frame lastFrame;
    PitchDetectionEngine detector;
    PitchConfidenceAnalyzer confidence;
    PitchCorrectionEngine correction;
    PitchShifter shifter;
};

} // namespace bron
