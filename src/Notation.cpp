#include "Notation.h"
#include <cmath>

Spelling spellPitch (int midiPitch)
{
    static constexpr int degree[] { 0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5, 6 };
    static constexpr bool black[] { false, true, false, true, false, false, true, false, true, false, true, false };

    const auto semitone = midiPitch % 12;
    return { (midiPitch / 12 - 1) * 7 + degree[semitone], black[semitone] };
}

NoteValue noteValue (double beats)
{
    struct Entry { double beats; NoteValue value; };

    static const Entry values[] {
        { 0.25, { true, true, false, 2 } },  { 0.5, { true, true, false, 1 } },
        { 0.75, { true, true, true, 1 } },   { 1.0, { true, true, false, 0 } },
        { 1.5, { true, true, true, 0 } },    { 2.0, { false, true, false, 0 } },
        { 3.0, { false, true, true, 0 } },   { 4.0, { false, false, false, 0 } }
    };

    auto best = values[0];

    for (const auto& entry : values)
        if (std::abs (entry.beats - beats) < std::abs (best.beats - beats))
            best = entry;

    return best.value;
}
