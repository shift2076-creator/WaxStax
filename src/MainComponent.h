#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "PianoRoll.h"

class MainComponent final : public juce::Component
{
public:
    MainComponent()
    {
        openButton.onClick = [this] { chooseFile(); };
        status.setText ("Open a MIDI file to begin.", juce::dontSendNotification);
        view.setViewedComponent (&roll, false);

        addAndMakeVisible (openButton);
        addAndMakeVisible (status);
        addAndMakeVisible (view);
        setSize (960, 600);
    }

    void paint (juce::Graphics& g) override { g.fillAll (juce::Colour (0xff15171c)); }

    void resized() override
    {
        auto area = getLocalBounds();
        auto bar = area.removeFromTop (48).reduced (10, 8);
        openButton.setBounds (bar.removeFromLeft (90));
        bar.removeFromLeft (12);
        status.setBounds (bar);
        view.setBounds (area);
        fitRoll();
    }

private:
    void fitRoll()
    {
        const auto scrollBar = view.getScrollBarThickness();
        roll.fit (view.getWidth() - scrollBar, view.getHeight() - scrollBar);
    }

    void chooseFile()
    {
        chooser = std::make_unique<juce::FileChooser> ("Open a MIDI file",
                                                       juce::File::getSpecialLocation (juce::File::userHomeDirectory),
                                                       "*.mid;*.midi");

        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& fc)
                              {
                                  if (fc.getResult() != juce::File())
                                      open (fc.getResult());
                              });
    }

    void open (const juce::File& file)
    {
        juce::FileInputStream stream (file);
        const auto result = stream.openedOk() ? loadMidi (stream, song)
                                              : juce::Result::fail ("Could not open the file.");

        status.setText (result.wasOk() ? file.getFileName() : result.getErrorMessage(),
                        juce::dontSendNotification);

        if (result.wasOk())
        {
            fitRoll();
            view.setViewPosition (0, 0);
        }
    }

    Song song;
    PianoRoll roll { song };
    juce::Viewport view;
    juce::TextButton openButton { "Open..." };
    juce::Label status;
    std::unique_ptr<juce::FileChooser> chooser;
};
