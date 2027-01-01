#include "Synth.h"
#include <algorithm>
#include <cmath>

namespace
{
constexpr auto twoPi = juce::MathConstants<double>::twoPi;

// Repeatable white noise, so the same hit always sounds the same.
double noise (std::int64_t n)
{
    auto x = (std::uint64_t) n * 0x9e3779b97f4a7c15ULL;
    x ^= x >> 31;
    x *= 0xbf58476d1ce4e5b9ULL;
    x ^= x >> 29;
    return (double) (x & 0xffffff) / (double) 0x7fffff - 1.0;
}

// Noise with the low end taken out, for metal sounds.
double hiss (double t)
{
    const auto n = (std::int64_t) (t * 44100.0);
    return (noise (n) - noise (n - 1)) * 0.5;
}

double tone (double hz, double t) { return std::sin (twoPi * hz * t); }
}

double drumSeconds (int pitch)
{
    switch (pitch)
    {
        case 37: case 42: case 44:                          return 0.1;
        case 49: case 51: case 52: case 53: case 55:
        case 57: case 59:                                   return 1.0;
        default:                                            return 0.4;
    }
}

float drumSample (int pitch, float velocity, double t)
{
    const auto length = drumSeconds (pitch);

    if (t < 0.0 || t >= length)
        return 0.0f;

    const auto decay = [t] (double rate) { return std::exp (-rate * t); };
    const auto white = noise ((std::int64_t) (t * 44100.0));
    double wave = 0.0;

    switch (pitch)
    {
        case 35: case 36: // kick: a sine falling in pitch
            wave = std::sin (twoPi * (45.0 * t + 4.0 * (1.0 - decay (25.0)))) * decay (8.0);
            break;
        case 38: case 40: wave = 0.7 * white * decay (18.0) + 0.5 * tone (190.0, t) * decay (25.0); break;
        case 37:          wave = tone (800.0, t) * decay (60.0); break;
        case 39:          wave = white * std::exp (-60.0 * std::fmod (t, 0.012)) * decay (14.0); break;
        case 42: case 44: wave = hiss (t) * decay (60.0); break;
        case 46:          wave = hiss (t) * decay (10.0); break;
        case 54:          wave = hiss (t) * decay (20.0); break;
        case 56:          wave = 0.5 * (tone (560.0, t) + tone (845.0, t)) * decay (12.0); break;
        case 49: case 51: case 52: case 53: case 55: case 57: case 59:
            wave = hiss (t) * decay (4.0);
            break;
        case 41: case 43: case 45: case 47: case 48: case 50: // toms
            wave = tone (80.0 + (pitch - 41) * 14.0, t) * decay (9.0);
            break;
        default:
            wave = tone (juce::MidiMessage::getMidiNoteInHertz (pitch), t) * decay (20.0);
            break;
    }

    // Short fades at both ends stop clicks.
    const auto fade = std::min ({ 1.0, t / 0.001, (length - t) / 0.02 });
    return (float) (0.3 * velocity * fade * wave);
}

float toneSample (int pitch, float velocity, double t, double length)
{
    if (t < 0.0 || t >= length)
        return 0.0f;

    const auto fade = std::min ({ 1.0, t / 0.005, (length - t) / 0.02 });
    const auto level = 0.15 * velocity * fade * std::exp (-1.5 * t);
    return (float) (level * std::sin (twoPi * juce::MidiMessage::getMidiNoteInHertz (pitch) * t));
}

void renderSong (const Song& song, std::int64_t startSample, double sampleRate, float* output, int numSamples)
{
    std::fill (output, output + numSamples, 0.0f);

    const auto blockStart = (double) startSample / sampleRate;
    const auto blockEnd = (double) (startSample + numSamples) / sampleRate;

    for (const auto& note : song.notes)
    {
        const auto drum = note.channel == 10;
        const auto length = drum ? drumSeconds (note.pitch) : note.endSeconds - note.startSeconds;

        if (note.startSeconds + length <= blockStart || note.startSeconds >= blockEnd)
            continue;

        for (int i = 0; i < numSamples; ++i)
        {
            const auto t = (double) (startSample + i) / sampleRate - note.startSeconds;
            output[i] += drum ? drumSample (note.pitch, note.velocity, t)
                              : toneSample (note.pitch, note.velocity, t, length);
        }
    }

    for (int i = 0; i < numSamples; ++i)
        output[i] = juce::jlimit (-1.0f, 1.0f, output[i]);
}
