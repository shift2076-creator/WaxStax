#pragma once

#include "Song.h"
#include <cstdint>

// Writes the song's audio, starting at `startSample`, into a mono buffer.
// A plain sine tone per note; drum notes (channel 10) are silent.
void renderSong (const Song& song, std::int64_t startSample, double sampleRate, float* output, int numSamples);
