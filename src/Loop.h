#pragma once

#include <algorithm>
#include <cmath>

// A run of whole bars, counted from 0, both ends included.
struct Bars
{
    int first = 0, last = 0;
};

inline int barAt (double beat, double beatsPerBar)
{
    return std::max (0, (int) std::floor (beat / beatsPerBar));
}

// The bars covered by a drag between two beats, in either direction.
inline Bars barsBetween (double a, double b, double beatsPerBar)
{
    const auto x = barAt (a, beatsPerBar), y = barAt (b, beatsPerBar);
    return { std::min (x, y), std::max (x, y) };
}
