#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "LastFolder.h"
#include "PianoRoll.h"
#include "Player.h"

class MainComponent final : public juce::Component,
                            private juce::Timer
{
public:
    MainComponent()
    {
        openButton.onClick = [this] { chooseFile(); };
        status.setText ("Open a MIDI file to begin.", juce::dontSendNotification);
        view.setViewedComponent (&roll, false);
        playButton.onClick = [this] { togglePlay(); };
        playButton.setEnabled (false);

        // Hold playback while dragging, then carry on from the new spot.
        roll.onDragStart = [this]
        {
            resumeAfterDrag = player.isPlaying();
            player.pause();
        };
        roll.onDrag = [this] (double beat) { player.seek (song.secondsAt (beat)); };
        roll.onDragEnd = [this]
        {
            if (resumeAfterDrag)
                player.play();
        };
        audioError = devices.initialiseWithDefaultDevices (0, 2);
        devices.addAudioCallback (&player);

        addAndMakeVisible (openButton);
        addAndMakeVisible (playButton);
        addAndMakeVisible (status);
        addAndMakeVisible (view);
        setSize (960, 600);
        startTimerHz (30);
    }

    ~MainComponent() override { devices.removeAudioCallback (&player); }

    void paint (juce::Graphics& g) override { g.fillAll (juce::Colour (0xff15171c)); }

    void resized() override
    {
        auto area = getLocalBounds();
        auto bar = area.removeFromTop (48).reduced (10, 8);
        openButton.setBounds (bar.removeFromLeft (90));
        bar.removeFromLeft (8);
        playButton.setBounds (bar.removeFromLeft (90));
        bar.removeFromLeft (12);
        status.setBounds (bar);
        view.setBounds (area);
        fitRoll();
    }

private:
    void togglePlay()
    {
        if (audioError.isNotEmpty() || devices.getCurrentAudioDevice() == nullptr)
        {
            status.setText ("No audio output: " + audioError, juce::dontSendNotification);
            return;
        }

        if (player.isPlaying())
            player.stop();
        else
            player.play();
    }

    void timerCallback() override
    {
        const auto playing = player.isPlaying();
        playButton.setButtonText (playing ? "Stop" : "Play");

        // Dragging the line during playback stays in play mode.
        roll.showPlayingLanes (playing || (roll.isDragging() && resumeAfterDrag));

        if (roll.isDragging())
            return;

        if (! playing && ! wasPlaying)
            return;

        wasPlaying = playing;
        const auto beat = playing ? song.beatAt (player.seconds()) : 0.0;
        roll.setPlayhead (beat);

        // Follow the playhead by turning the page.
        const auto x = juce::roundToInt (roll.xFor (beat));

        if (x < view.getViewPositionX() + PianoRoll::leftWidth || x > view.getViewPositionX() + view.getViewWidth() - 40)
            view.setViewPosition (juce::jmax (0, x - PianoRoll::leftWidth), view.getViewPositionY());
    }

    void fitRoll()
    {
        const auto scrollBar = view.getScrollBarThickness();
        roll.fit (view.getWidth() - scrollBar, view.getHeight() - scrollBar);
    }

    void chooseFile()
    {
        chooser = std::make_unique<juce::FileChooser> ("Open a MIDI file",
                                                       lastFolder (settings),
                                                       "*.mid;*.midi");

        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& fc)
                              {
                                  if (fc.getResult() == juce::File())
                                      return;

                                  rememberFolder (settings, fc.getResult());
                                  open (fc.getResult());
                              });
    }

    // Saved in ~/.config/WaxStax.
    static juce::PropertiesFile::Options settingsOptions()
    {
        juce::PropertiesFile::Options options;
        options.applicationName = "WaxStax";
        options.filenameSuffix = ".settings";
        options.folderName = ".config/WaxStax";
        options.millisecondsBeforeSaving = 0;
        return options;
    }

    void open (const juce::File& file)
    {
        // The audio thread reads the song, so detach it while loading.
        devices.removeAudioCallback (&player);
        player.stop();

        juce::FileInputStream stream (file);
        const auto result = stream.openedOk() ? loadMidi (stream, song)
                                              : juce::Result::fail ("Could not open the file.");

        status.setText (result.wasOk() ? file.getFileName() : result.getErrorMessage(),
                        juce::dontSendNotification);
        devices.addAudioCallback (&player);
        playButton.setEnabled (! song.notes.empty());

        if (result.wasOk())
        {
            roll.songChanged();
            fitRoll();
            view.setViewPosition (0, 0);
        }
    }

    juce::PropertiesFile settings { settingsOptions() };
    Song song;
    PianoRoll roll { song };
    Player player { song };
    juce::AudioDeviceManager devices;
    juce::String audioError;
    bool wasPlaying = false, resumeAfterDrag = false;
    juce::Viewport view;
    juce::TextButton openButton { "Open..." };
    juce::TextButton playButton { "Play" };
    juce::Label status;
    std::unique_ptr<juce::FileChooser> chooser;
};
