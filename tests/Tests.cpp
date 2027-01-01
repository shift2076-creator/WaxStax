#include "Song.h"
#include <cmath>
#include <iostream>

static int failures = 0;

#define CHECK(condition) \
    do { if (! (condition)) { std::cerr << "FAILED line " << __LINE__ << ": " #condition "\n"; ++failures; } } while (false)

static bool near (double a, double b) { return std::abs (a - b) < 1.0e-3; }

// Two notes at 120 bpm, then the tempo halves to 60 bpm before the second.
static juce::MemoryBlock exampleMidi()
{
    juce::MidiMessageSequence track;
    track.addEvent (juce::MidiMessage::tempoMetaEvent (500000), 0);
    track.addEvent (juce::MidiMessage::timeSignatureMetaEvent (3, 4), 0);
    track.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 0);
    track.addEvent (juce::MidiMessage::noteOff (1, 60), 480);
    track.addEvent (juce::MidiMessage::tempoMetaEvent (1000000), 480);
    track.addEvent (juce::MidiMessage::noteOn (1, 64, 0.8f), 480);
    track.addEvent (juce::MidiMessage::noteOff (1, 64), 960);

    juce::MidiFile file;
    file.setTicksPerQuarterNote (480);
    file.addTrack (track);

    juce::MemoryOutputStream out;
    file.writeTo (out);
    return out.getMemoryBlock();
}

static void testLoadMidi()
{
    const auto data = exampleMidi();
    juce::MemoryInputStream in (data, false);
    Song song;

    CHECK (loadMidi (in, song).wasOk());
    CHECK (song.notes.size() == 2);

    if (song.notes.size() != 2)
        return;

    CHECK (song.notes[0].pitch == 60);
    CHECK (near (song.notes[0].endSeconds, 0.5));
    CHECK (near (song.notes[1].startBeat, 1.0));
    CHECK (near (song.notes[1].endSeconds, 1.5));
    CHECK (near (song.beatsPerBar, 3.0));
    CHECK (near (song.beatAt (0.25), 0.5));
    CHECK (near (song.beatAt (1.0), 1.5));

    juce::MemoryInputStream rubbish ("not midi", 8, false);
    CHECK (loadMidi (rubbish, song).failed());
    CHECK (song.notes.size() == 2);
}

int main()
{
    testLoadMidi();
    return failures == 0 ? 0 : 1;
}
