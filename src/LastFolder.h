#pragma once

#include <juce_data_structures/juce_data_structures.h>

// Where the Open dialog starts: the folder of the last file chosen, or the
// home folder if there is none or it has gone.
inline juce::File lastFolder (const juce::PropertiesFile& settings)
{
    const auto path = settings.getValue ("lastFolder");

    if (juce::File::isAbsolutePath (path) && juce::File (path).isDirectory())
        return juce::File (path);

    return juce::File::getSpecialLocation (juce::File::userHomeDirectory);
}

inline void rememberFolder (juce::PropertiesFile& settings, const juce::File& chosenFile)
{
    settings.setValue ("lastFolder", chosenFile.getParentDirectory().getFullPathName());
    settings.saveIfNeeded();
}
