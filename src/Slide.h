#pragma once

#include <algorithm>

// How far a lane is open: 0 is folded away, 1 fully shown. One step per
// timer tick, so a lane opens or closes in 12 ticks (0.4 s at 30 Hz).
inline float slideStep (float open, bool hide)
{
    constexpr float step = 1.0f / 12.0f;
    return hide ? std::max (0.0f, open - step) : std::min (1.0f, open + step);
}

// Starts and ends softly.
inline float slideEase (float open) { return open * open * (3.0f - 2.0f * open); }
