#pragma once

#include "Synth.h"
#include <array>
#include <atomic>

// Notes played by hand, mixed in as they arrive. noteOn, noteOff and allOff
// are for one thread; render is for the audio thread.
class Live
{
public:
    void noteOn (int pitch, bool drum, float velocity) { push ({ Kind::on, pitch, drum, velocity }); }
    void noteOff (int pitch, bool drum) { push ({ Kind::off, pitch, drum, 0.0f }); }
    void allOff() { push ({ Kind::allOff, 0, false, 0.0f }); }

    // Adds to what is already in `output`.
    void render (float* output, int numSamples, double sampleRate)
    {
        const auto scope = fifo.read (fifo.getNumReady());
        scope.forEach ([this] (int i) { apply (events[(size_t) i]); });

        for (auto& voice : voices)
        {
            if (! voice.active)
                continue;

            for (int i = 0; i < numSamples && voice.active; ++i)
            {
                const auto t = (double) voice.age / sampleRate;

                if (voice.drum)
                {
                    output[i] += drumSample (voice.pitch, voice.velocity, t);
                    voice.active = t < drumSeconds (voice.pitch);
                }
                else
                {
                    // Held notes sound until let go, then fade out quickly.
                    const auto release = voice.released < 0 ? 1.0
                                         : 1.0 - (double) (voice.age - voice.released) / (0.05 * sampleRate);
                    output[i] += (float) juce::jmax (0.0, release) * toneSample (voice.pitch, voice.velocity, t, 60.0);
                    voice.active = release > 0.0 && t < 60.0;
                }

                ++voice.age;
            }
        }

        for (int i = 0; i < numSamples; ++i)
            output[i] = juce::jlimit (-1.0f, 1.0f, output[i]);
    }

private:
    enum class Kind { on, off, allOff };

    struct Event
    {
        Kind kind = Kind::allOff;
        int pitch = 0;
        bool drum = false;
        float velocity = 0.0f;
    };

    struct Voice
    {
        bool active = false, drum = false;
        int pitch = 0;
        float velocity = 0.0f;
        std::int64_t age = 0, released = -1;
    };

    void push (Event event)
    {
        const auto scope = fifo.write (1);
        scope.forEach ([&] (int i) { events[(size_t) i] = event; });
    }

    void apply (const Event& event)
    {
        if (event.kind == Kind::on)
        {
            // A free voice, or else the one that has sounded longest.
            auto* chosen = &voices[0];

            for (auto& voice : voices)
                if (chosen->active && (! voice.active || voice.age > chosen->age))
                    chosen = &voice;

            *chosen = { true, event.drum, event.pitch, event.velocity, 0, -1 };
            return;
        }

        for (auto& voice : voices)
        {
            const auto matches = event.kind == Kind::allOff || (voice.pitch == event.pitch && voice.drum == event.drum);

            if (voice.active && ! voice.drum && voice.released < 0 && matches)
                voice.released = voice.age;
        }
    }

    juce::AbstractFifo fifo { 256 };
    std::array<Event, 256> events;
    std::array<Voice, 32> voices;
};
