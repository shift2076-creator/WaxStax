#pragma once

#include "Edit.h"

// Collects notes played while recording, timed in beats.
class Recorder
{
public:
    void noteOn (int lane, int pitch, float velocity, double beat)
    {
        noteOff (lane, pitch, beat);
        held.push_back ({ pitch, 1, velocity, beat, beat, 0.0, 0.0, lane });
    }

    void noteOff (int lane, int pitch, double beat)
    {
        for (auto note = held.begin(); note != held.end(); ++note)
        {
            if (note->lane == lane && note->pitch == pitch)
            {
                finish (*note, beat);
                held.erase (note);
                return;
            }
        }
    }

    // Ends any held notes at `beat`, and hands over everything collected.
    std::vector<Note> take (double beat)
    {
        for (auto& note : held)
            finish (note, beat);

        held.clear();
        return std::exchange (done, {});
    }

private:
    void finish (Note note, double beat)
    {
        // A beat behind the start means a loop turned round while held.
        note.endBeat = juce::jmax (note.startBeat + minNoteBeats, beat);
        done.push_back (note);
    }

    std::vector<Note> held, done;
};

// Adds an empty lane on a new track of the file, returning its index.
inline int addLane (Song& song, const juce::String& name, int channel)
{
    juce::MidiMessageSequence track;
    track.addEvent (juce::MidiMessage::textMetaEvent (3, name), 0.0);
    song.source.addTrack (track);
    song.lanes.push_back (name);
    song.laneSources.emplace_back (song.source.getNumTracks() - 1, channel);
    return (int) song.lanes.size() - 1;
}

// Adds recorded notes, each shortened to stop before the next of its pitch.
// One that starts inside an existing note is left out. Returns how many went in.
inline int mergeTake (Song& song, const std::vector<Note>& take)
{
    int added = 0;

    for (auto note : take)
    {
        note.channel = song.laneSources[(size_t) note.lane].second;

        for (const auto& other : song.notes)
            if (other.lane == note.lane && other.pitch == note.pitch && other.startBeat > note.startBeat)
                note.endBeat = juce::jmin (note.endBeat, other.startBeat);

        if (fits (song, note, {}))
        {
            song.notes.push_back (note);
            ++added;
        }
    }

    refresh (song);
    return added;
}
