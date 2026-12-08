// Bron Tune - shared types. The dsp/ folder has no JUCE dependency so it can be tested on its own.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace bron {

constexpr double kPi = 3.14159265358979323846;

inline double hzToMidi (double hz)  { return 69.0 + 12.0 * std::log2 (hz / 440.0); }
inline double midiToHz (double m)   { return 440.0 * std::pow (2.0, (m - 69.0) / 12.0); }
inline double clampd (double v, double lo, double hi) { return std::max (lo, std::min (hi, v)); }
// Coefficient for a one-pole smoother with time constant tau, advanced by dt seconds.
inline double onePole (double dt, double tau) { return tau <= 1.0e-6 ? 1.0 : 1.0 - std::exp (-dt / tau); }

enum class TargetMode { Scale = 0, MidiAnyOctave, MidiExact, Manual };
enum class Quality    { LowLatency = 0, High };

struct Parameters
{
    double retuneMs        = 10.0;   // 0..500
    double humanize        = 0.0;    // 0..1  relaxes retune on SUSTAINED notes only
    double flex            = 0.0;    // 0..1  tolerance around the target note
    double amount          = 1.0;    // 0..1  overall correction strength
    double transitionMs    = 0.0;    // 0..300 glide between target notes
    double smoothing       = 0.15;   // 0..1  median filter on the pitch track
    double sensitivity     = 0.5;    // 0..1  quiet / breathy tracking
    double naturalness     = 0.0;    // 0..1  keeps scoops at the start of phrases
    double octaveGuard     = 0.7;    // 0..1
    bool   lowProtect      = false;
    double formantPreserve = 1.0;    // 0..1
    double formantShiftSt  = 0.0;    // -12..12
    double transposeSt     = 0.0;    // -12..12
    double vibratoNatural  = 1.0;    // 0..1.5  how much of the singer's vibrato survives
    double vibratoCents    = 0.0;    // synthetic vibrato depth
    double vibratoRateHz   = 5.5;
    double vibratoDelayMs  = 250.0;
    unsigned noteMask      = 0xFFF;  // bit 0 = C
    TargetMode targetMode  = TargetMode::Scale;
    int    manualNote      = 60;
    double minHz           = 65.0;
    double maxHz           = 1100.0;
    Quality quality        = Quality::High;
    double outputGainDb    = 0.0;
    bool   bypass          = false;
};

// One analysis frame. Also what the UI draws, so the display shows real processing state.
struct Frame
{
    int64_t time    = 0;     // input sample index this measurement describes
    double  hz      = 0.0;
    double  inMidi  = 0.0;
    double  target  = 0.0;   // target note after glide
    double  outMidi = 0.0;
    double  shiftSt = 0.0;
    double  confidence = 0.0;
    bool    voiced  = false;
};

struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void reset() { z1 = z2 = 0; }
    double process (double x)
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        if (std::abs (z1) < 1.0e-20) z1 = 0;
        if (std::abs (z2) < 1.0e-20) z2 = 0;
        return y;
    }
    void set (double f, double sr, double q, bool highpass)
    {
        const double w = 2.0 * kPi * f / sr, c = std::cos (w), al = std::sin (w) / (2.0 * q), a0 = 1.0 + al;
        b0 = (highpass ? (1 + c) : (1 - c)) * 0.5 / a0;
        b1 = (highpass ? -(1 + c) : (1 - c)) / a0;
        b2 = b0;
        a1 = -2.0 * c / a0;
        a2 = (1.0 - al) / a0;
    }
};

} // namespace bron
