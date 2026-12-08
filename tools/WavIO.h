// Minimal WAV reader/writer for the command line tools (16/24/32-bit PCM and 32-bit float).
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

struct Wav { double sampleRate = 48000; std::vector<std::vector<float>> ch; };

inline bool readWav (const std::string& path, Wav& w)
{
    FILE* f = std::fopen (path.c_str(), "rb");
    if (! f) return false;
    std::vector<uint8_t> d;
    uint8_t buf[65536];
    size_t n;
    while ((n = std::fread (buf, 1, sizeof buf, f)) > 0) d.insert (d.end(), buf, buf + n);
    std::fclose (f);
    if (d.size() < 44 || std::memcmp (d.data(), "RIFF", 4) || std::memcmp (d.data() + 8, "WAVE", 4)) return false;
    auto u16 = [&] (size_t o) { return (uint32_t) d[o] | ((uint32_t) d[o + 1] << 8); };
    auto u32 = [&] (size_t o) { return u16 (o) | (u16 (o + 2) << 16); };
    uint32_t format = 0, channels = 0, bits = 0;
    for (size_t o = 12; o + 8 <= d.size();)
    {
        const size_t len = u32 (o + 4), body = o + 8;
        if (! std::memcmp (d.data() + o, "fmt ", 4) && body + 16 <= d.size())
        {
            format = u16 (body); channels = u16 (body + 2); w.sampleRate = u32 (body + 4); bits = u16 (body + 14);
            if (format == 0xFFFE && body + 26 <= d.size()) format = u16 (body + 24);
        }
        else if (! std::memcmp (d.data() + o, "data", 4))
        {
            const bool ok = (format == 1 && (bits == 16 || bits == 24 || bits == 32)) || (format == 3 && bits == 32);
            if (! ok || channels == 0) return false;
            const size_t bytes = bits / 8;
            const size_t frames = std::min (len, d.size() - body) / (bytes * channels);
            w.ch.assign (channels, std::vector<float> (frames));
            for (size_t i = 0; i < frames; ++i)
                for (uint32_t c = 0; c < channels; ++c)
                {
                    const size_t p = body + (i * channels + c) * bytes;
                    float v;
                    if (format == 3) { const uint32_t raw = u32 (p); std::memcpy (&v, &raw, 4); }
                    else
                    {
                        int32_t s = 0;
                        for (size_t b = 0; b < bytes; ++b) s = (int32_t) ((uint32_t) s | ((uint32_t) d[p + b] << (8 * (b + 4 - bytes))));
                        v = (float) (s / 2147483648.0);
                    }
                    w.ch[c][i] = v;
                }
            return true;
        }
        o = body + len + (len & 1);
    }
    return false;
}

inline bool writeWav (const std::string& path, const Wav& w)
{
    FILE* f = std::fopen (path.c_str(), "wb");
    if (! f || w.ch.empty()) return false;
    const uint32_t channels = (uint32_t) w.ch.size(), frames = (uint32_t) w.ch[0].size(), data = frames * channels * 4;
    auto p16 = [&] (uint32_t v) { std::fputc (v & 255, f); std::fputc ((v >> 8) & 255, f); };
    auto p32 = [&] (uint32_t v) { p16 (v & 0xFFFF); p16 (v >> 16); };
    std::fwrite ("RIFF", 1, 4, f); p32 (36 + data); std::fwrite ("WAVEfmt ", 1, 8, f);
    p32 (16); p16 (3); p16 (channels); p32 ((uint32_t) w.sampleRate);
    p32 ((uint32_t) w.sampleRate * channels * 4); p16 (channels * 4); p16 (32);
    std::fwrite ("data", 1, 4, f); p32 (data);
    for (uint32_t i = 0; i < frames; ++i)
        for (uint32_t c = 0; c < channels; ++c) { uint32_t raw; std::memcpy (&raw, &w.ch[c][i], 4); p32 (raw); }
    std::fclose (f);
    return true;
}
