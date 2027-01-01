#pragma once

// A pitch as written on a staff. `step` counts white keys, so C4 is 28.
struct Spelling
{
    int step = 0;
    bool sharp = false;
};

// Black keys are written as sharps; key signatures are not read yet.
Spelling spellPitch (int midiPitch);

struct NoteValue
{
    bool filled = true, stem = true, dotted = false;
    int flags = 0;
};

// The written value closest to a length in quarter-note beats.
NoteValue noteValue (double beats);
