#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "InfoBar.h"
#include "LastFolder.h"
#include "PianoRoll.h"
#include "Player.h"
#include "Record.h"
#include "Remote.h"
#include "Ruler.h"
#include <WebData.h>

class MainComponent final : public juce::Component,
                            private juce::Timer
{
public:
    // Runs `then`, first asking if there are changes that would be lost.
    void confirmDiscard (std::function<void()> then)
    {
        finishRecording();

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
        // A short buffer, so tapped notes sound sooner. JUCE's default is 512.
        juce::AudioDeviceManager::AudioDeviceSetup shortBuffer;
        shortBuffer.bufferSize = 256;
        audioError = devices.initialise (0, 2, nullptr, true, {}, &shortBuffer);
        devices.addAudioCallback (&player);

        tabletButton.onClick = [this] { showTablet(); };
        addAndMakeVisible (tabletButton);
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

    ~MainComponent() override
    {
        remote.reset(); // before anything its commands use
        devices.removeAudioCallback (&player);
    }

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
        tabletButton.setBounds (bar.removeFromRight (90));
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
        finishRecording();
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

    bool hasAudio()
    {
        if (audioError.isEmpty() && devices.getCurrentAudioDevice() != nullptr)
            return true;

        status.setText ("No audio output: " + audioError, juce::dontSendNotification);
        return false;
    }

    void togglePlay()
    {
        if (! hasAudio())
            return;

        if (player.isPlaying())
            stopPlaying();
        else
            player.play();
    }

    void stopPlaying()
    {
        finishRecording(); // while the position still says where we are
        player.stop();
    }

    // Recording plays the song and keeps what is tapped on the tablet.
    void toggleRecord()
    {
        if (recording)
        {
            finishRecording();
        }
        else if (! song.lanes.empty() && hasAudio())
        {
            recording = true;
            lastWrap = player.loopCount();
            player.setRunOn (true);
            player.play();
            status.setText (currentFile.getFileName() + "  (recording)", juce::dontSendNotification);
        }
    }

    void finishRecording()
    {
        if (! recording)
            return;

        commitLoopPass();
        recording = false;
        player.setRunOn (false);
        commitTake (song.beatAt (player.seconds()));
        songEdited();
    }

    // Each time round a loop is its own undo step.
    void commitLoopPass()
    {
        if (recording && loopBars && player.loopCount() != lastWrap)
            commitTake ((loopBars->last + 1) * juce::jmax (1.0, song.beatsPerBar));

        lastWrap = player.loopCount();
    }

    void commitTake (double beat)
    {
        const auto take = recorder.take (beat);

        if (take.empty())
            return;

        auto before = song.notes;
        int added = 0;
        roll.withSongLocked ([&] { added = mergeTake (song, take); });

        if (added > 0)
        {
            history.changed (std::move (before));
            roll.notesChanged();
            songEdited();
        }
    }

    // The first lane on the drum channel, or -1.
    int drumLane() const
    {
        for (size_t i = 0; i < song.laneSources.size(); ++i)
            if (song.laneSources[i].second == 10)
                return (int) i;

        return -1;
    }

    // A key or pad going down or up. `target` is a lane number, or "d" for drums.
    void playNote (bool down, const juce::String& target, int pitch, float velocity)
    {
        if (pitch < 0 || pitch > 127)
            return;

        commitLoopPass();
        auto lane = target == "d" ? drumLane() : target.getIntValue();
        const auto valid = lane >= 0 && lane < (int) song.lanes.size();
        const auto drum = target == "d" || (valid && song.laneSources[(size_t) lane].second == 10);

        if (down)
            player.live.noteOn (pitch, drum, velocity);
        else
            player.live.noteOff (pitch, drum);

        if (! recording || ! player.isPlaying())
            return;

        if (down && drum && lane < 0)
        {
            roll.withSongLocked ([&] { lane = addLane (song, "Drums", 10); });
            roll.notesChanged();
        }

        if (lane < 0 || lane >= (int) song.lanes.size())
            return;

        const auto beat = song.beatAt (player.seconds());

        if (down)
            recorder.noteOn (lane, pitch, velocity, beat);
        else
            recorder.noteOff (lane, pitch, beat);
    }

    void seekToBeat (double beat)
    {
        player.seek (song.secondsAt (juce::jlimit (0.0, song.lengthBeats, beat)));
    }

    // One line sent by the tablet.
    void runCommand (const juce::String& line)
    {
        const auto words = juce::StringArray::fromTokens (line, " ", "");
        const auto& name = words[0];
        const auto loaded = ! song.lanes.empty();

        if ((name == "on" || name == "off") && words.size() >= 3)
        {
            playNote (name == "on", words[1], words[2].getIntValue(),
                      juce::jlimit (0.05f, 1.0f, words.size() > 3 ? words[3].getFloatValue() : 0.8f));
        }
        else if (name == "alloff")
            player.live.allOff();
        else if (name == "play" && playButton.isEnabled() && hasAudio())
        {
            if (player.isPlaying())
            {
                finishRecording();
                player.pause();
            }
            else
                player.play();
        }
        else if (name == "stop")
            stopPlaying();
        else if (name == "record")
            toggleRecord();
        else if (name == "open")
            confirmDiscard ([this] { chooseFile(); });
        else if (name == "save" && saveButton.isEnabled())
            chooseSaveFile();
        else if (name == "undo")
            undoOrRedo (true);
        else if (name == "redo")
            undoOrRedo (false);
        else if (name == "delete")
            roll.removeSelected();
        else if (name == "loop")
            toggleLoop();
        else if (name == "fit")
            roll.setFitTracks (! roll.fittingTracks());
        else if (name == "start" && loaded)
            player.seek (0.0);
        else if (name == "seek" && loaded)
            seekToBeat (words[1].getDoubleValue() * song.lengthBeats);
        else if ((name == "note" || name == "bar") && loaded)
        {
            const auto beat = song.beatAt (player.seconds());
            const auto step = name == "bar" ? juce::jmax (1.0, song.beatsPerBar) : beatLength (beat);
            seekToBeat (steppedBeat (beat, step, juce::jlimit (-64, 64, words[1].getIntValue())));
        }
    }

    // One beat of the time signature, in quarter notes.
    double beatLength (double beat) const
    {
        const auto lower = valueAt (song.meters, beat, "4/4").fromFirstOccurrenceOf ("/", false, false).getIntValue();
        return lower > 0 ? 4.0 / lower : 1.0;
    }

    // What the tablet shows.
    juce::String tabletState() const
    {
        const auto beat = song.lanes.empty() ? 0.0 : song.beatAt (player.seconds());
        const auto bar = juce::jmax (1.0, song.beatsPerBar);
        const auto seconds = player.seconds();
        const auto minutes = (int) (seconds / 60.0);
        juce::Array<juce::var> lanes;

        for (size_t i = 0; i < song.lanes.size(); ++i)
        {
            auto* lane = new juce::DynamicObject();
            lane->setProperty ("name", song.lanes[i]);
            lane->setProperty ("drums", song.laneSources[i].second == 10);
            lanes.add (juce::var (lane));
        }

        auto* state = new juce::DynamicObject();
        state->setProperty ("file", currentFile.getFileName());
        state->setProperty ("playing", player.isPlaying());
        state->setProperty ("recording", recording);
        state->setProperty ("loop", loopOn);
        state->setProperty ("loopText", loopBars ? juce::String (loopBars->first + 1) + " - "
                                                       + juce::String (loopBars->last + 1)
                                                 : juce::String());
        state->setProperty ("fit", roll.fittingTracks());
        state->setProperty ("bar", (int) (beat / bar) + 1);
        state->setProperty ("beat", (int) (std::fmod (beat, bar) / beatLength (beat)) + 1);
        state->setProperty ("beats", juce::jmax (1, juce::roundToInt (bar / beatLength (beat))));
        state->setProperty ("time", juce::String (minutes) + ":"
                                        + juce::String (seconds - 60.0 * minutes, 1).paddedLeft ('0', 4));
        state->setProperty ("tempo", valueAt (song.tempos, beat, "120 BPM"));
        state->setProperty ("sig", valueAt (song.meters, beat, "4/4"));
        state->setProperty ("key", valueAt (song.keys, beat, "not set"));
        state->setProperty ("position", song.lengthBeats > 0.0 ? juce::jlimit (0.0, 1.0, beat / song.lengthBeats)
                                                               : 0.0);
        state->setProperty ("lanes", lanes);
        return juce::JSON::toString (juce::var (state), true);
    }

    // Turns the tablet server on if need be, and shows how to connect.
    void showTablet()
    {
        constexpr int port = 8123;

        if (remote == nullptr)
        {
            auto server = std::make_unique<Remote> (std::string (WebData::pad_html, (size_t) WebData::pad_htmlSize),
                                                    Remote::newCode());
            server->setState (tabletState());
            server->onCommands = [safe = juce::Component::SafePointer<MainComponent> (this)] (const juce::StringArray& lines)
            {
                juce::MessageManager::callAsync ([safe, lines]
                {
                    if (auto* main = safe.getComponent())
                        for (const auto& line : lines)
                            main->runCommand (line);
                });
            };

            if (! server->start (port))
            {
                status.setText ("Could not use port " + juce::String (port) + " for the tablet.",
                                juce::dontSendNotification);
                return;
            }

            remote = std::move (server);
        }

        juce::String addresses;

        for (const auto& address : juce::IPAddress::getAllAddresses (false))
            if (address != juce::IPAddress::local())
                addresses << "    http://" << address.toString() << ":" << port << "\n";

        juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                          .withTitle ("Tablet control")
                                          .withMessage ("On the tablet, on the same network, open:\n" + addresses
                                                        + "\nthen enter the code  " + remote->code())
                                          .withButton ("Done", 1)
                                          .withButton ("Turn off", 2)
                                          .withAssociatedComponent (this),
                                      [safe = juce::Component::SafePointer<MainComponent> (this)] (int choice)
                                      {
                                          if (safe != nullptr && choice == 2)
                                          {
                                              safe->remote.reset();
                                              safe->player.live.allOff();
                                          }
                                      });
    }

    // Keeps the tablet up to date, and quietens its notes if it goes away.
    void updateTablet()
    {
        if (remote == nullptr)
            return;

        remote->setState (tabletState());
        const auto connected = remote->seenWithin (2000);

        if (tabletConnected && ! connected)
            player.live.allOff();

        tabletConnected = connected;
    }

    void timerCallback() override
    {
        commitLoopPass();

        if (recording && ! player.isPlaying())
            finishRecording();

        // Reaching the end rewinds, ready to play again.
        if (wasPlaying && ! player.isPlaying() && ! song.lanes.empty() && player.seconds() >= song.lengthSeconds)
            player.stop();

        updateTablet();

        const auto playing = player.isPlaying();
        playButton.setButtonText (playing ? "Stop" : "Play");
        roll.editable = ! playing && ! roll.isDragging();

        // Dragging the line during playback stays in play mode.
        roll.showPlayingLanes (playing || (roll.isDragging() && resumeAfterDrag));

        if (roll.isDragging())
            return;

        const auto beat = song.lanes.empty() ? 0.0 : song.beatAt (player.seconds());

        if (! playing && ! wasPlaying && juce::exactlyEqual (beat, shownBeat))
            return;

        wasPlaying = playing;
        shownBeat = beat;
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
        recording = false;
        recorder.take (0.0);
        player.setRunOn (false);
        shownBeat = -1.0;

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
    double shownBeat = 0.0;
    Recorder recorder;
    bool recording = false, tabletConnected = false;
    int lastWrap = 0;
    juce::Viewport view;
    juce::TextButton openButton { "Open..." };
    juce::TextButton playButton { "Play" };
    juce::TextButton saveButton { "Save as..." };
    juce::Label status;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::TextButton tabletButton { "Tablet" };
    std::unique_ptr<Remote> remote;
};
