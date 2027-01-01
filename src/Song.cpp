#include "Song.h"
#include <algorithm>
#include <map>

double Song::beatAt (double seconds) const
{
    for (size_t i = 1; i < timeMap.size(); ++i)
    {
        const auto [s0, b0] = timeMap[i - 1];
        const auto [s1, b1] = timeMap[i];

        if (seconds <= s1 && s1 > s0)
            return b0 + (b1 - b0) * juce::jmax (0.0, seconds - s0) / (s1 - s0);
    }

    return lengthBeats;
}

double Song::secondsAt (double beats) const
{
    for (size_t i = 1; i < timeMap.size(); ++i)
    {
        const auto [s0, b0] = timeMap[i - 1];
        const auto [s1, b1] = timeMap[i];

        if (beats <= b1 && b1 > b0)
            return s0 + (s1 - s0) * juce::jmax (0.0, beats - b0) / (b1 - b0);
    }

    return lengthSeconds;
}

juce::Result loadMidi (juce::InputStream& stream, Song& song)
{
    juce::MidiFile ticks;

    if (! ticks.readFrom (stream))
        return juce::Result::fail ("This is not a readable MIDI file.");

    const auto ticksPerBeat = static_cast<double> (ticks.getTimeFormat());

    if (ticksPerBeat <= 0.0)
        return juce::Result::fail ("MIDI files timed in SMPTE frames are not supported.");

    auto seconds = ticks;
    seconds.convertTimestampTicksToSeconds();

    Song loaded;
    std::vector<std::pair<double, double>> tempos; // (beat, seconds per beat)

    for (int t = 0; t < ticks.getNumTracks(); ++t)
    {
        const auto& inTicks = *ticks.getTrack (t);
        const auto& inSeconds = *seconds.getTrack (t);
        const auto firstLane = loaded.lanes.size();
        std::map<int, int> laneForChannel;
        juce::String name;

        for (int i = 0; i < inTicks.getNumEvents(); ++i)
        {
            const auto* on = inTicks.getEventPointer (i);
            const auto* onSeconds = inSeconds.getEventPointer (i);
            const auto& message = on->message;

            if (message.isTempoMetaEvent())
                tempos.emplace_back (message.getTimeStamp() / ticksPerBeat, message.getTempoSecondsPerQuarterNote());

            if (message.isTrackNameEvent() && name.isEmpty())
                name = message.getTextFromTextMetaEvent().trim();

            if (! message.isNoteOn() || on->noteOffObject == nullptr)
                continue;

            const auto lane = laneForChannel.emplace (message.getChannel(), (int) loaded.lanes.size());

            if (lane.second)
            {
                loaded.lanes.emplace_back();
                loaded.laneSources.emplace_back (t, message.getChannel());
            }

            const Note note { message.getNoteNumber(),
                              message.getChannel(),
                              message.getFloatVelocity(),
                              message.getTimeStamp() / ticksPerBeat,
                              on->noteOffObject->message.getTimeStamp() / ticksPerBeat,
                              onSeconds->message.getTimeStamp(),
                              onSeconds->noteOffObject->message.getTimeStamp(),
                              lane.first->second };

            loaded.notes.push_back (note);
            loaded.lengthBeats = juce::jmax (loaded.lengthBeats, note.endBeat);
            loaded.lengthSeconds = juce::jmax (loaded.lengthSeconds, note.endSeconds);
        }

        // Named after the track; the channel tells apart lanes sharing one.
        for (const auto& [channel, lane] : laneForChannel)
        {
            auto& label = loaded.lanes[(size_t) lane];
            label = name.isNotEmpty() ? name : "Track " + juce::String ((int) firstLane + 1);

            if (laneForChannel.size() > 1)
                label << " ch " << channel;
        }
    }

    if (loaded.notes.empty())
        return juce::Result::fail ("This MIDI file has no notes.");

    juce::MidiMessageSequence signatures;
    ticks.findAllTimeSigEvents (signatures);

    if (signatures.getNumEvents() > 0)
    {
        int numerator = 4, denominator = 4;
        signatures.getEventPointer (0)->message.getTimeSignatureInfo (numerator, denominator);

        if (numerator > 0 && denominator > 0)
            loaded.beatsPerBar = numerator * 4.0 / denominator;
    }

    // A point at each tempo change, and one far off so that times carry on
    // past the last note as it is edited. MIDI starts at 120 bpm.
    std::stable_sort (tempos.begin(), tempos.end(),
                      [] (const auto& a, const auto& b) { return a.first < b.first; });
    tempos.emplace_back (1.0e6, 0.5);
    loaded.timeMap.emplace_back (0.0, 0.0);
    double seconds0 = 0.0, beat0 = 0.0, secondsPerBeat = 0.5;

    for (const auto& [beat, next] : tempos)
    {
        seconds0 += (beat - beat0) * secondsPerBeat;
        beat0 = beat;
        secondsPerBeat = next;
        loaded.timeMap.emplace_back (seconds0, beat0);
    }

    loaded.source = std::move (ticks);
    song = std::move (loaded);
    return juce::Result::ok();
}

juce::Result saveMidi (const Song& song, juce::OutputStream& stream)
{
    const auto ticksPerBeat = static_cast<double> (song.source.getTimeFormat());
    juce::MidiFile file;
    file.setTicksPerQuarterNote (song.source.getTimeFormat());

    for (int t = 0; t < song.source.getNumTracks(); ++t)
    {
        const auto& original = *song.source.getTrack (t);
        juce::MidiMessageSequence track;

        for (int i = 0; i < original.getNumEvents(); ++i)
        {
            const auto& message = original.getEventPointer (i)->message;

            if (! message.isNoteOnOrOff() && ! message.isEndOfTrackMetaEvent())
                track.addEvent (message);
        }

        // Every note-off goes in before any note-on, so that a note ending
        // where the next begins stays in that order.
        for (const auto ending : { true, false })
        {
            for (const auto& note : song.notes)
            {
                const auto [sourceTrack, channel] = song.laneSources[(size_t) note.lane];

                if (sourceTrack != t)
                    continue;

                const auto start = std::round (note.startBeat * ticksPerBeat);
                const auto end = juce::jmax (start + 1.0, std::round (note.endBeat * ticksPerBeat));

                if (ending)
                    track.addEvent (juce::MidiMessage::noteOff (channel, note.pitch), end);
                else
                    track.addEvent (juce::MidiMessage::noteOn (channel, note.pitch, note.velocity), start);
            }
        }

        track.updateMatchedPairs();
        file.addTrack (track);
    }

    return file.writeTo (stream) ? juce::Result::ok() : juce::Result::fail ("Could not write the file.");
}
