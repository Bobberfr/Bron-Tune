// Engine tests. Pitch is measured with a separate FFT-free autocorrelation estimator written
// here, so the engine is not marking its own homework.
#include "../Source/dsp/BronTuneEngine.h"
#include "../Source/dsp/Scales.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <random>
#include <vector>

using namespace bron;
using Signal = std::vector<float>;

static int failures = 0;
static void check (bool ok, const char* name, double value, const char* unit)
{
    std::printf ("%s  %-52s %9.3f %s\n", ok ? "PASS" : "FAIL", name, value, unit);
    if (! ok) ++failures;
}

struct Resonator
{
    double a1, a2, g, y1 = 0, y2 = 0;
    Resonator (double f, double bw, double sr)
    {
        const double r = std::exp (-kPi * bw / sr);
        a1 = 2 * r * std::cos (2 * kPi * f / sr); a2 = -r * r; g = 1 - r;
    }
    double process (double x) { const double y = g * x + a1 * y1 + a2 * y2; y2 = y1; y1 = y; return y; }
};

// Synthetic sung vowel: glottal pulse train through three formants, optional breath noise.
// Impulse-excited vowel. Its spectral envelope is exactly the formant filter at any pitch, so
// it gives a ground truth for formant preservation.
static Signal impulseVowel (double sr, double seconds, double f0, double formantScale = 1.0)
{
    Signal out ((size_t) (sr * seconds));
    std::vector<double> src (out.size() + 2, 0.0);
    for (double t = 10; t < (double) out.size(); t += sr / f0)
    {
        const size_t i = (size_t) t;
        src[i] += 1.0 - (t - (double) i);
        src[i + 1] += t - (double) i;
    }
    Resonator r1 (700 * formantScale, 90, sr), r2 (1220 * formantScale, 110, sr), r3 (2600 * formantScale, 160, sr);
    double lp = 0, peak = 0;
    for (size_t i = 0; i < out.size(); ++i)
    {
        lp = src[i] + 0.9 * lp;
        out[i] = (float) (r1.process (lp) + 0.6 * r2.process (lp) + 0.3 * r3.process (lp));
        peak = std::max (peak, (double) std::abs (out[i]));
    }
    for (auto& v : out) v = (float) (v * 0.4 / peak);
    return out;
}

template <typename F0>
static Signal voice (double sr, double seconds, F0 f0, double breath = 0.0, double level = 0.4)
{
    Signal out ((size_t) (sr * seconds));
    Resonator r1 (700, 90, sr), r2 (1220, 110, sr), r3 (2600, 160, sr);
    std::mt19937 rng (7);
    std::uniform_real_distribution<double> noise (-1, 1);
    double phase = 0, peak = 0;
    for (size_t i = 0; i < out.size(); ++i)
    {
        phase += f0 (i / sr) / sr;
        phase -= std::floor (phase);
        double g = phase < 0.4 ? 0.5 - 0.5 * std::cos (kPi * phase / 0.4)
                 : phase < 0.56 ? std::cos (kPi * (phase - 0.4) / 0.32) : 0.0;
        g += breath * noise (rng) * (0.4 + 0.6 * g);
        out[i] = (float) (r1.process (g) + 0.6 * r2.process (g) + 0.3 * r3.process (g));
        peak = std::max (peak, (double) std::abs (out[i]));
    }
    for (auto& v : out) v = (float) (v * level / peak);
    return out;
}

static Signal run (const Signal& in, double sr, Parameters p, int block = 256,
                   std::vector<Frame>* frames = nullptr, int* latencyOut = nullptr)
{
    BronTuneEngine e;
    e.prepare (sr, p);
    const int latency = e.latency();
    if (latencyOut) *latencyOut = latency;
    Signal x = in;
    x.resize (in.size() + (size_t) latency, 0.0f);
    for (size_t pos = 0; pos < x.size(); pos += (size_t) block)
    {
        float* ptr[1] = { x.data() + pos };
        e.process (ptr, 1, (int) std::min<size_t> ((size_t) block, x.size() - pos), p,
                   [&] (const Frame& f) { if (frames) frames->push_back (f); });
    }
    return Signal (x.begin() + latency, x.end());
}

// Independent estimator: normalised autocorrelation, first strong peak, parabolic refinement.
static double measureHz (const Signal& x, double sr, double centre, double expected)
{
    const int lo = (int) (sr / (expected * 1.4)), hi = (int) (sr / (expected / 1.4)) + 1;
    const int w = (int) (sr * 0.05);
    const long start = (long) (centre * sr) - w / 2;
    std::vector<double> c ((size_t) hi + 2, 0.0);
    int best = lo;
    for (int lag = lo - 1; lag <= hi + 1; ++lag)
    {
        double xy = 0, xx = 1e-12, yy = 1e-12;
        for (int i = 0; i < w; ++i)
        {
            const double a = x[(size_t) (start + i)], b = x[(size_t) (start + i + lag)];
            xy += a * b; xx += a * a; yy += b * b;
        }
        const double v = xy / std::sqrt (xx * yy);
        if (lag < (int) c.size()) c[(size_t) lag] = v;
        if (lag >= lo && lag <= hi && v > c[(size_t) best]) best = lag;
    }
    const double a = c[(size_t) best - 1], b = c[(size_t) best], d = c[(size_t) best + 1], den = a - 2 * b + d;
    return sr / (best + (den < 0 ? 0.5 * (a - d) / den : 0.0));
}

static double cents (double a, double b) { return 1200.0 * std::log2 (a / b); }

// Level of one frequency (Hann-windowed Goertzel).
static double bin (const Signal& x, double sr, double from, double to, double f)
{
    double re = 0, im = 0;
    const size_t a = (size_t) (from * sr), b = (size_t) (to * sr);
    for (size_t i = a; i < b; ++i)
    {
        const double w = 0.5 - 0.5 * std::cos (2 * kPi * (i - a) / (double) (b - a));
        re += w * x[i] * std::cos (2 * kPi * f * i / sr);
        im += w * x[i] * std::sin (2 * kPi * f * i / sr);
    }
    return std::sqrt (re * re + im * im);
}

// RMS difference (dB) between two harmonic envelopes, ignoring overall level.
static double envelopeError (const Signal& x, const Signal& truth, double sr, double f0)
{
    std::vector<double> d;
    for (int h = 1; h * f0 < 3200; ++h)
    {
        double peak = 0;
        for (double k = -0.004; k <= 0.004; k += 0.0002)
            peak = std::max (peak, bin (x, sr, 0.7, 1.1, h * f0 * (1 + k)));
        d.push_back (20 * std::log10 (peak / bin (truth, sr, 0.7, 1.1, h * f0)));
    }
    double mean = 0, e = 0;
    for (double v : d) mean += v / (double) d.size();
    for (double v : d) e += (v - mean) * (v - mean);
    return std::sqrt (e / (double) d.size());
}

static double maxStep (const Signal& x, double sr)
{
    double m = 0;
    for (size_t i = (size_t) (0.1 * sr); i + (size_t) (0.1 * sr) < x.size(); ++i)
        m = std::max (m, (double) std::abs (x[i] - x[i - 1]));
    return m;
}

static double rms (const Signal& x, double sr, double from, double to)
{
    double s = 0;
    for (size_t i = (size_t) (from * sr); i < (size_t) (to * sr); ++i) s += (double) x[i] * x[i];
    return std::sqrt (s / ((to - from) * sr));
}

static Parameters hard()
{
    Parameters p;
    p.retuneMs = 0; p.vibratoNatural = 0; p.smoothing = 0.15;
    return p;
}

int main()
{
    const double sr = 48000;
    char name[96];

    std::puts ("-- detection accuracy (sine and voice, whole range)");
    for (bool useSine : { true, false })
    {
        double worst = 0; int octave = 0, total = 0, unvoiced = 0;
        for (double hz : { 70.0, 98.0, 130.81, 196.0, 261.63, 392.0, 523.25, 783.99, 987.77 })
        {
            Signal in = voice (sr, 0.8, [hz] (double) { return hz; });
            if (useSine)
                for (size_t i = 0; i < in.size(); ++i) in[i] = (float) (0.4 * std::sin (2 * kPi * hz * i / sr));
            std::vector<Frame> frames;
            run (in, sr, hard(), 256, &frames);
            for (const auto& f : frames)
            {
                if (f.time < (int64_t) (0.15 * sr) || f.time > (int64_t) (0.7 * sr)) continue;
                ++total;
                if (! f.voiced) { ++unvoiced; continue; }
                const double e = std::abs (cents (f.hz, hz));
                if (e > 600) ++octave; else worst = std::max (worst, e);
            }
        }
        std::snprintf (name, sizeof name, "%s: worst error", useSine ? "sine" : "voice");
        check (worst < 8, name, worst, "cents");
        check (octave == 0, "  octave errors", octave, "frames");
        check (unvoiced == 0, "  dropped frames", unvoiced, "frames");
    }

    std::puts ("-- difficult input");
    struct Case { const char* name; double breath, level; };
    for (Case c : { Case { "breathy", 0.25, 0.4 }, Case { "very breathy", 0.5, 0.4 },
                    Case { "quiet (-46 dBFS peak)", 0.02, 0.005 }, Case { "noisy", 0.8, 0.4 } })
    {
        std::vector<Frame> frames;
        run (voice (sr, 1.5, [] (double) { return 220.0; }, c.breath, c.level), sr, hard(), 256, &frames);
        int good = 0, total = 0, wild = 0;
        for (const auto& f : frames)
        {
            if (f.time < (int64_t) (0.2 * sr) || f.time > (int64_t) (1.4 * sr)) continue;
            ++total;
            if (f.voiced && std::abs (cents (f.hz, 220)) < 50) ++good;
            else if (f.voiced) ++wild;
        }
        std::snprintf (name, sizeof name, "%s: frames within 50 cents", c.name);
        check (good > total * 0.9, name, 100.0 * good / total, "%");
        check (wild <= total / 100, "  frames on a wrong pitch", wild, "frames");
    }
    {
        std::mt19937 rng (3);
        std::uniform_real_distribution<float> n (-0.2f, 0.2f);
        Signal in ((size_t) sr);
        for (auto& v : in) v = n (rng);
        std::vector<Frame> frames;
        const Signal out = run (in, sr, hard(), 256, &frames);
        int voiced = 0;
        for (const auto& f : frames) voiced += f.voiced;
        check (voiced < (int) frames.size() / 50, "white noise: frames mistaken for pitch", voiced, "frames");
        double diff = 0;
        for (size_t i = 4800; i < in.size() - 4800; ++i) diff = std::max (diff, (double) std::abs (out[i] - in[i]));
        check (diff < 0.02, "  unvoiced audio passes through (max difference)", diff, "");
    }

    std::puts ("-- hard tune: output must land on the note");
    struct Note { double in, target; };
    for (Note n : { Note { 86.0, 87.31 }, Note { 121.5, 123.47 }, Note { 213.0, 207.65 }, Note { 224.0, 220.0 },
                    Note { 340.0, 349.23 }, Note { 600.0, 587.33 } })
        for (Quality q : { Quality::High, Quality::LowLatency })
        {
            Parameters p = hard(); p.quality = q;
            const Signal in = voice (sr, 1.5, [n] (double) { return n.in; });
            const Signal out = run (in, sr, p);
            const double err = cents (measureHz (out, sr, 0.8, n.target), n.target);
            std::snprintf (name, sizeof name, "%.0f Hz -> %.2f Hz (%s)", n.in, n.target, q == Quality::High ? "HQ" : "low lat");
            check (std::abs (err) < 5, name, err, "cents");
            const double level = rms (out, sr, 0.3, 1.2) / rms (in, sr, 0.3, 1.2);
            check (level > 0.7 && level < 1.4, "  level kept", level, "x");
        }

    std::puts ("-- transparency");
    {
        Parameters p; p.amount = 0;
        const Signal in = voice (sr, 1.5, [] (double t) { return 207.0 + 6 * std::sin (2 * kPi * 5 * t); });
        const Signal out = run (in, sr, p);
        double e = 0, s = 0;
        for (size_t i = 9600; i < in.size() - 9600; ++i) { e += std::pow (out[i] - in[i], 2); s += std::pow (in[i], 2); }
        const double snr = 10 * std::log10 (s / (e + 1e-20));
        check (snr > 25, "correction at 0%: output matches input", snr, "dB SNR");
    }

    std::puts ("-- note transitions at retune 0");
    {
        auto melody = [] (double t) { const double n[] = { 222, 262, 196, 294, 247, 392 }; return n[(int) (t / 0.35) % 6]; };
        const Signal in = voice (sr, 2.1, melody);
        for (Quality q : { Quality::High, Quality::LowLatency })
        {
            Parameters p = hard(); p.quality = q;
            const Signal out = run (in, sr, p);
            const double t[] = { 220.0, 261.63, 196.0, 293.66, 246.94, 392.0 };
            double worst = 0;
            for (int i = 0; i < 6; ++i)
                worst = std::max (worst, std::abs (cents (measureHz (out, sr, i * 0.35 + 0.19, t[i]), t[i])));
            check (worst < 8, q == Quality::High ? "melody (HQ): worst note error" : "melody (low lat): worst note error", worst, "cents");
            const double ratio = maxStep (out, sr) / maxStep (in, sr);
            check (ratio < 1.8, "  largest sample step vs input (clicks)", ratio, "x");
        }
    }

    {
        // Real singers slide into notes. The target must arrive soon after the voice does.
        double worst = 0;
        for (double to : { 246.94, 261.63, 293.66, 174.61 })
            for (double slide : { 0.02, 0.05, 0.09 })
            {
                auto f0 = [to, slide] (double t)
                {
                    const double x = std::min (1.0, std::max (0.0, (t - 0.8) / slide));
                    return 220.0 * std::pow (to / 220.0, x) * std::pow (2.0, 0.25 * std::sin (2 * kPi * 5.5 * t) / 12.0);
                };
                std::vector<Frame> frames;
                run (voice (sr, 1.5, f0), sr, hard(), 256, &frames);
                double arrived = 0.8;
                for (const auto& f : frames)
                    if (f.time > (int64_t) (0.8 * sr) && f.time < (int64_t) (1.3 * sr) && std::abs (f.target - std::round (hzToMidi (to))) > 0.1)
                        arrived = f.time / sr;
                worst = std::max (worst, arrived - 0.8 - slide);
            }
        check (worst < 0.05, "slide into a new note: target lag after arrival", 1000 * worst, "ms");
    }

    std::puts ("-- expression controls");
    auto vibrato = [] (double t) { return 220.0 * std::pow (2.0, 0.5 * std::sin (2 * kPi * 5.5 * t) / 12.0); };
    const Signal vib = voice (sr, 2.5, vibrato);
    auto depth = [&] (const Parameters& p)
    {
        const Signal out = run (vib, sr, p);
        double lo = 1e9, hi = -1e9;
        for (double t = 1.0; t < 1.8; t += 0.015)
        {
            // short window so the vibrato itself is not averaged away
            Signal seg (out.begin() + (long) ((t - 0.02) * sr), out.begin() + (long) ((t + 0.05) * sr));
            double xyBest = -1e9; int lagBest = 218;
            const int w = 960;
            std::vector<double> c (280, 0);
            for (int lag = 190; lag < 250; ++lag)
            {
                double xy = 0, xx = 1e-12, yy = 1e-12;
                for (int i = 0; i < w; ++i) { xy += (double) seg[(size_t) i] * seg[(size_t) (i + lag)]; xx += std::pow (seg[(size_t) i], 2); yy += std::pow (seg[(size_t) (i + lag)], 2); }
                c[(size_t) lag] = xy / std::sqrt (xx * yy);
                if (c[(size_t) lag] > xyBest) { xyBest = c[(size_t) lag]; lagBest = lag; }
            }
            const double a = c[(size_t) lagBest - 1], b = c[(size_t) lagBest], d = c[(size_t) lagBest + 1];
            const double hz = sr / (lagBest + 0.5 * (a - d) / (a - 2 * b + d));
            lo = std::min (lo, cents (hz, 220)); hi = std::max (hi, cents (hz, 220));
        }
        return (hi - lo) / 2;
    };
    {
        Parameters p = hard();
        const double flat = depth (p);
        check (flat < 8, "natural vibrato 0%: remaining depth (input 50)", flat, "cents");
        p.vibratoNatural = 1.0;
        const double kept = depth (p);
        check (kept > 30, "natural vibrato 100%: remaining depth", kept, "cents");
        Parameters slow = hard(); slow.retuneMs = 200; slow.vibratoNatural = 1.0;
        const double natural = depth (slow);
        check (natural > 35, "retune 200 ms: vibrato depth", natural, "cents");
        Parameters human = hard(); human.humanize = 1.0;
        const double h = depth (human);
        check (h > flat + 15, "humanize 100% on a held note: vibrato depth", h, "cents");
    }
    {
        const Signal in = voice (sr, 2.0, [] (double) { return 226.0; });   // 47 cents sharp of A
        auto err = [&] (Parameters p) { return cents (measureHz (run (in, sr, p), sr, 1.2, 220), 220); };
        Parameters p = hard(); p.noteMask = 1u << 9;
        const double full = err (p);
        p.flex = 1.0;  const double flex = err (p);
        p.flex = 0.0; p.amount = 0.5; const double half = err (p);
        check (std::abs (full) < 5, "strict: error from A", full, "cents");
        check (flex > 20 && flex < 45, "flex 100%: tolerated offset", flex, "cents");
        check (half > 18 && half < 29, "amount 50%: remaining offset", half, "cents");
        Parameters v = hard(); v.vibratoCents = 60; v.vibratoDelayMs = 100;
        check (depth (v) > 35, "synthetic vibrato 60 cents: depth", depth (v), "cents");
    }
    {
        const Signal in = voice (sr, 1.5, [] (double t) { return t < 0.7 ? 220.0 : 293.66; });
        auto at = [&] (double ms) { Parameters p = hard(); p.transitionMs = ms; return cents (measureHz (run (in, sr, p), sr, 0.76, 255), 293.66); };
        const double quick = at (0), glide = at (300);
        check (glide < quick - 60, "note transition 300 ms: still gliding after change", glide, "cents");
    }

    std::puts ("-- targets");
    {
        const Signal in = voice (sr, 1.2, [] (double) { return 236.0; });
        Parameters p = hard(); p.noteMask = scaleMask (0, scaleIndex ("Major"));
        const double scaleHz = measureHz (run (in, sr, p), sr, 0.7, 240);
        check (std::abs (cents (scaleHz, 246.94)) < 8, "C major: A#3-ish goes to B3", scaleHz, "Hz");
        p.targetMode = TargetMode::Manual; p.manualNote = 55;
        const double manual = measureHz (run (in, sr, p), sr, 0.7, 196);
        check (std::abs (cents (manual, 196.0)) < 8, "manual note G3", manual, "Hz");
        Parameters m = hard(); m.targetMode = TargetMode::MidiExact;
        BronTuneEngine e; e.prepare (sr, m); e.noteOn (64);
        Signal x = in; float* ptr[1] = { x.data() };
        e.process (ptr, 1, (int) x.size(), m, [] (const Frame&) {});
        const double midiHz = measureHz (x, sr, 0.7, 330);
        check (std::abs (cents (midiHz, 329.63)) < 8, "MIDI note E4 held", midiHz, "Hz");
    }

    std::puts ("-- formants: distance from a vowel truly produced at the new pitch (dB, lower = closer)");
    for (double f0 : { 110.0, 146.83, 220.0 })
    {
        const double f1 = f0 * std::pow (2.0, 5.0 / 12.0), up = std::pow (2.0, 4.0 / 12.0);
        const Signal in = impulseVowel (sr, 1.8, f0);
        const Signal same = impulseVowel (sr, 1.8, f1), shifted = impulseVowel (sr, 1.8, f1, up);
        Parameters p = hard(); p.targetMode = TargetMode::Manual;
        p.manualNote = (int) std::lround (hzToMidi (f0)); p.transposeSt = 5;
        const double kept = envelopeError (run (in, sr, p), same, sr, f1);
        p.formantPreserve = 0;
        const double lost = envelopeError (run (in, sr, p), same, sr, f1);
        p.formantPreserve = 1; p.formantShiftSt = 4;
        const Signal moved = run (in, sr, p);
        const double toShifted = envelopeError (moved, shifted, sr, f1), toSame = envelopeError (moved, same, sr, f1);
        std::snprintf (name, sizeof name, "%.0f Hz +5 st, preserve on", f0);
        check (kept < 3.5, name, kept, "dB");
        check (lost > kept * 2, "  preserve off (formants follow pitch)", lost, "dB");
        check (toShifted < toSame * 0.7, "  formant +4 st matches a smaller vocal tract", toShifted, "dB");
    }

    std::puts ("-- sample rates and buffer sizes");
    for (double rate : { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 })
    {
        const Signal out = run (voice (rate, 1.2, [] (double) { return 216.0; }), rate, hard());
        const double e = cents (measureHz (out, rate, 0.7, 220), 220);
        std::snprintf (name, sizeof name, "%.1f kHz: error", rate / 1000);
        check (std::abs (e) < 5, name, e, "cents");
    }
    {
        const Signal in = voice (sr, 1.0, [] (double t) { return 200 + 60 * t; });
        const Signal ref = run (in, sr, hard(), 256);
        for (int block : { 1, 17, 64, 512, 4096 })
        {
            const Signal out = run (in, sr, hard(), block);
            double d = 0;
            for (size_t i = 0; i < ref.size(); ++i) d = std::max (d, (double) std::abs (out[i] - ref[i]));
            std::snprintf (name, sizeof name, "block %d identical to block 256", block);
            check (d < 1e-6, name, d, "");
        }
    }

    std::puts ("-- robustness");
    {
        BronTuneEngine e; Parameters p = hard(); e.prepare (sr, p);
        std::mt19937 rng (11);
        std::uniform_real_distribution<double> u (0, 1);
        Signal in = voice (sr, 6.0, [] (double t) { return 150 + 100 * std::sin (t * 3) * std::sin (t * 7); }, 0.05);
        bool finite = true; double peak = 0;
        for (size_t pos = 0; pos + 480 <= in.size(); pos += 480)
        {
            p.retuneMs = u (rng) * 500; p.humanize = u (rng); p.flex = u (rng); p.formantShiftSt = u (rng) * 24 - 12;
            p.transposeSt = u (rng) * 24 - 12; p.formantPreserve = u (rng); p.vibratoCents = u (rng) * 100;
            if (pos % 24000 == 0) { p.quality = u (rng) > 0.5 ? Quality::High : Quality::LowLatency; p.minHz = 50 + u (rng) * 200; }
            float* ptr[1] = { in.data() + pos };
            e.process (ptr, 1, 480, p, [] (const Frame&) {});
            for (int i = 0; i < 480; ++i) { finite = finite && std::isfinite (ptr[0][i]); peak = std::max (peak, (double) std::abs (ptr[0][i])); }
        }
        check (finite && peak < 1.5, "random automation: peak (input peak 0.4)", peak, "");

        const Signal silent ((size_t) sr, 0.0f);
        const Signal out = run (silent, sr, hard());
        double m = 0; for (float v : out) m = std::max (m, (double) std::abs (v));
        check (m == 0.0, "silence in, silence out", m, "");

        const Signal v = run (voice (sr, 2.0, [] (double) { return 213.0; }), sr, hard());
        double mean = 0, meanIn = 0;
        const Signal vin = voice (sr, 2.0, [] (double) { return 213.0; });
        for (size_t i = 9600; i < 86400; ++i) { mean += v[i]; meanIn += vin[i]; }
        check (std::abs (mean - meanIn) / 76800 < 0.003, "DC offset added", std::abs (mean - meanIn) / 76800, "");

        Parameters b = hard(); b.bypass = true;
        const Signal by = run (vin, sr, b);
        double d = 0; for (size_t i = 0; i < vin.size(); ++i) d = std::max (d, (double) std::abs (by[i] - vin[i]));
        check (d < 1e-6, "bypass is the latency-aligned input", d, "");
    }

    std::puts ("-- stress cases");
    {
        // Weak fundamental: harmonics 2 and 3 are far louder than the note itself.
        Signal in ((size_t) sr);
        for (size_t i = 0; i < in.size(); ++i)
        {
            const double t = 2 * kPi * 150.0 * i / sr;
            in[i] = (float) (0.03 * std::sin (t) + 0.2 * std::sin (2 * t) + 0.2 * std::sin (3 * t) + 0.1 * std::sin (4 * t));
        }
        std::vector<Frame> frames;
        run (in, sr, hard(), 256, &frames);
        int wrong = 0;
        for (const auto& f : frames)
            if (f.time > 9600 && f.time < 38400 && (! f.voiced || std::abs (cents (f.hz, 150)) > 30)) ++wrong;
        check (wrong == 0, "weak fundamental: wrong frames", wrong, "frames");
    }
    {
        const Signal in = voice (sr, 2.0, [] (double t) { return 130.0 * std::pow (2.0, t); }, 0.03);
        std::vector<Frame> frames;
        Parameters p = hard(); p.smoothing = 0;
        run (in, sr, p, 256, &frames);
        double worst = 0;
        for (const auto& f : frames)
        {
            if (f.time < 9600 || f.time > 86400) continue;
            worst = std::max (worst, f.voiced ? std::abs (cents (f.hz, 130.0 * std::pow (2.0, f.time / sr))) : 1200.0);
        }
        check (worst < 40, "octave-per-second slide: worst tracking error", worst, "cents");
    }
    {
        // sung phrases with silence and "s"-like noise bursts between them
        Signal in = voice (sr, 4.0, [] (double t) { return t < 2 ? 213.0 : 262.0; }, 0.03);
        std::mt19937 rng (5);
        std::uniform_real_distribution<float> n (-0.05f, 0.05f);
        for (size_t i = 0; i < in.size(); ++i)
        {
            const double t = std::fmod (i / sr, 0.8);
            const double env = t < 0.5 ? std::min ({ 1.0, t / 0.01, (0.5 - t) / 0.01 }) : 0.0;
            in[i] = (float) (in[i] * env) + (t > 0.55 && t < 0.65 ? n (rng) : 0.0f);
        }
        for (Quality q : { Quality::High, Quality::LowLatency })
        {
            Parameters p = hard(); p.quality = q;
            const Signal out = run (in, sr, p);
            const double step = maxStep (out, sr) / maxStep (in, sr);
            check (step < 1.8, q == Quality::High ? "phrases (HQ): largest step vs input" : "phrases (low lat): largest step vs input", step, "x");
            const double burst = rms (out, sr, 0.56, 0.64) / rms (in, sr, 0.56, 0.64);
            check (burst > 0.8 && burst < 1.2, "  consonant burst level kept", burst, "x");
        }
    }
    {
        BronTuneEngine e; const Parameters p = hard(); e.prepare (sr, p);
        Signal l = voice (sr, 1.0, [] (double) { return 213.0; }), r = l;
        for (auto& v : r) v *= 0.5f;
        float* ptr[2] = { l.data(), r.data() };
        e.process (ptr, 2, (int) l.size(), p, [] (const Frame&) {});
        double d = 0; for (size_t i = 0; i < l.size(); ++i) d = std::max (d, (double) std::abs (r[i] - 0.5f * l[i]));
        check (d < 1e-6, "stereo: channels stay phase-locked", d, "");
    }

    std::puts ("-- latency and speed");
    for (Quality q : { Quality::High, Quality::LowLatency })
        for (double minHz : { 65.0, 110.0, 220.0 })
        {
            Parameters p; p.quality = q; p.minHz = minHz;
            std::printf ("      %-8s lowest note %3.0f Hz: %5.1f ms\n", q == Quality::High ? "HQ" : "low lat",
                         minHz, 1000.0 * BronTuneEngine::latencyFor (sr, p) / sr);
        }
    {
        const Signal in = voice (sr, 10.0, [] (double t) { return 200 + 80 * std::sin (t); });
        const auto t0 = std::chrono::steady_clock::now();
        run (in, sr, hard());
        const double s = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        check (s < 2.0, "mono CPU use at 48 kHz (one core, this machine)", 10.0 * s, "%");
    }

    std::printf ("\n%d failure(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
