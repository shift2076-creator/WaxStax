#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <utility>
#include <vector>

// A beat is a quarter note.
struct Note
{
    int pitch = 0;
    int channel = 1;
    float velocity = 0.0f;
    double startBeat = 0.0, endBeat = 0.0;
    double startSeconds = 0.0, endSeconds = 0.0;
    int lane = 0; // index into Song::lanes
};

struct Song
{
    std::vector<Note> notes;
    std::vector<juce::String> lanes; // one name per file track and channel
    double beatsPerBar = 4.0;
    double lengthBeats = 0.0;
    double lengthSeconds = 0.0;

    // (seconds, beats) points in time order, used to follow tempo changes.
    std::vector<std::pair<double, double>> timeMap;

    double beatAt (double seconds) const;
    double secondsAt (double beats) const;
};

// Whether any note sounds between the two beats.
inline bool hasNotesBetween (const std::vector<Note>& notes, double from, double to)
{
    for (const auto& note : notes)
        if (note.startBeat < to && note.endBeat > from)
            return true;

    return false;
}

// Replaces `song` only when the stream holds a readable MIDI file with notes.
juce::Result loadMidi (juce::InputStream& stream, Song& song);
