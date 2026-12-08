#include "PitchShifter.h"

namespace bron {

void PitchShifter::prepare (double sampleRate)
{
    sr = sampleRate;
    for (int c = 0; c < kMaxChannels; ++c)
    {
        input[(size_t) c].assign (kSize, 0.0);
        output[(size_t) c].assign (kSize, 0.0);
    }
    weight.assign (kSize, 0.0);
    reset();
}

void PitchShifter::reset()
{
    for (auto& v : input)  std::fill (v.begin(), v.end(), 0.0);
    for (auto& v : output) std::fill (v.begin(), v.end(), 0.0);
    std::fill (weight.begin(), weight.end(), 0.0);
    now = numMarks = numFrames = 0;
    lastMark = -1;
    nextSynth = 0;
    synthVoiced = false;
    predictor.fill (0.0);
    predictorTime = -1000000;
}

const Frame* PitchShifter::frameAt (int64_t time) const
{
    const int64_t oldest = std::max<int64_t> (0, numFrames - kFrames);
    const Frame* result = nullptr;
    for (int64_t i = numFrames - 1; i >= oldest; --i)
    {
        result = &frames[(size_t) (i % kFrames)];
        if (result->time <= time) break;
    }
    return result;
}

void PitchShifter::updatePredictor (const PitchDetectionEngine& det)
{
    const int step = det.decimation();
    const int length = (int) (0.025 * sr) / step;
    const int64_t start = det.samples() - (int64_t) length * step;
    if (start < 0) return;
    predictorTime = det.samples();

    std::array<double, kOrder + 1> r {}, a {}, previous {};
    for (int lag = 0; lag <= kOrder; ++lag)
        for (int i = lag; i < length; ++i)
        {
            const double wa = 0.54 - 0.46 * std::cos (2 * kPi * i / (length - 1));
            const double wb = 0.54 - 0.46 * std::cos (2 * kPi * (i - lag) / (length - 1));
            r[(size_t) lag] += wa * det.filtered (start + (int64_t) i * step) * wb * det.filtered (start + (int64_t) (i - lag) * step);
        }
    if (r[0] <= 1.0e-12) return;
    double error = r[0] * (1.0 + 1.0e-6);
    for (int i = 1; i <= kOrder; ++i)           // Levinson-Durbin
    {
        double k = r[(size_t) i];
        for (int j = 1; j < i; ++j) k -= a[(size_t) j] * r[(size_t) (i - j)];
        k /= error;
        previous = a;
        a[(size_t) i] = k;
        for (int j = 1; j < i; ++j) a[(size_t) j] = previous[(size_t) j] - k * previous[(size_t) (i - j)];
        error *= std::max (1.0e-9, 1.0 - k * k);
    }
    predictor = a;
}

bool PitchShifter::excitationPeak (const PitchDetectionEngine& det, int64_t from, int64_t to, int64_t& peak) const
{
    const int step = det.decimation();
    from = std::max<int64_t> (from, kOrder * step);
    to = std::min<int64_t> (to, det.samples());
    double best = 0, sum = 0;
    for (int64_t n = from; n < to; ++n)
    {
        double e = det.filtered (n);
        for (int k = 1; k <= kOrder; ++k) e -= predictor[(size_t) k] * det.filtered (n - (int64_t) k * step);
        sum += e * e;
        if (std::abs (e) > best) { best = std::abs (e); peak = n; }
    }
    // Only trust a clear spike.
    return to > from && best * best > 6.0 * sum / (double) (to - from);
}

void PitchShifter::updateMarks (const PitchDetectionEngine& det)
{
    for (int guard = 0; guard < 8; ++guard)
    {
        const Frame* f = frameAt (lastMark < 0 ? now : lastMark);
        if (f == nullptr) return;

        if (lastMark < 0 || ! f->voiced)
        {
            // (Re)start: put a mark on the strongest peak of the newest voiced period.
            const Frame* latest = frameAt (now);
            if (latest == nullptr || ! latest->voiced) { lastMark = -1; return; }
            const int period = (int) (sr / latest->hz);
            if (now < 2 * period) return;
            if (lastMark >= 0 && now - lastMark < 2 * period) return;
            int64_t best = now - period;
            updatePredictor (det);
            if (! excitationPeak (det, now - period, now, best))
                for (int64_t i = now - period; i < now; ++i)
                    if (det.filtered (i) > det.filtered (best)) best = i;
            lastMark = best;
            marks[(size_t) (numMarks++ % kMarks)] = best;
            continue;
        }

        const int period = std::max (16, (int) std::lround (sr / f->hz));
        const int search = std::max (2, period / 7);
        const int half = period / 2;
        const int64_t predicted = lastMark + period;
        if (predicted + search + half >= now) return;

        const int step = std::max (1, period / 160);
        auto score = [&] (int offset)
        {
            double xy = 0, yy = 1.0e-12;
            for (int k = -half; k < half; k += step)
            {
                const int64_t a = lastMark + k, b = predicted + offset + k;
                if (a < 0) continue;
                const double y = det.filtered (b);
                xy += det.filtered (a) * y;
                yy += y * y;
            }
            return xy / std::sqrt (yy) - std::abs (offset) * 1.0e-9;
        };
        int bestOffset = 0;
        double bestScore = score (0);
        for (int o = -search; o <= search; o += step)
        {
            const double s = score (o);
            if (s > bestScore) { bestScore = s; bestOffset = o; }
        }
        for (int o = bestOffset - step + 1, end = bestOffset + step; o < end; ++o)
        {
            const double s = score (o);
            if (s > bestScore) { bestScore = s; bestOffset = o; }
        }
        lastMark = predicted + bestOffset;

        // Steer gently towards the excitation instant: best phase for preserving formants.
        if (det.samples() - predictorTime > (int64_t) (0.012 * sr)) updatePredictor (det);
        int64_t peak = lastMark;
        if (excitationPeak (det, lastMark - period / 2, lastMark + period / 2, peak))
        {
            const int64_t limit = std::max (1, period / 16);
            lastMark += std::max (-limit, std::min (limit, peak - lastMark));
        }
        marks[(size_t) (numMarks++ % kMarks)] = lastMark;
    }
}

double PitchShifter::read (int ch, double pos) const
{
    const int64_t i = (int64_t) std::floor (pos);
    const double t = pos - (double) i;
    const auto& v = input[(size_t) ch];
    auto s = [&] (int64_t k) { return v[(size_t) (k & kMask)]; };
    if (t == 0.0) return s (i);
    const double a = s (i - 1), b = s (i), c = s (i + 1), d = s (i + 2);   // Catmull-Rom
    return b + 0.5 * t * (c - a + t * (2 * a - 5 * b + 4 * c - d + t * (3 * (b - c) + d - a)));
}

bool PitchShifter::placeGrain (int64_t outPos, int channels, const Parameters& p)
{
    const int64_t s = (int64_t) std::llround (nextSynth);
    const Frame* f = frameAt (s);

    double centre = nextSynth, rate = 1.0, halfOut = std::min (0.004 * sr, delay * 0.3), hop = 0;
    bool voiced = false;
    double align = 0;

    if (f != nullptr && f->voiced && numMarks > 1)
    {
        const double period = sr / f->hz;
        const double ratio = std::pow (2.0, f->shiftSt / 12.0);
        rate = FormantProcessor::grainRate (ratio, p);
        const double outPeriod = period / ratio;
        // Two periods wide, limited by the latency budget, but always wide enough to overlap.
        double h = std::min (period / rate, (delay - 4.0) / (1.0 + rate));
        h = std::max (h, std::min (outPeriod * 0.55, (delay - 4.0) / (1.0 + rate)));

        // Nearest pitch mark whose grain is already fully recorded.
        const int64_t oldest = std::max<int64_t> (0, numMarks - kMarks);
        int64_t chosen = -1, index = -1;
        double bestDist = 1.0e12;
        for (int64_t i = numMarks - 1; i >= oldest; --i)
        {
            const int64_t m = marks[(size_t) (i % kMarks)];
            if ((double) m + 0.1 * period + h * rate + 3 > (double) now) continue;
            const double dist = std::abs ((double) m + 0.1 * period - nextSynth);
            if (dist < bestDist) { bestDist = dist; chosen = m; index = i; }
            else if (m < s) break;
        }
        if (chosen >= 0 && bestDist < 2.5 * period + delay)
        {
            voiced = true;
            centre = (double) chosen + 0.1 * period;
            halfOut = h;
            hop = outPeriod;
            // No shift requested: follow the input's own marks so the signal stays untouched.
            if (std::abs (f->shiftSt) < 0.001 && std::abs (rate - 1.0) < 1.0e-6 && index + 1 < numMarks)
            {
                const double own = (double) (marks[(size_t) ((index + 1) % kMarks)] - chosen);
                if (own > period * 0.7 && own < period * 1.3) hop = own;
            }
            if (std::abs (f->shiftSt) < 0.001 && std::abs (rate - 1.0) < 1.0e-6)
            {
                // Creep into phase with the input; a hard jump would click.
                if (std::abs (centre - nextSynth) < period * 0.5)
                    align = clampd (centre - nextSynth, -period * 0.08, period * 0.08);
            }
        }
        else
        {
            rate = 1.0;
        }
    }

    if (! voiced) hop = halfOut;     // 50% overlap Hann = exact reconstruction for unvoiced sound
    // Schedule each grain as late as possible, so it can use the most recent audio.
    if (nextSynth - halfOut > (double) outPos) return false;
    synthVoiced = voiced;
    nextSynth += align;

    const double at = nextSynth;
    const int64_t outStart = std::max<int64_t> ((int64_t) std::ceil (at - halfOut), std::max<int64_t> (0, now - delay));
    const int64_t outEnd = (int64_t) std::floor (at + halfOut);
    for (int64_t n = outStart; n <= outEnd; ++n)
    {
        const double rel = (double) n - at;
        const double win = 0.5 + 0.5 * std::cos (kPi * rel / halfOut);
        const double src = voiced ? centre + rel * rate : (double) n;
        if (src < 0 || src > (double) (now - 1)) continue;
        const size_t w = (size_t) (n & kMask);
        for (int c = 0; c < channels; ++c) output[(size_t) c][w] += win * read (c, src);
        weight[w] += win;
    }
    nextSynth += std::max (8.0, hop);
    return true;
}

void PitchShifter::process (const double* in, double* out, double* dry, int channels,
                            const PitchDetectionEngine& det, const Parameters& p)
{
    for (int c = 0; c < channels; ++c) input[(size_t) c][(size_t) (now & kMask)] = in[c];
    ++now;
    updateMarks (det);

    const int64_t n = now - 1 - delay;      // sample to emit
    for (int guard = 0; guard < 64; ++guard)
        if (! placeGrain (n, channels, p)) break;

    for (int c = 0; c < channels; ++c)
    {
        out[c] = 0;
        dry[c] = n >= 0 ? input[(size_t) c][(size_t) (n & kMask)] : 0.0;
    }
    if (n >= 0)
    {
        const size_t r = (size_t) (n & kMask);
        const double w = weight[r];
        for (int c = 0; c < channels; ++c)
        {
            out[c] = output[(size_t) c][r] / std::max (w, 0.35);
            output[(size_t) c][r] = 0;
        }
        weight[r] = 0;
    }
}

} // namespace bron
