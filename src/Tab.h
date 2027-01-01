#pragma once

#include "Song.h"

// Open-string pitches from the top line of the tab to the bottom.
inline const std::vector<int> guitarTuning { 64, 59, 55, 50, 45, 40 };
inline const std::vector<int> bassTuning { 43, 38, 33, 28 };

struct TabPosition
{
    int string = -1; // index into the tuning; -1 if the note cannot be placed
    int fret = 0;
};

// Picks the lowest free fret for each note. The result matches `notes` by index.
std::vector<TabPosition> arrangeTab (const std::vector<Note>& notes, const std::vector<int>& tuning);
