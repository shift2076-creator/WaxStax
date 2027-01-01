#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "Song.h"

// One piano roll lane per track, stacked on a shared timeline.
class PianoRoll final : public juce::Component
{
public:
    static constexpr int headerWidth = 72;
    static constexpr int keyWidth = 44;
    static constexpr int leftWidth = headerWidth + keyWidth;
    static constexpr float pixelsPerBeat = 48.0f;

    explicit PianoRoll (const Song& songToShow) : song (songToShow) {}

    // Sizes the roll to the song, filling at least the given area.
    void fit (int minWidth, int minHeight)
    {
        lanes.assign (song.lanes.size(), {});

        for (const auto& note : song.notes)
        {
            auto& lane = lanes[(size_t) note.lane];
            lane.lowest = juce::jmin (lane.lowest, note.pitch);
            lane.highest = juce::jmax (lane.highest, note.pitch);
        }

        int rows = 0;

        for (auto& lane : lanes)
        {
            lane.lowest = juce::jmax (0, lane.lowest - 1);
            lane.highest = juce::jmin (127, lane.highest + 1);
            rows += lane.highest - lane.lowest + 1;
        }

        // Shrink rows to show every lane at once, down to a readable minimum.
        rowHeight = juce::jlimit (6, 16, (minHeight - laneGap * (int) lanes.size()) / juce::jmax (1, rows));

        int height = 0;

        for (auto& lane : lanes)
        {
            lane.top = height;
            lane.height = juce::jmax (40, (lane.highest - lane.lowest + 1) * rowHeight);
            height += lane.height + laneGap;
        }

        setSize (juce::jmax (minWidth, juce::roundToInt (xFor (song.lengthBeats)) + 40),
                 juce::jmax (minHeight, height));
        repaint();
    }

    float xFor (double beat) const { return (float) leftWidth + (float) beat * pixelsPerBeat; }

    void setPlayhead (double beat)
    {
        playhead = beat;
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff1d2027));

        for (const auto& lane : lanes)
        {
            for (int pitch = lane.lowest; pitch <= lane.highest; ++pitch)
            {
                if (juce::MidiMessage::isMidiNoteBlack (pitch))
                {
                    g.setColour (juce::Colour (0xff171a20));
                    g.fillRect (0, yFor (lane, pitch), getWidth(), rowHeight);
                }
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
            g.setColour (colourFor (note.lane));
            g.fillRoundedRectangle (xFor (note.startBeat), (float) yFor (lanes[(size_t) note.lane], note.pitch) + 1.0f,
                                    juce::jmax (2.0f, (float) (note.endBeat - note.startBeat) * pixelsPerBeat - 1.0f),
                                    (float) rowHeight - 1.0f, 2.0f);
        }

        for (const auto& lane : lanes)
        {
            g.setColour (juce::Colour (0xff0e1014));
            g.fillRect (0, lane.top + lane.height, getWidth(), laneGap);
        }

        g.setColour (juce::Colour (0xffffb84d));
        g.fillRect (xFor (playhead), 0.0f, 2.0f, (float) getHeight());

        paintLeft (g);
    }

private:
    struct Lane
    {
        int lowest = 127, highest = 0, top = 0, height = 0;
    };

    static constexpr int laneGap = 3;

    int yFor (const Lane& lane, int pitch) const { return lane.top + (lane.highest - pitch) * rowHeight; }

    static juce::Colour colourFor (int lane)
    {
        static const juce::uint32 colours[] { 0xff6fb7ff, 0xffc3a0ff, 0xff6ee0b0, 0xffff9d8a };
        return juce::Colour (colours[lane % 4]);
    }

    // Names and keys stay at the left edge of the visible area while scrolling.
    void paintLeft (juce::Graphics& g) const
    {
        const auto left = -getX();

        for (size_t i = 0; i < lanes.size(); ++i)
        {
            const auto& lane = lanes[i];

            g.setColour (juce::Colour (0xff1d2027));
            g.fillRect (left, lane.top, headerWidth, lane.height);

            g.setColour (colourFor ((int) i));
            g.fillRoundedRectangle ((float) left + 6.0f, (float) lane.top + 9.0f, 8.0f, 8.0f, 2.0f);

            // Name and type stacked, to keep the column narrow.
            g.setColour (juce::Colour (0xffe8eaf0));
            g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
            g.drawText (song.lanes[i], left + 18, lane.top + 4, headerWidth - 24, 18, juce::Justification::centredRight);

            g.setColour (juce::Colour (0xffa7adba));
            g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
            g.drawText ("MIDI", left + 18, lane.top + 22, headerWidth - 24, 14, juce::Justification::centredRight);

            g.setFont (juce::FontOptions (10.0f));

            for (int pitch = lane.lowest; pitch <= lane.highest; ++pitch)
            {
                const auto black = juce::MidiMessage::isMidiNoteBlack (pitch);
                g.setColour (juce::Colour (black ? 0xff2b303a : 0xffd5d9e2));
                g.fillRect (left + headerWidth, yFor (lane, pitch), keyWidth, rowHeight - 1);

                if (pitch % 12 == 0)
                {
                    g.setColour (juce::Colour (0xff15171c));
                    g.drawText (juce::MidiMessage::getMidiNoteName (pitch, true, true, 4),
                                left + headerWidth, yFor (lane, pitch) - 2, keyWidth - 4, rowHeight + 4,
                                juce::Justification::centredRight);
                }
            }
        }
    }

    const Song& song;
    std::vector<Lane> lanes;
    int rowHeight = 14;
    double playhead = 0.0;
};
