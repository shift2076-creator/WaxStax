#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <map>
#include "BinaryData.h"
#include "Notation.h"
#include "Song.h"

// Treble, bass or grand staff for one track.
struct StaffView
{
    static constexpr int lineGap = 8;
    static constexpr int trebleBottomStep = 30; // E4
    static constexpr int bassBottomStep = 18;   // G2

    bool treble = true, bass = false;
    int writtenShift = 0; // 12 for guitar and bass, written an octave up
    int trebleY = 0, bassY = 0, height = 0; // bottom lines, from the top

    // Picks the clefs and leaves room for notes above and below them.
    void layout (const std::vector<Note>& notes, bool grand, int shift)
    {
        writtenShift = shift;
        int low = 127, high = 0, middle = 0;

        for (const auto& note : notes)
        {
            const auto pitch = juce::jmin (127, note.pitch + shift);
            low = juce::jmin (low, pitch);
            high = juce::jmax (high, pitch);
            middle += pitch >= 60 ? 1 : -1;
        }

        grand = grand || (low < 55 && high > 64);
        treble = grand || middle >= 0;
        bass = grand || middle < 0;

        const auto highest = spellPitch (high).step, lowest = spellPitch (low).step;
        const auto topStep = (treble ? trebleBottomStep : bassBottomStep) + 8;
        const auto lowStep = bass ? bassBottomStep : trebleBottomStep;

        const auto above = 28 + juce::jmax (0, highest - topStep) * 4;
        const auto below = 28 + juce::jmax (0, lowStep - lowest) * 4;

        trebleY = above + 32;
        bassY = treble ? trebleY + 72 : above + 32;
        height = (bass ? bassY : trebleY) + below;
    }

    // Lines run from `left` to `right`; notes are placed by `xFor (beat)`.
    template <typename XFor>
    void paint (juce::Graphics& g, const std::vector<Note>& notes, int top, int left, int right,
                double beatsPerBar, XFor xFor, juce::Colour ink) const
    {
        g.setColour (juce::Colour (0xff1d2027));
        g.fillRect (left, top, right - left, height);

        g.setColour (juce::Colour (0xff565e6e));

        for (double beat = 0.0; xFor (beat) < (float) right; beat += juce::jmax (1.0, beatsPerBar))
            g.fillRect (xFor (beat), (float) top, 1.0f, (float) height);

        g.setColour (juce::Colour (0xff6b7385));

        for (int line = 0; line < 5; ++line)
        {
            if (treble) g.fillRect (left, top + trebleY - line * lineGap, right - left, 1);
            if (bass)   g.fillRect (left, top + bassY - line * lineGap, right - left, 1);
        }

        // Notes that start together on a staff share one stem.
        std::map<std::pair<int, bool>, std::vector<const Note*>> chords;

        for (const auto& note : notes)
        {
            const auto upper = ! bass || (treble && note.pitch + writtenShift >= 60);
            chords[{ juce::roundToInt (note.startBeat * 48.0), upper }].push_back (&note);
        }

        std::map<std::pair<int, bool>, bool> sharpened; // (step, staff) within a bar
        int bar = -1;

        for (auto& [key, chord] : chords)
        {
            const auto upper = key.second;
            const auto startBeat = chord.front()->startBeat;
            const auto thisBar = (int) ((startBeat + 0.01) / juce::jmax (1.0, beatsPerBar));

            if (thisBar != bar)
            {
                sharpened.clear();
                bar = thisBar;
            }

            std::sort (chord.begin(), chord.end(), [] (const Note* a, const Note* b) { return a->pitch < b->pitch; });

            const auto bottomStep = upper ? trebleBottomStep : bassBottomStep;
            const auto bottomY = top + (upper ? trebleY : bassY);
            const auto x = xFor (startBeat) + 16.0f;
            const auto value = noteValue (chord.front()->endBeat - startBeat);

            float lowY = -1.0e6f, highY = 1.0e6f;
            int previousStep = -10;
            bool offset = false;

            for (const auto* note : chord)
            {
                const auto spelling = spellPitch (juce::jmin (127, note->pitch + writtenShift));
                const auto y = (float) (bottomY - (spelling.step - bottomStep) * 4);
                lowY = juce::jmax (lowY, y);
                highY = juce::jmin (highY, y);

                // A neighbouring note sits on the other side to stay readable.
                offset = spelling.step - previousStep == 1 && ! offset;
                previousStep = spelling.step;
                const auto headX = x + (offset ? 9.0f : 0.0f);

                g.setColour (juce::Colour (0xff6b7385));

                for (int v = bottomY + lineGap; v <= (int) y; v += lineGap)
                    g.fillRect (headX - 7.0f, (float) v, 14.0f, 1.0f);

                for (int v = bottomY - 5 * lineGap; v >= (int) y; v -= lineGap)
                    g.fillRect (headX - 7.0f, (float) v, 14.0f, 1.0f);

                g.setColour (ink);
                const juce::Rectangle<float> head (headX - 5.0f, y - 3.5f, 10.0f, 7.5f);

                if (value.filled)
                    g.fillEllipse (head);
                else
                    g.drawEllipse (head.reduced (0.5f), 1.6f);

                if (value.dotted)
                    g.fillEllipse (headX + 7.0f, y - 4.0f, 3.0f, 3.0f);

                const std::pair<int, bool> place { spelling.step, upper };
                const auto before = sharpened.count (place) != 0 && sharpened[place];

                if (spelling.sharp != before)
                    drawSymbol (g, spelling.sharp ? 0x266f : 0x266e, { x - 16.0f, y - 9.0f, 8.0f, 18.0f });

                sharpened[place] = spelling.sharp;
            }

            if (! value.stem)
                continue;

            const auto up = (lowY + highY) / 2.0f > (float) (bottomY - 2 * lineGap);
            const auto stemX = up ? x + 4.5f : x - 4.5f;
            const auto tip = up ? highY - 26.0f : lowY + 26.0f;

            g.setColour (ink);
            g.drawLine (stemX, up ? lowY : highY, stemX, tip, 1.3f);

            for (int flag = 0; flag < value.flags; ++flag)
            {
                const auto y = tip + (float) flag * (up ? 6.0f : -6.0f);
                g.drawLine (stemX, y, stemX + 7.0f, y + (up ? 9.0f : -9.0f), 2.0f);
            }
        }
    }

    // Clefs, drawn where the keys would be.
    void paintClefs (juce::Graphics& g, int top, int x) const
    {
        g.setColour (juce::Colour (0xffe8eaf0));

        if (treble)
            drawSymbol (g, 0x1d11e, { (float) x + 14.0f, (float) (top + trebleY) - 44.0f, 22.0f, 56.0f });

        if (bass)
            drawSymbol (g, 0x1d122, { (float) x + 14.0f, (float) (top + bassY) - 32.0f, 22.0f, 26.0f });

        if (writtenShift != 0)
        {
            g.setColour (juce::Colour (0xffa3a9b7));
            g.setFont (juce::FontOptions (10.0f));
            g.drawText ("8vb", x + 10, top + height - 16, 30, 12, juce::Justification::centred);
        }
    }

private:
    // Scales one glyph of the music font to fit the box.
    static void drawSymbol (juce::Graphics& g, juce::juce_wchar symbol, juce::Rectangle<float> box)
    {
        static const auto typeface = juce::Typeface::createSystemTypefaceFor (BinaryData::NotoMusicRegular_ttf,
                                                                              (size_t) BinaryData::NotoMusicRegular_ttfSize);

        juce::GlyphArrangement glyphs;
        glyphs.addLineOfText (juce::FontOptions (typeface).withHeight (40.0f),
                              juce::String::charToString (symbol), 0.0f, 0.0f);
        juce::Path path;
        glyphs.createPath (path);
        g.fillPath (path, path.getTransformToScaleToFit (box, true));
    }
};
