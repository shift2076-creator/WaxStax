#pragma once

#include "Song.h"
#include <algorithm>
#include <optional>

constexpr double minNoteBeats = 0.25; // a sixteenth, also the editing grid

// To the nearest grid line.
inline double snapped (double beats) { return std::round (beats / minNoteBeats) * minNoteBeats; }

// Brings times, order and length up to date after the notes change.
inline void refresh (Song& song)
{
    song.lengthBeats = song.lengthSeconds = 0.0;

    for (auto& note : song.notes)
    {
        note.startSeconds = song.secondsAt (note.startBeat);
        note.endSeconds = song.secondsAt (note.endBeat);
        song.lengthBeats = juce::jmax (song.lengthBeats, note.endBeat);
        song.lengthSeconds = juce::jmax (song.lengthSeconds, note.endSeconds);
    }

    std::stable_sort (song.notes.begin(), song.notes.end(),
                      [] (const Note& a, const Note& b) { return a.startBeat < b.startBeat; });
}

// Notes of one pitch cannot overlap in a lane: MIDI could not tell them apart.
inline bool fits (const Song& song, const Note& wanted, std::optional<size_t> ignoring)
{
    if (wanted.pitch < 0 || wanted.pitch > 127 || wanted.startBeat < 0.0 || wanted.endBeat <= wanted.startBeat)
        return false;

    for (size_t i = 0; i < song.notes.size(); ++i)
    {
        const auto& other = song.notes[i];

        if (ignoring != i && other.lane == wanted.lane && other.pitch == wanted.pitch
            && other.startBeat < wanted.endBeat && other.endBeat > wanted.startBeat)
            return false;
    }

    return true;
}

inline std::optional<size_t> indexOf (const Song& song, const Note& wanted)
{
    for (size_t i = 0; i < song.notes.size(); ++i)
    {
        const auto& note = song.notes[i];

        if (note.lane == wanted.lane && note.pitch == wanted.pitch
            && juce::exactlyEqual (note.startBeat, wanted.startBeat))
            return i;
    }

    return {};
}

// Both return the note's new place in the list, or nothing if it does not fit.
inline std::optional<size_t> addNote (Song& song, int lane, int pitch, double start, double length)
{
    const Note note { pitch, song.laneSources[(size_t) lane].second, 0.8f, start, start + length, 0.0, 0.0, lane };

    if (! fits (song, note, {}))
        return {};

    song.notes.push_back (note);
    refresh (song);
    return indexOf (song, note);
}

inline std::optional<size_t> changeNote (Song& song, size_t index, int pitch, double start, double end)
{
    auto note = song.notes[index];
    note.pitch = pitch;
    note.startBeat = start;
    note.endBeat = end;

    if (! fits (song, note, index))
        return {};

    song.notes[index] = note;
    refresh (song);
    return indexOf (song, note);
}

inline void removeNote (Song& song, size_t index)
{
    song.notes.erase (song.notes.begin() + (std::ptrdiff_t) index);
    refresh (song);
}

// Undo and redo, as copies of the notes. Also knows if they differ from disk.
class History
{
public:
    // Call with the notes as they were, once an edit has changed them.
    void changed (std::vector<Note> before)
    {
        undos.push_back ({ std::move (before), current });
        redos.clear();
        current = ++latest;
    }

    bool undo (Song& song) { return step (song, undos, redos); }
    bool redo (Song& song) { return step (song, redos, undos); }

    bool unsaved() const { return current != saved; }
    void markSaved() { saved = current; }
    void clear() { *this = {}; }

private:
    struct State
    {
        std::vector<Note> notes;
        int id;
    };

    bool step (Song& song, std::vector<State>& from, std::vector<State>& to)
    {
        if (from.empty())
            return false;

        to.push_back ({ std::move (song.notes), current });
        song.notes = std::move (from.back().notes);
        current = from.back().id;
        from.pop_back();
        refresh (song);
        return true;
    }

    std::vector<State> undos, redos;
    int current = 0, latest = 0, saved = 0;
};
