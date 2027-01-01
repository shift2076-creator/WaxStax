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

// The place `count` steps from `beat` on a grid of `step` beats. Starting
// between grid lines, the first step back goes to the line just passed.
inline double steppedBeat (double beat, double step, int count)
{
    const auto at = beat / step;
    const auto from = count > 0 ? std::floor (at + 1.0e-3) : std::ceil (at - 1.0e-3);
    return std::max (0.0, (from + count) * step);
}

// The bars covered by a drag between two beats, in either direction.
inline Bars barsBetween (double a, double b, double beatsPerBar)
{
    const auto x = barAt (a, beatsPerBar), y = barAt (b, beatsPerBar);
    return { std::min (x, y), std::max (x, y) };
}
