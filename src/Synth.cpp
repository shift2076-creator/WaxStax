#include "Synth.h"
#include <algorithm>
#include <cmath>

void renderSong (const Song& song, std::int64_t startSample, double sampleRate, float* output, int numSamples)
{
    std::fill (output, output + numSamples, 0.0f);

    const auto blockStart = (double) startSample / sampleRate;
    const auto blockEnd = (double) (startSample + numSamples) / sampleRate;

    for (const auto& note : song.notes)
    {
        if (note.channel == 10 || note.endSeconds <= blockStart || note.startSeconds >= blockEnd)
            continue;

        const auto frequency = juce::MidiMessage::getMidiNoteInHertz (note.pitch);
        const auto length = note.endSeconds - note.startSeconds;

        for (int i = 0; i < numSamples; ++i)
        {
            const auto t = (double) (startSample + i) / sampleRate - note.startSeconds;

            if (t < 0.0 || t >= length)
                continue;

            // Short fades at both ends stop clicks.
            const auto fade = std::min ({ 1.0, t / 0.005, (length - t) / 0.02 });
            const auto level = 0.15 * note.velocity * fade * std::exp (-1.5 * t);
            output[i] += (float) (level * std::sin (juce::MathConstants<double>::twoPi * frequency * t));
        }
    }

    for (int i = 0; i < numSamples; ++i)
        output[i] = juce::jlimit (-1.0f, 1.0f, output[i]);
}
