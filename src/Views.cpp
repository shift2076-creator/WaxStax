#include "Views.h"

Views defaultViews (const juce::String& trackName, bool isDrums)
{
    const auto name = trackName.toLowerCase();
    const auto words = juce::StringArray::fromTokens (name, " _-.,()[]/#0123456789", "");

    const auto word = [&words] (std::initializer_list<const char*> options)
    {
        for (const auto* option : options)
            if (words.contains (option))
                return true;

        return false;
    };

    const Views roll { true, false, false, false }, staff { false, true, false, false };
    const Views guitar { false, false, true, false }, bass { false, false, false, true };

    // Order matters: "Synth Bass" is a synth and "Lead Vocal" is a voice.
    if (isDrums || name.contains ("synth") || word ({ "pad", "pads" }))
        return roll;

    if (name.contains ("chor") || name.contains ("choir") || name.contains ("vocal")
        || word ({ "vox", "voice", "voices", "soprano", "alto", "tenor" }))
        return staff;

    if (name.contains ("piano"))
        return staff;

    if (word ({ "bass" }))
        return bass;

    if (name.contains ("guitar") || word ({ "gtr", "lead", "rhythm" }))
        return guitar;

    return roll;
}
