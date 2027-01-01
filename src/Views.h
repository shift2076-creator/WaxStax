#pragma once

#include <juce_core/juce_core.h>

struct Views
{
    bool roll = false, staff = false, guitarTab = false, bassTab = false;
};

// What a track shows when first opened, going by its name.
Views defaultViews (const juce::String& trackName, bool isDrums);
