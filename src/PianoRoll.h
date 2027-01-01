#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "Song.h"

class PianoRoll final : public juce::Component
{
public:
    static constexpr int keyWidth = 44;
    static constexpr float pixelsPerBeat = 48.0f;

    explicit PianoRoll (const Song& songToShow) : song (songToShow) {}

    // Sizes the roll to the song, filling at least the given area.
    void fit (int minWidth, int minHeight)
    {
        lowest = 127;
        highest = 0;

        for (const auto& note : song.notes)
        {
            lowest = juce::jmin (lowest, note.pitch);
            highest = juce::jmax (highest, note.pitch);
        }

        if (song.notes.empty())
        {
            lowest = 48;
            highest = 72;
        }

        lowest = juce::jmax (0, lowest - 2);
        highest = juce::jmin (127, highest + 2);
        const auto rows = highest - lowest + 1;
        rowHeight = juce::jlimit (8, 20, minHeight / rows);

        setSize (juce::jmax (minWidth, juce::roundToInt (xFor (song.lengthBeats)) + 40),
                 juce::jmax (minHeight, rows * rowHeight));
        repaint();
    }

    float xFor (double beat) const { return (float) keyWidth + (float) beat * pixelsPerBeat; }

    void setPlayhead (double beat)
    {
        playhead = beat;
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff1d2027));

        for (int pitch = lowest; pitch <= highest; ++pitch)
        {
            if (juce::MidiMessage::isMidiNoteBlack (pitch))
            {
                g.setColour (juce::Colour (0xff171a20));
                g.fillRect (0, yFor (pitch), getWidth(), rowHeight);
            }
        }

        const auto bar = juce::jmax (1.0, song.beatsPerBar);

        for (int beat = 0; xFor (beat) < (float) getWidth(); ++beat)
        {
            const auto isBar = std::fmod ((double) beat, bar) < 0.001;
            g.setColour (juce::Colour (isBar ? 0xff565e6e : 0xff2b303a));
            g.fillRect (xFor (beat), 0.0f, 1.0f, (float) getHeight());
        }

        for (const auto& note : song.notes)
        {
            g.setColour (colourFor (note.channel));
            g.fillRoundedRectangle (xFor (note.startBeat), (float) yFor (note.pitch) + 1.0f,
                                    juce::jmax (2.0f, (float) (note.endBeat - note.startBeat) * pixelsPerBeat - 1.0f),
                                    (float) rowHeight - 2.0f, 2.0f);
        }

        g.setColour (juce::Colour (0xffffb84d));
        g.fillRect (xFor (playhead), 0.0f, 2.0f, (float) getHeight());

        paintKeys (g);
    }

private:
    int yFor (int pitch) const { return (highest - pitch) * rowHeight; }

    static juce::Colour colourFor (int channel)
    {
        static const juce::uint32 colours[] { 0xff6fb7ff, 0xffc3a0ff, 0xff6ee0b0, 0xffff9d8a };
        return juce::Colour (colours[(channel - 1) % 4]);
    }

    // Keys stay at the left edge of the visible area while scrolling.
    void paintKeys (juce::Graphics& g) const
    {
        const auto left = -getX();
        g.setFont (juce::FontOptions (11.0f));

        for (int pitch = lowest; pitch <= highest; ++pitch)
        {
            const auto black = juce::MidiMessage::isMidiNoteBlack (pitch);
            g.setColour (juce::Colour (black ? 0xff2b303a : 0xffd5d9e2));
            g.fillRect (left, yFor (pitch), keyWidth, rowHeight - 1);

            if (pitch % 12 == 0)
            {
                g.setColour (juce::Colour (0xff15171c));
                g.drawText (juce::MidiMessage::getMidiNoteName (pitch, true, true, 4),
                            left, yFor (pitch), keyWidth - 4, rowHeight, juce::Justification::centredRight);
            }
        }
    }

    const Song& song;
    int lowest = 48, highest = 72, rowHeight = 14;
    double playhead = 0.0;
};
