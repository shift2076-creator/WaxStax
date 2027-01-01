#pragma once

#include "PianoRoll.h"

// Key, tempo and time signature above the timeline: one solid block from each
// change to the next. It follows the timeline's scrolling and zoom.
class InfoBar final : public juce::Component
{
public:
    InfoBar (const Song& songToShow, const PianoRoll& timeline) : song (songToShow), roll (timeline) {}

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff15171c));
        g.reduceClipRegion (PianoRoll::leftWidth, 0, getWidth() - PianoRoll::leftWidth, getHeight());
        g.setFont (juce::FontOptions (12.0f, juce::Font::bold));

        const auto segments = infoSegments (song);

        for (size_t i = 0; i < segments.size(); ++i)
        {
            const auto start = roll.xFor (segments[i].beat) + (float) roll.getX();
            const auto end = i + 1 < segments.size() ? roll.xFor (segments[i + 1].beat) + (float) roll.getX()
                                                     : (float) getWidth();

            if (end <= (float) PianoRoll::leftWidth || start >= (float) getWidth())
                continue;

            g.setColour (juce::Colour (i % 2 == 0 ? 0xff3b465c : 0xff4d5a75));
            g.fillRect (start, 2.0f, juce::jmax (1.0f, end - start - 2.0f), (float) getHeight() - 4.0f);

            // The words stay on screen while any of their block does.
            const auto left = juce::jmax (start, (float) PianoRoll::leftWidth) + 8.0f;
            g.setColour (juce::Colour (0xffe8eaf0));
            g.drawText (segments[i].text, juce::Rectangle<float> (left, 0.0f, end - left - 6.0f, (float) getHeight()),
                        juce::Justification::centredLeft);
        }
    }

private:
    const Song& song;
    const PianoRoll& roll;
};
