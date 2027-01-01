#pragma once

#include "Loop.h"
#include "PianoRoll.h"
#include <optional>

// Bar numbers above the timeline. Drag across them to mark the bars to loop,
// or click without dragging to clear the mark.
class Ruler final : public juce::Component
{
public:
    Ruler (const Song& songToShow, const PianoRoll& timeline) : song (songToShow), roll (timeline) {}

    // Called when the user marks or clears the loop.
    std::function<void (std::optional<Bars>)> onMarked;

    void setLoop (std::optional<Bars> bars, bool looping)
    {
        marked = bars;
        on = looping;
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff1d2027));
        g.reduceClipRegion (PianoRoll::leftWidth, 0, getWidth() - PianoRoll::leftWidth, getHeight());

        if (song.lanes.empty())
            return;

        const auto bar = juce::jmax (1.0, song.beatsPerBar);
        const auto x = [this] (double beat) { return roll.xFor (beat) + (float) roll.getX(); };

        if (marked)
        {
            g.setColour (juce::Colour (on ? 0xff8a6a3a : 0xff3b465c));
            g.fillRect (x (marked->first * bar), 0.0f, x ((marked->last + 1) * bar) - x (marked->first * bar),
                        (float) getHeight());
        }

        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));

        for (int n = 0; x (n * bar) < (float) getWidth(); ++n)
        {
            const auto left = x (n * bar);
            g.setColour (juce::Colour (0xff565e6e));
            g.fillRect (left, 0.0f, 1.0f, (float) getHeight());
            g.setColour (juce::Colour (0xffc3c8d3));
            g.drawText (juce::String (n + 1), juce::Rectangle<float> (left + 4.0f, 0.0f, 40.0f, (float) getHeight()),
                        juce::Justification::centredLeft);
        }
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (song.lanes.empty() || e.mouseDownPosition.x < (float) PianoRoll::leftWidth)
            return;

        const auto beatAt = [this] (float at)
        {
            return (double) (at - (float) roll.getX() - roll.xFor (0.0)) / (roll.xFor (1.0) - roll.xFor (0.0));
        };

        marked = e.mouseWasDraggedSinceMouseDown()
                     ? std::optional<Bars> (barsBetween (beatAt (e.mouseDownPosition.x), beatAt (e.position.x),
                                                         juce::jmax (1.0, song.beatsPerBar)))
                     : std::nullopt;
        repaint();

        if (onMarked != nullptr)
            onMarked (marked);
    }

private:
    const Song& song;
    const PianoRoll& roll;
    std::optional<Bars> marked;
    bool on = false;
};
