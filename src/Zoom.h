#pragma once

#include <algorithm>
#include <cmath>
#include <functional>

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

// A track's height, as a multiple of the default for what it shows.
constexpr float minTrackZoom = 0.5f, maxTrackZoom = 2.5f;

inline float zoomedTrack (float zoom, float wheel)
{
    const auto next = std::clamp (zoom * std::pow (2.0f, wheel), minTrackZoom, maxTrackZoom);

    // Stop at the default on the way past it.
    const auto reached = (zoom < 1.0f && next > 0.98f) || (zoom > 1.0f && next < 1.02f);
    return reached ? 1.0f : next;
}

// The largest track scale, within limits, at which `heightAt` still fits.
inline float fittedScale (const std::function<int (float)>& heightAt, int available)
{
    float low = 0.1f, high = 2.5f;

    for (int step = 0; step < 24; ++step)
    {
        const auto middle = (low + high) * 0.5f;
        (heightAt (middle) <= available ? low : high) = middle;
    }

    return low;
}
