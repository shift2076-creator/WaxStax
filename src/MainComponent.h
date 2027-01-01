#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "InfoBar.h"
#include "LastFolder.h"
#include "PianoRoll.h"
#include "Player.h"
#include "Ruler.h"

class MainComponent final : public juce::Component,
                            private juce::Timer
{
public:
    // Runs `then`, first asking if there are changes that would be lost.
    void confirmDiscard (std::function<void()> then)
    {
        if (! history.unsaved())
        {
            then();
            return;
        }

        juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                          .withIconType (juce::MessageBoxIconType::WarningIcon)
                                          .withTitle ("Unsaved changes")
                                          .withMessage ("Your changes to " + currentFile.getFileName() + " are not saved.")
                                          .withButton ("Discard", 1)
                                          .withButton ("Cancel", 0)
                                          .withAssociatedComponent (this),
                                      [then] (int choice)
                                      {
                                          if (choice == 1)
                                              then();
                                      });
    }

    MainComponent()
    {
        openButton.onClick = [this] { confirmDiscard ([this] { chooseFile(); }); };
        status.setText ("Open a MIDI file to begin.", juce::dontSendNotification);
        view.setViewedComponent (&roll, false);
        playButton.onClick = [this] { togglePlay(); };
        playButton.setEnabled (false);
        saveButton.onClick = [this] { chooseSaveFile(); };
        saveButton.setEnabled (false);

        // The audio thread reads the song, so detach it during each edit.
        roll.withSongLocked = [this] (const std::function<void()>& change)
        {
            devices.removeAudioCallback (&player);
            change();
            devices.addAudioCallback (&player);
        };
        roll.onEdited = [this] (std::vector<Note> before)
        {
            history.changed (std::move (before));
            songEdited();
        };
        setWantsKeyboardFocus (true);
        roll.onViewChanged = [this]
        {
            infoBar.repaint();
            ruler.repaint();
        };
        ruler.onMarked = [this] (std::optional<Bars> bars)
        {
            loopBars = bars;
            loopOn = loopOn && bars.has_value();
            applyLoop();
        };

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
        addAndMakeVisible (saveButton);
        addAndMakeVisible (status);
        addAndMakeVisible (infoBar);
        addAndMakeVisible (ruler);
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
        bar.removeFromLeft (8);
        saveButton.setBounds (bar.removeFromLeft (90));
        bar.removeFromLeft (12);
        status.setBounds (bar);
        infoBar.setBounds (area.removeFromTop (24));
        ruler.setBounds (area.removeFromTop (18));
        view.setBounds (area);
        fitRoll();
    }

    // Delete, Ctrl+Z, Ctrl+Shift+Z or Ctrl+Y, Ctrl+S, and L to loop.
    bool keyPressed (const juce::KeyPress& key) override
    {
        const auto command = key.getModifiers().isCommandDown();
        const auto shift = key.getModifiers().isShiftDown();
        const auto letter = juce::CharacterFunctions::toLowerCase ((juce::juce_wchar) key.getKeyCode());

        if (key.isKeyCode (juce::KeyPress::deleteKey) || key.isKeyCode (juce::KeyPress::backspaceKey))
            roll.removeSelected();
        else if (command && letter == 'z' && ! shift)
            undoOrRedo (true);
        else if (command && (letter == 'y' || (letter == 'z' && shift)))
            undoOrRedo (false);
        else if (command && letter == 's' && saveButton.isEnabled())
            chooseSaveFile();
        else if (! command && letter == 'l')
            toggleLoop();
        else
            return false;

        return true;
    }

    // Turning the loop on with nothing marked takes the bar being played.
    void toggleLoop()
    {
        if (song.lanes.empty())
            return;

        loopOn = ! loopOn;

        if (loopOn && ! loopBars)
        {
            const auto bar = barAt (song.beatAt (player.seconds()), juce::jmax (1.0, song.beatsPerBar));
            loopBars = Bars { bar, bar };
        }

        applyLoop();
    }

    void applyLoop()
    {
        const auto bar = juce::jmax (1.0, song.beatsPerBar);

        if (loopOn && loopBars)
            player.setLoop (song.secondsAt (loopBars->first * bar), song.secondsAt ((loopBars->last + 1) * bar));
        else
            player.clearLoop();

        ruler.setLoop (loopBars, loopOn);
    }

    void undoOrRedo (bool undo)
    {
        if (player.isPlaying())
            return;

        bool done = false;
        roll.withSongLocked ([&] { done = undo ? history.undo (song) : history.redo (song); });

        if (done)
        {
            roll.notesChanged();
            songEdited();
        }
    }

    // A star marks changes not yet saved.
    void songEdited()
    {
        status.setText (currentFile.getFileName() + (history.unsaved() ? " *" : ""), juce::dontSendNotification);
        playButton.setEnabled (! song.notes.empty());
    }

    void chooseSaveFile()
    {
        chooser = std::make_unique<juce::FileChooser> ("Save as MIDI", currentFile, "*.mid;*.midi");

        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::warnAboutOverwriting,
                              [this] (const juce::FileChooser& fc) { save (fc.getResult()); });
    }

    void save (juce::File file)
    {
        if (file == juce::File())
            return;

        if (file.getFileExtension().isEmpty())
        {
            file = file.withFileExtension ("mid");

            // The dialog did not warn about this name, so leave it alone.
            if (file.exists())
            {
                status.setText (file.getFileName() + " exists. Type the full name to replace it.",
                                juce::dontSendNotification);
                return;
            }
        }

        // Write beside the target first, so a failure cannot damage it.
        const juce::TemporaryFile temporary (file);
        auto result = juce::Result::fail ("Could not write the file.");

        if (auto stream = temporary.getFile().createOutputStream())
            result = saveMidi (song, *stream);

        if (result.failed() || ! temporary.overwriteTargetFileWithTemporary())
        {
            status.setText ("Could not save " + file.getFileName(), juce::dontSendNotification);
            return;
        }

        currentFile = file;
        rememberFolder (settings, file);
        history.markSaved();
        songEdited();
    }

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
        roll.editable = ! playing && ! roll.isDragging();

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
            currentFile = file;
            history.clear();
            loopBars.reset();
            loopOn = false;
            applyLoop();
            saveButton.setEnabled (true);
            roll.songChanged();
            fitRoll();
            view.setViewPosition (0, 0);
        }
    }

    juce::PropertiesFile settings { settingsOptions() };
    Song song;
    History history;
    juce::File currentFile;
    PianoRoll roll { song };
    InfoBar infoBar { song, roll };
    Ruler ruler { song, roll };
    std::optional<Bars> loopBars;
    bool loopOn = false;
    Player player { song };
    juce::AudioDeviceManager devices;
    juce::String audioError;
    bool wasPlaying = false, resumeAfterDrag = false;
    juce::Viewport view;
    juce::TextButton openButton { "Open..." };
    juce::TextButton playButton { "Play" };
    juce::TextButton saveButton { "Save as..." };
    juce::Label status;
    std::unique_ptr<juce::FileChooser> chooser;
};
