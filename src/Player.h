#pragma once

#include <juce_audio_devices/juce_audio_devices.h>
#include <atomic>
#include <cmath>
#include "Synth.h"

// Plays a Song on an audio device. Only change the song while this is not
// registered with a device.
class Player final : public juce::AudioIODeviceCallback
{
public:
    explicit Player (const Song& songToPlay) : song (songToPlay) {}

    // Carries on from the current position, or starts over from the end.
    void play()
    {
        if (seconds() >= song.lengthSeconds && ! looping)
            position = 0;

        playing = true;
    }

    void pause() { playing = false; }

    // While on, playback goes back to `from` on reaching `to`.
    void setLoop (double fromSeconds, double toSeconds)
    {
        const auto rate = sampleRate.load();
        looping = false;
        loopStart = (std::int64_t) (fromSeconds * rate);
        loopEnd = (std::int64_t) (toSeconds * rate);
        looping = loopEnd > loopStart;
    }

    void clearLoop() { looping = false; }

    // How many times playback has gone back round the loop.
    int loopCount() const { return wraps; }

    void seek (double toSeconds)
    {
        position = (std::int64_t) (juce::jmax (0.0, toSeconds) * sampleRate.load());
    }

    void stop()
    {
        playing = false;
        position = 0;
    }

    bool isPlaying() const { return playing; }
    double seconds() const { return (double) position.load() / sampleRate.load(); }

    void audioDeviceAboutToStart (juce::AudioIODevice* device) override { sampleRate = device->getCurrentSampleRate(); }
    void audioDeviceStopped() override {}

    void audioDeviceIOCallbackWithContext (const float* const*, int, float* const* outputs, int numOutputs,
                                           int numSamples, const juce::AudioIODeviceCallbackContext&) override
    {
        for (int channel = 0; channel < numOutputs; ++channel)
            juce::FloatVectorOperations::clear (outputs[channel], numSamples);

        if (! playing || numOutputs == 0)
            return;

        auto at = position.load();

        // Split the block where the loop turns round.
        for (int done = 0; done < numSamples;)
        {
            const auto inLoop = looping && at < loopEnd;
            const auto count = inLoop ? (int) juce::jmin ((std::int64_t) (numSamples - done), loopEnd - at)
                                      : numSamples - done;
            renderSong (song, at, sampleRate, outputs[0] + done, count);
            at += count;
            done += count;

            if (inLoop && at >= loopEnd)
            {
                at = loopStart;
                ++wraps;
            }
        }

        for (int channel = 1; channel < numOutputs; ++channel)
            juce::FloatVectorOperations::copy (outputs[channel], outputs[0], numSamples);

        position = at;

        // A loop may reach past the last note, so it keeps going.
        if (! looping && seconds() >= song.lengthSeconds)
            playing = false;
    }

private:
    const Song& song;
    std::atomic<bool> playing { false }, looping { false };
    std::atomic<std::int64_t> loopStart { 0 }, loopEnd { 0 };
    std::atomic<int> wraps { 0 };
    std::atomic<std::int64_t> position { 0 };
    std::atomic<double> sampleRate { 44100.0 };
};
