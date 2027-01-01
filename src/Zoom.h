#pragma once

#include <algorithm>
#include <cmath>

constexpr double minPixelsPerBeat = 8.0, maxPixelsPerBeat = 384.0;

// Each wheel notch scales the timeline; positive `wheel` zooms in.
inline double zoomedScale (double pixelsPerBeat, double wheel)
{
    return std::clamp (pixelsPerBeat * std::pow (2.0, wheel), minPixelsPerBeat, maxPixelsPerBeat);
}

// The scroll position that keeps the beat under the cursor where it is.
// `cursor` is measured from the left of the window, `leftWidth` is the fixed column.
inline double zoomedScroll (double scroll, double cursor, double leftWidth, double oldScale, double newScale)
{
    const auto x = std::max (cursor, leftWidth);
    const auto beat = std::max (0.0, (scroll + x - leftWidth) / oldScale);
    return std::max (0.0, leftWidth + beat * newScale - x);
}
