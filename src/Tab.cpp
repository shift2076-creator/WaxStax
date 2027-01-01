#include "Tab.h"
#include <algorithm>
#include <cmath>
#include <numeric>

std::vector<TabPosition> arrangeTab (const std::vector<Note>& notes, const std::vector<int>& tuning)
{
    constexpr int highestFret = 24;
    constexpr double sameTime = 1.0e-3;

    std::vector<size_t> order (notes.size());
    std::iota (order.begin(), order.end(), size_t {});
    std::stable_sort (order.begin(), order.end(), [&notes] (size_t a, size_t b)
    {
        if (std::abs (notes[a].startBeat - notes[b].startBeat) > sameTime)
            return notes[a].startBeat < notes[b].startBeat;

        return notes[a].pitch < notes[b].pitch;
    });

    std::vector<TabPosition> positions (notes.size());
    std::vector<double> started (tuning.size(), -1.0), ringsUntil (tuning.size(), 0.0);

    for (auto index : order)
    {
        const auto& note = notes[index];
        TabPosition best;
        bool bestIsRinging = true;

        for (size_t s = 0; s < tuning.size(); ++s)
        {
            const auto fret = note.pitch - tuning[s];

            // A string sounds one note at a time, so never share a start.
            if (fret < 0 || fret > highestFret || std::abs (started[s] - note.startBeat) <= sameTime)
                continue;

            // Prefer a silent string over cutting off a ringing one.
            const auto ringing = ringsUntil[s] > note.startBeat + sameTime;

            if (best.string < 0 || (bestIsRinging && ! ringing) || (bestIsRinging == ringing && fret < best.fret))
            {
                best = { (int) s, fret };
                bestIsRinging = ringing;
            }
        }

        if (best.string >= 0)
        {
            started[(size_t) best.string] = note.startBeat;
            ringsUntil[(size_t) best.string] = note.endBeat;
        }

        positions[index] = best;
    }

    return positions;
}
