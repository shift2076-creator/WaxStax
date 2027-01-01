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

// A value that holds from `beat` until the next change.
struct Change
{
    double beat = 0.0;
    juce::String text;
};

struct Song
{
    std::vector<Note> notes;
    std::vector<juce::String> lanes; // one name per file track and channel

    // The file as loaded, and each lane's (track, channel) in it, for saving.
    juce::MidiFile source;
    std::vector<std::pair<int, int>> laneSources;
    double beatsPerBar = 4.0;
    std::vector<Change> keys, tempos, meters; // each in time order
    double lengthBeats = 0.0;
    double lengthSeconds = 0.0;

    // (seconds, beats) points in time order, used to follow tempo changes.
    std::vector<std::pair<double, double>> timeMap;

    double beatAt (double seconds) const;
    double secondsAt (double beats) const;
};

// The value in force at `beat`, or `before` ahead of the first change.
juce::String valueAt (const std::vector<Change>& changes, double beat, const char* before);

// The stretches over which key, tempo and time signature all stay the same.
std::vector<Change> infoSegments (const Song& song);

// Whether any note sounds between the two beats.
inline bool hasNotesBetween (const std::vector<Note>& notes, double from, double to)
{
    for (const auto& note : notes)
        if (note.startBeat < to && note.endBeat > from)
            return true;

    return false;
}

// Writes the notes back into the file they came from. Tempo, instrument
// choices, controllers and other events are kept as they were.
juce::Result saveMidi (const Song& song, juce::OutputStream& stream);

// Replaces `song` only when the stream holds a readable MIDI file with notes.
juce::Result loadMidi (juce::InputStream& stream, Song& song);
