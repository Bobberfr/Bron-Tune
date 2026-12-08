// TD-PSOLA pitch shifter. Pitch marks are tracked on the input one period apart (aligned by
// cross-correlation), and two-period Hann grains are re-spaced at the target period.
#pragma once
#include "PitchDetectionEngine.h"
#include "FormantProcessor.h"

namespace bron {

class PitchShifter
{
public:
    static constexpr int kSize = 1 << 17, kMask = kSize - 1, kMarks = 1024, kFrames = 512;
    static constexpr int kMaxChannels = 2;

    void prepare (double sampleRate);
    void reset();
    void setDelay (int samples) { delay = samples; }

    void addFrame (const Frame& f) { frames[(size_t) (numFrames++ % kFrames)] = f; }

    // One sample in, one sample (delayed by the reported latency) out.
    void process (const double* in, double* out, double* dry, int channels,
                  const PitchDetectionEngine& detector, const Parameters& p);

private:
    const Frame* frameAt (int64_t time) const;
    void updateMarks (const PitchDetectionEngine& detector);
    // Linear prediction: the residual spikes where the vocal folds close (the excitation instant).
    void updatePredictor (const PitchDetectionEngine& detector);
    bool excitationPeak (const PitchDetectionEngine& detector, int64_t from, int64_t to, int64_t& peak) const;
    static constexpr int kOrder = 14;
    std::array<double, kOrder + 1> predictor {};
    int64_t predictorTime = 0;
    bool placeGrain (int64_t outPos, int channels, const Parameters& p);
    double read (int ch, double pos) const;

    double sr = 48000;
    int delay = 1024;
    std::array<std::vector<double>, kMaxChannels> input, output;
    std::vector<double> weight;
    std::array<int64_t, kMarks> marks {};
    std::array<Frame, kFrames> frames {};
    int64_t now = 0, numMarks = 0, numFrames = 0, lastMark = -1;
    double nextSynth = 0;
    bool synthVoiced = false;
};

} // namespace bron
