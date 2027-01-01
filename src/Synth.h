#pragma once

#include "Song.h"
#include <cstdint>

// How long a drum sound rings, whatever the note's length.
double drumSeconds (int pitch);

// One drum sample, `t` seconds after the hit. Pitches follow General MIDI.
float drumSample (int pitch, float velocity, double t);

// One sample of the plain tone used for everything else.
float toneSample (int pitch, float velocity, double t, double length);

// Writes the song's audio, starting at `startSample`, into a mono buffer.
// A plain sine tone per note; channel 10 plays synthesised drums.
void renderSong (const Song& song, std::int64_t startSample, double sampleRate, float* output, int numSamples);
