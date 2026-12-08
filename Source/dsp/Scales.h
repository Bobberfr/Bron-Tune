#pragma once
#include <cctype>
#include <initializer_list>
#include <string>

namespace bron {

struct ScaleDef { const char* name; unsigned intervals; };

constexpr unsigned bits (std::initializer_list<int> list)
{
    unsigned m = 0;
    for (int i : list) m |= 1u << i;
    return m;
}

inline constexpr ScaleDef kScales[] = {
    { "Chromatic",        0xFFF },
    { "Major",            bits ({ 0, 2, 4, 5, 7, 9, 11 }) },
    { "Minor",            bits ({ 0, 2, 3, 5, 7, 8, 10 }) },
    { "Harmonic Minor",   bits ({ 0, 2, 3, 5, 7, 8, 11 }) },
    { "Melodic Minor",    bits ({ 0, 2, 3, 5, 7, 9, 11 }) },
    { "Major Pentatonic", bits ({ 0, 2, 4, 7, 9 }) },
    { "Minor Pentatonic", bits ({ 0, 3, 5, 7, 10 }) },
    { "Dorian",           bits ({ 0, 2, 3, 5, 7, 9, 10 }) },
    { "Phrygian",         bits ({ 0, 1, 3, 5, 7, 8, 10 }) },
    { "Lydian",           bits ({ 0, 2, 4, 6, 7, 9, 11 }) },
    { "Mixolydian",       bits ({ 0, 2, 4, 5, 7, 9, 10 }) },
    { "Locrian",          bits ({ 0, 1, 3, 5, 6, 8, 10 }) },
    { "Whole Tone",       bits ({ 0, 2, 4, 6, 8, 10 }) },
    { "Blues",            bits ({ 0, 3, 5, 6, 7, 10 }) },
};
inline constexpr int kNumScales = (int) (sizeof (kScales) / sizeof (kScales[0]));
inline constexpr const char* kNoteNames[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

inline unsigned scaleMask (int key, int scale)
{
    const unsigned m = kScales[scale].intervals;
    return ((m << key) | (m >> (12 - key))) & 0xFFF;
}

inline int keyIndex (const std::string& s)
{
    for (int i = 0; i < 12; ++i)
        if (s == kNoteNames[i]) return i;
    return -1;
}

inline int scaleIndex (const std::string& s)
{
    auto simple = [] (std::string v)
    {
        std::string out;
        for (char c : v)
            if (c != ' ' && c != '-' && c != '_') out += (char) std::tolower ((unsigned char) c);
        return out;
    };
    for (int i = 0; i < kNumScales; ++i)
        if (simple (kScales[i].name) == simple (s)) return i;
    return -1;
}

} // namespace bron
