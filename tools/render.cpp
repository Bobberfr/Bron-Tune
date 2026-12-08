// Run your own vocal through the exact engine the plugin uses:
//   bron_render in.wav out.wav --key F# --scale minor --retune 0
#include "../Source/dsp/BronTuneEngine.h"
#include "../Source/dsp/Scales.h"
#include "WavIO.h"
#include <cstdlib>
#include <iostream>

int main (int argc, char** argv)
{
    if (argc < 3)
    {
        std::cout << "usage: bron_render in.wav out.wav [--key C..B] [--scale major|minor|...] [--retune ms]\n"
                     "  [--humanize 0-1] [--flex 0-1] [--amount 0-1] [--transition ms] [--formant semitones]\n"
                     "  [--preserve 0-1] [--transpose semitones] [--vibrato 0-1.5] [--minhz Hz] [--maxhz Hz] [--low-latency]\n";
        return 1;
    }
    Wav w;
    if (! readWav (argv[1], w)) { std::cerr << "could not read " << argv[1] << "\n"; return 1; }

    bron::Parameters p;
    p.vibratoNatural = 0.0;
    int key = 0, scale = bron::scaleIndex ("chromatic");
    for (int i = 3; i < argc; ++i)
    {
        const std::string a = argv[i];
        if (a == "--low-latency") { p.quality = bron::Quality::LowLatency; continue; }
        if (i + 1 >= argc) { std::cerr << "missing value for " << a << "\n"; return 1; }
        const std::string v = argv[++i];
        const double x = std::atof (v.c_str());
        if      (a == "--key")        key = bron::keyIndex (v);
        else if (a == "--scale")      scale = bron::scaleIndex (v);
        else if (a == "--retune")     p.retuneMs = x;
        else if (a == "--humanize")   p.humanize = x;
        else if (a == "--flex")       p.flex = x;
        else if (a == "--amount")     p.amount = x;
        else if (a == "--transition") p.transitionMs = x;
        else if (a == "--formant")    p.formantShiftSt = x;
        else if (a == "--preserve")   p.formantPreserve = x;
        else if (a == "--transpose")  p.transposeSt = x;
        else if (a == "--vibrato")    p.vibratoNatural = x;
        else if (a == "--minhz")      p.minHz = x;
        else if (a == "--maxhz")      p.maxHz = x;
        else { std::cerr << "unknown option " << a << "\n"; return 1; }
    }
    if (key < 0 || scale < 0) { std::cerr << "unknown key or scale\n"; return 1; }
    p.noteMask = bron::scaleMask (key, scale);

    if (w.ch.size() > 2) w.ch.resize (2);
    bron::BronTuneEngine engine;
    engine.prepare (w.sampleRate, p);
    const int latency = engine.latency(), frames = (int) w.ch[0].size();
    for (auto& c : w.ch) c.resize ((size_t) (frames + latency), 0.0f);
    float* ptr[2] = { w.ch[0].data(), w.ch.size() > 1 ? w.ch[1].data() : nullptr };
    engine.process (ptr, (int) w.ch.size(), frames + latency, p, [] (const bron::Frame&) {});
    for (auto& c : w.ch) c.erase (c.begin(), c.begin() + latency);    // delay-compensate
    if (! writeWav (argv[2], w)) { std::cerr << "could not write output\n"; return 1; }
    std::cout << "done (latency " << 1000.0 * latency / w.sampleRate << " ms, compensated)\n";
}
