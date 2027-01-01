#include "Edit.h"
#include "LastFolder.h"
#include "Loop.h"
#include "Player.h"
#include "Record.h"
#include "Remote.h"
#include "Slide.h"
#include "Synth.h"
#include "Notation.h"
#include "Tab.h"
#include "Views.h"
#include "Zoom.h"
#include <cmath>
#include <iostream>
#include <vector>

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

    CHECK (near (song.secondsAt (0.5), 0.25));
    CHECK (near (song.secondsAt (1.5), 1.0)); // in the slower part

    juce::MemoryInputStream rubbish ("not midi", 8, false);
    CHECK (loadMidi (rubbish, song).failed());
    CHECK (song.notes.size() == 2);
}

// The same pitch on two tracks, and two channels sharing one track.
static void testLanes()
{
    juce::MidiMessageSequence first, second;
    first.addEvent (juce::MidiMessage::textMetaEvent (3, "Guitar"), 0);
    first.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 0);
    first.addEvent (juce::MidiMessage::noteOff (1, 60), 480);

    for (int channel : { 2, 3 })
    {
        second.addEvent (juce::MidiMessage::noteOn (channel, 60, 0.8f), 0);
        second.addEvent (juce::MidiMessage::noteOff (channel, 60), 480);
    }

    juce::MidiFile file;
    file.setTicksPerQuarterNote (480);
    file.addTrack (first);
    file.addTrack (second);

    juce::MemoryOutputStream out;
    file.writeTo (out);
    juce::MemoryInputStream in (out.getData(), out.getDataSize(), false);
    Song song;

    CHECK (loadMidi (in, song).wasOk());
    CHECK (song.lanes.size() == 3);
    CHECK (song.notes.size() == 3);

    if (song.lanes.size() != 3 || song.notes.size() != 3)
        return;

    CHECK (song.lanes[0] == "Guitar");
    CHECK (song.lanes[1] == "Track 2 ch 2");
    CHECK (song.lanes[2] == "Track 2 ch 3");
    CHECK (song.notes[0].lane == 0);
    CHECK (song.notes[2].lane == 2);
}

// Saving keeps what was not edited, and back-to-back notes stay whole.
static void testSaveMidi()
{
    juce::MidiMessageSequence track;
    track.addEvent (juce::MidiMessage::tempoMetaEvent (600000), 0);
    track.addEvent (juce::MidiMessage::programChange (1, 33), 0);
    track.addEvent (juce::MidiMessage::controllerEvent (1, 7, 90), 240);
    track.addEvent (juce::MidiMessage::noteOn (1, 40, 0.5f), 0);
    track.addEvent (juce::MidiMessage::noteOff (1, 40), 480);
    track.addEvent (juce::MidiMessage::noteOn (1, 40, 0.5f), 480);
    track.addEvent (juce::MidiMessage::noteOff (1, 40), 960);

    juce::MidiFile file;
    file.setTicksPerQuarterNote (480);
    file.addTrack (track);

    juce::MemoryOutputStream first;
    file.writeTo (first);
    juce::MemoryInputStream in (first.getData(), first.getDataSize(), false);
    Song song;
    CHECK (loadMidi (in, song).wasOk());

    juce::MemoryOutputStream saved;
    CHECK (saveMidi (song, saved).wasOk());
    juce::MemoryInputStream again (saved.getData(), saved.getDataSize(), false);
    Song reloaded;
    CHECK (loadMidi (again, reloaded).wasOk());
    CHECK (reloaded.notes.size() == 2);

    for (const auto& note : reloaded.notes)
        CHECK (note.pitch == 40 && near (note.endBeat - note.startBeat, 1.0));

    int kept = 0;

    for (int i = 0; i < reloaded.source.getTrack (0)->getNumEvents(); ++i)
    {
        const auto& message = reloaded.source.getTrack (0)->getEventPointer (i)->message;
        kept += message.isTempoMetaEvent() || message.isProgramChange() || message.isController() ? 1 : 0;
    }

    CHECK (kept == 3);
}

static void testInfoSegments()
{
    juce::MidiMessageSequence first, second;
    first.addEvent (juce::MidiMessage::keySignatureMetaEvent (1, false), 0);
    first.addEvent (juce::MidiMessage::tempoMetaEvent (625000), 0);
    first.addEvent (juce::MidiMessage::tempoMetaEvent (500000), 3840);
    second.addEvent (juce::MidiMessage::keySignatureMetaEvent (0, true), 1920);
    second.addEvent (juce::MidiMessage::tempoMetaEvent (625000), 960); // no change
    second.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 0);
    second.addEvent (juce::MidiMessage::noteOff (1, 60), 480);

    juce::MidiFile file;
    file.setTicksPerQuarterNote (480);
    file.addTrack (first);
    file.addTrack (second);
    juce::MemoryOutputStream out;
    file.writeTo (out);
    juce::MemoryInputStream in (out.getData(), out.getDataSize(), false);
    Song song;
    CHECK (infoSegments (song).empty());
    CHECK (loadMidi (in, song).wasOk());

    const auto segments = infoSegments (song);
    CHECK (segments.size() == 3);

    if (segments.size() != 3)
        return;

    CHECK (segments[0].text == "Key: G major     96 BPM     4/4");
    CHECK (near (segments[1].beat, 4.0) && segments[1].text.startsWith ("Key: A minor     96 BPM"));
    CHECK (near (segments[2].beat, 8.0) && segments[2].text.contains ("120 BPM"));

    // Without any key in the file, none is guessed.
    const auto data = exampleMidi();
    juce::MemoryInputStream plain (data, false);
    CHECK (loadMidi (plain, song).wasOk());
    CHECK (infoSegments (song)[0].text == "Key: not set     120 BPM     3/4");
}

static void testEditing()
{
    const auto data = exampleMidi();
    juce::MemoryInputStream in (data, false);
    Song song;
    CHECK (loadMidi (in, song).wasOk());
    History history;

    // Past the old end, times follow the last tempo (60 bpm).
    auto before = song.notes;
    const auto added = addNote (song, 0, 67, 4.0, 1.0);
    CHECK (added.has_value() && song.notes.size() == 3);

    if (! added.has_value())
        return;

    history.changed (before);
    CHECK (near (song.notes[*added].startSeconds, 3.5));
    CHECK (near (song.lengthBeats, 5.0) && near (song.lengthSeconds, 4.5));
    CHECK (history.unsaved());

    CHECK (! addNote (song, 0, 67, 4.5, 1.0)); // overlaps the same pitch
    CHECK (addNote (song, 0, 69, 4.5, 1.0).has_value());
    removeNote (song, 3);

    before = song.notes;
    const auto moved = changeNote (song, *added, 72, 0.0, 0.5);
    CHECK (moved.has_value() && song.notes[*moved].pitch == 72);
    history.changed (before);

    history.markSaved();
    CHECK (history.undo (song) && history.unsaved());
    CHECK (song.notes.back().pitch == 67);
    CHECK (history.redo (song) && ! history.unsaved());
    CHECK (history.undo (song) && history.undo (song));
    CHECK (song.notes.size() == 2 && near (song.lengthBeats, 2.0));
    CHECK (! history.undo (song));
    CHECK (near (snapped (1.13), 1.25) && near (snapped (1.1), 1.0));
}

static void testRecording()
{
    const auto data = exampleMidi();
    juce::MemoryInputStream in (data, false);
    Song song;
    CHECK (loadMidi (in, song).wasOk());

    Recorder recorder;
    recorder.noteOn (0, 72, 0.8f, 0.0);
    recorder.noteOff (0, 72, 0.5);
    recorder.noteOn (0, 60, 0.8f, 0.5); // inside the existing C
    recorder.noteOn (0, 74, 0.8f, 3.0); // still held at the end

    const auto drums = addLane (song, "Drums", 10);
    recorder.noteOn (drums, 36, 0.8f, 1.0);
    recorder.noteOff (drums, 36, 1.0);

    const auto take = recorder.take (2.0);
    CHECK (take.size() == 4);
    CHECK (mergeTake (song, take) == 3);
    CHECK (song.notes.size() == 5);
    CHECK (recorder.take (9.0).empty());

    for (const auto& note : song.notes)
    {
        CHECK (note.endBeat >= note.startBeat + minNoteBeats);
        CHECK (note.lane != drums || (note.channel == 10 && near (note.endBeat, 1.25)));
    }

    // The new track survives saving.
    juce::MemoryOutputStream saved;
    CHECK (saveMidi (song, saved).wasOk());
    juce::MemoryInputStream again (saved.getData(), saved.getDataSize(), false);
    Song reloaded;
    CHECK (loadMidi (again, reloaded).wasOk());
    CHECK (reloaded.lanes.size() == 2 && reloaded.lanes.back() == "Drums");
    CHECK (reloaded.notes.size() == 5);
}

static void testHttp()
{
    std::string buffer = "POST /api/command HTTP/1.1\r\nContent-Length: 4\r\nX-Pad-Code: 1\r\n\r\npl";
    HttpRequest request;
    CHECK (parseHttp (buffer, request) == HttpParse::incomplete);
    buffer += "ayGET / HTTP/1.1\r\n\r\n";
    CHECK (parseHttp (buffer, request) == HttpParse::ok);
    CHECK (request.method == "POST" && request.body == "play" && request.headers["x-pad-code"] == "1");
    CHECK (parseHttp (buffer, request) == HttpParse::ok && request.path == "/" && buffer.empty());

    for (const auto* bad : { "nonsense\r\n\r\n", "POST / HTTP/1.1\r\nContent-Length: 999999\r\n\r\n",
                             "POST / HTTP/1.1\r\nContent-Length: -1\r\n\r\n" })
    {
        buffer = bad;
        CHECK (parseHttp (buffer, request) == HttpParse::bad);
    }
}

static void testRemote()
{
    CHECK (Remote::newCode().length() == 6 && Remote::newCode().containsOnly ("0123456789"));

    Remote remote ("<page>", "123456");
    juce::StringArray commands;
    remote.onCommands = [&commands] (const juce::StringArray& lines) { commands.addArray (lines); };
    remote.setState ("{\"a\":1}");

    const auto ask = [&remote] (const char* method, const char* path, const char* code, const char* body = "")
    {
        HttpRequest request { method, path, body, {} };

        if (*code != 0)
            request.headers["x-pad-code"] = code;

        return juce::String (remote.respond (request));
    };

    CHECK (ask ("GET", "/", "").endsWith ("<page>"));
    CHECK (ask ("GET", "/api/state", "").contains ("401"));
    CHECK (ask ("POST", "/api/command", "000000", "open").contains ("401"));
    CHECK (commands.isEmpty() && ! remote.seenWithin (1000));
    CHECK (ask ("GET", "/api/state", "123456").endsWith ("{\"a\":1}"));
    CHECK (ask ("POST", "/api/command", "123456", "play\nstop").contains ("200"));
    CHECK (commands.size() == 2 && commands[1] == "stop" && remote.seenWithin (1000));

    // A paired tablet's polling must not reset the count of wrong guesses.
    for (int i = 0; i < 10; ++i)
    {
        ask ("GET", "/api/state", "123456");
        ask ("GET", "/api/state", "000000");
    }

    CHECK (ask ("GET", "/api/state", "123456").contains ("403"));

    // Over a real socket.
    Remote served ("<page>", "123456");
    CHECK (served.start (0));
    juce::StreamingSocket client;
    CHECK (client.connect ("127.0.0.1", served.port(), 1000));
    const juce::String get ("GET / HTTP/1.1\r\n\r\n");
    client.write (get.toRawUTF8(), (int) get.getNumBytesAsUTF8());
    char reply[512] {};
    CHECK (client.waitUntilReady (true, 2000) == 1);
    CHECK (client.read (reply, (int) sizeof (reply) - 1, false) > 0);
    CHECK (juce::String (reply).endsWith ("<page>"));
    served.stop();
}

static void testStepping()
{
    CHECK (near (steppedBeat (0.0, 1.0, 1), 1.0));
    CHECK (near (steppedBeat (2.5, 1.0, 1), 3.0));
    CHECK (near (steppedBeat (2.5, 1.0, -1), 2.0));
    CHECK (near (steppedBeat (2.0, 1.0, -1), 1.0));
    CHECK (near (steppedBeat (5.0, 4.0, -3), 0.0));
}

static void testRenderSong()
{
    Song song;
    song.notes.push_back ({ 69, 1, 1.0f, 1.0, 2.0, 0.5, 1.0, 0 });

    const auto peak = [&song] (std::int64_t start)
    {
        std::vector<float> block (1000, 1.0f);
        renderSong (song, start, 10000.0, block.data(), (int) block.size());
        float result = 0.0f;
        for (auto sample : block)
            result = juce::jmax (result, std::abs (sample));
        return result;
    };

    CHECK (peak (0) <= 0.0f);       // before the note
    CHECK (peak (6000) > 0.01f);    // during it
    CHECK (peak (10000) <= 0.0f);   // after it

    song.notes[0].channel = 10; // drums ring for their own time
    song.notes[0].pitch = 38;
    CHECK (peak (0) <= 0.0f);
    CHECK (peak (5000) > 0.01f);
    CHECK (peak (10000) <= 0.0f);

    for (int pitch = 35; pitch <= 59; ++pitch)
    {
        float loudest = 0.0f;

        for (int i = 0; i < 400; ++i)
            loudest = juce::jmax (loudest, std::abs (drumSample (pitch, 1.0f, i / 10000.0)));

        CHECK (loudest > 0.01f && loudest <= 0.31f);
        CHECK (near (drumSample (pitch, 1.0f, drumSeconds (pitch)), 0.0));
    }
}

static void testArrangeTab()
{
    const auto note = [] (int pitch, double start)
    {
        return Note { pitch, 1, 1.0f, start, start + 1.0, start, start + 1.0, 0 };
    };

    // An open C chord, listed high to low, then a note below the guitar.
    const std::vector<Note> chord { note (64, 0.0), note (60, 0.0), note (55, 0.0), note (52, 0.0), note (48, 0.0), note (30, 1.0) };
    const auto tab = arrangeTab (chord, guitarTuning);

    const int strings[] { 0, 1, 2, 3, 4 }, frets[] { 0, 1, 0, 2, 3 };

    for (size_t i = 0; i < 5; ++i)
        CHECK (tab[i].string == strings[i] && tab[i].fret == frets[i]);

    CHECK (tab[5].string == -1);
    CHECK (arrangeTab (chord, bassTuning)[5].string == 3);
}

static void testNotation()
{
    CHECK (spellPitch (60).step == 28 && ! spellPitch (60).sharp); // middle C
    CHECK (spellPitch (61).step == 28 && spellPitch (61).sharp);
    CHECK (spellPitch (43).step == 18);                            // bottom bass line
    CHECK (noteValue (0.9).filled && noteValue (0.9).flags == 0);  // quarter
    CHECK (noteValue (0.5).flags == 1);
    CHECK (! noteValue (1.9).filled && noteValue (1.9).stem);      // half
    CHECK (! noteValue (4.0).stem);
}

static void testDefaultViews()
{
    CHECK (defaultViews ("Grand Piano", false).staff);
    CHECK (defaultViews ("Chorus", false).staff);
    CHECK (defaultViews ("Lead Vocal", false).staff);
    CHECK (defaultViews ("Rhythm", false).guitarTab);
    CHECK (defaultViews ("Lead Guitar", false).guitarTab);
    CHECK (defaultViews ("Bass 1", false).bassTab);
    CHECK (defaultViews ("Synth Bass", false).roll);
    CHECK (defaultViews ("Warm Pad", false).roll);
    CHECK (defaultViews ("Bassoon", false).roll);
    CHECK (defaultViews ("Lead", true).roll); // drums stay on the roll
}

static void testLastFolder()
{
    const auto temp = juce::File::getSpecialLocation (juce::File::tempDirectory);
    const juce::TemporaryFile file (".settings");
    const auto home = juce::File::getSpecialLocation (juce::File::userHomeDirectory);

    juce::PropertiesFile::Options options;
    options.millisecondsBeforeSaving = 0;

    {
        juce::PropertiesFile settings (file.getFile(), options);
        CHECK (lastFolder (settings) == home);
        rememberFolder (settings, temp.getChildFile ("song.mid"));
    }

    juce::PropertiesFile settings (file.getFile(), options); // as after a restart
    CHECK (lastFolder (settings) == temp);

    rememberFolder (settings, temp.getChildFile ("gone/song.mid"));
    CHECK (lastFolder (settings) == home);
}

static void testSeek()
{
    Song song;
    song.lengthSeconds = 2.0;
    Player player (song);

    player.seek (1.0);
    player.play(); // carries on from where the line was dragged
    CHECK (near (player.seconds(), 1.0));

    player.stop();
    CHECK (near (player.seconds(), 0.0));

    player.seek (5.0);
    player.play(); // past the end starts over
    CHECK (near (player.seconds(), 0.0));
}

static void testLoop()
{
    CHECK (barAt (7.9, 4.0) == 1 && barAt (8.0, 4.0) == 2 && barAt (-1.0, 4.0) == 0);
    const auto bars = barsBetween (13.0, 2.0, 4.0);
    CHECK (bars.first == 0 && bars.last == 3);

    Song song;
    song.lengthSeconds = 1.0;
    Player player (song);
    std::vector<float> left (1000);
    float* outputs[] { left.data() };
    const auto run = [&] { player.audioDeviceIOCallbackWithContext (nullptr, 0, outputs, 1, 1000, {}); };

    // At 44100 Hz a 0.1 s loop is 4410 samples.
    player.setLoop (0.1, 0.2);
    player.seek (0.1);
    player.play();

    for (int block = 0; block < 10; ++block)
        run();

    CHECK (player.loopCount() == 2);
    CHECK (player.isPlaying() && player.seconds() >= 0.1 && player.seconds() < 0.2);

    player.clearLoop();

    for (int block = 0; block < 50; ++block)
        run();

    CHECK (! player.isPlaying()); // runs to the end of the song again
}

static void testLiveNotes()
{
    Song song;
    Player player (song);
    std::vector<float> left (4410), right (4410);
    float* outputs[] { left.data(), right.data() };
    const auto peak = [&]
    {
        player.audioDeviceIOCallbackWithContext (nullptr, 0, outputs, 2, 4410, {});
        CHECK (left == right);
        float result = 0.0f;
        for (auto sample : left)
            result = juce::jmax (result, std::abs (sample));
        return result;
    };

    CHECK (peak() <= 0.0f);
    player.live.noteOn (60, false, 0.8f);
    CHECK (peak() > 0.01f); // heard while the song is stopped
    CHECK (peak() > 0.01f); // and held
    player.live.noteOff (60, false);
    peak();                 // fades out
    CHECK (peak() <= 0.0f);

    player.live.noteOn (36, true, 0.8f);
    CHECK (peak() > 0.01f);
    for (int block = 0; block < 5; ++block)
        peak();
    CHECK (peak() <= 0.0f); // a drum ends by itself
}

static void testZoom()
{
    CHECK (near (zoomedScale (48.0, 1.0), 96.0));
    CHECK (near (zoomedScale (48.0, -10.0), minPixelsPerBeat));
    CHECK (near (zoomedScale (48.0, 10.0), maxPixelsPerBeat));

    // Beat 10 sits under a cursor at x = 300 before and after zooming.
    const double left = 100.0, cursor = 300.0, scroll = left + 10.0 * 48.0 - cursor;
    const auto zoomed = zoomedScroll (scroll, cursor, left, 48.0, 96.0);
    CHECK (near (left + 10.0 * 96.0 - zoomed, cursor));

    CHECK (near (zoomedScroll (0.0, 300.0, left, 48.0, 24.0), 0.0)); // cannot scroll before the start
}

static void testFittedScale()
{
    const auto height = [] (float scale) { return juce::roundToInt (300.0f * scale); };
    CHECK (near (fittedScale (height, 300), 1.0) || std::abs (fittedScale (height, 300) - 1.0f) < 0.01f);
    CHECK (height (fittedScale (height, 150)) <= 150 && height (fittedScale (height, 150)) >= 149);
    CHECK (near (fittedScale (height, 10000), 2.5)); // no taller than the zoom limit
    CHECK (near (fittedScale (height, 0), 0.1));
}

static void testHasNotesBetween()
{
    const std::vector<Note> notes { { 60, 1, 1.0f, 4.0, 8.0, 2.0, 4.0, 0 } };

    CHECK (! hasNotesBetween (notes, 0.0, 4.0)); // starts as the window ends
    CHECK (hasNotesBetween (notes, 0.0, 4.5));
    CHECK (hasNotesBetween (notes, 5.0, 6.0));   // held across the window
    CHECK (! hasNotesBetween (notes, 8.0, 12.0));
}

static void testSlide()
{
    float open = 1.0f;

    for (int tick = 0; tick < 13; ++tick)
        open = slideStep (open, true);

    CHECK (near (open, 0.0));
    CHECK (near (slideStep (open, false), 1.0 / 12.0));
    CHECK (near (slideStep (1.0f, false), 1.0));
    CHECK (near (slideEase (0.0f), 0.0));
    CHECK (near (slideEase (0.5f), 0.5));
    CHECK (near (slideEase (1.0f), 1.0));
}

static void testTrackZoom()
{
    CHECK (near (zoomedTrack (1.0f, 1.0f), 2.0));
    CHECK (near (zoomedTrack (1.0f, -10.0f), minTrackZoom));
    CHECK (near (zoomedTrack (1.0f, 10.0f), maxTrackZoom));
    CHECK (near (zoomedTrack (1.2f, -1.0f), 1.0)); // stops at the default
    CHECK (near (zoomedTrack (0.9f, 1.0f), 1.0));
    CHECK (near (zoomedTrack (1.0f, -0.5f), std::pow (2.0, -0.5))); // and leaves it
}

int main()
{
    testHasNotesBetween();
    testZoom();
    testFittedScale();
    testTrackZoom();
    testSeek();
    testLoop();
    testLiveNotes();
    const juce::ScopedJuceInitialiser_GUI juce; // settings need JUCE running
    testLastFolder();
    testNotation();
    testDefaultViews();
    testArrangeTab();
    testSlide();
    testLoadMidi();
    testLanes();
    testSaveMidi();
    testEditing();
    testRecording();
    testHttp();
    testRemote();
    testStepping();
    testInfoSegments();
    testRenderSong();
    return failures == 0 ? 0 : 1;
}
