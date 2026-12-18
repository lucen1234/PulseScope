#pragma once

#include <juce_graphics/juce_graphics.h>
#include "BinaryData.h"

namespace pulsescope::ui
{
enum class Weight
{
    Regular,
    Medium,
    Bold
};

inline juce::Typeface::Ptr typefaceFor (Weight weight)
{
    static juce::Typeface::Ptr regular = juce::Typeface::createSystemTypefaceFor (BinaryData::ChakraPetchRegular_ttf,
                                                                                  BinaryData::ChakraPetchRegular_ttfSize);
    static juce::Typeface::Ptr medium = juce::Typeface::createSystemTypefaceFor (BinaryData::ChakraPetchMedium_ttf,
                                                                                 BinaryData::ChakraPetchMedium_ttfSize);
    static juce::Typeface::Ptr bold = juce::Typeface::createSystemTypefaceFor (BinaryData::ChakraPetchBold_ttf,
                                                                               BinaryData::ChakraPetchBold_ttfSize);

    switch (weight)
    {
        case Weight::Medium: return medium;
        case Weight::Bold:   return bold;
        case Weight::Regular:
        default:             return regular;
    }
}

inline juce::Font font (float height, Weight weight = Weight::Regular, float kerning = 0.0f)
{
    return juce::Font (juce::FontOptions (typefaceFor (weight)).withHeight (height)).withExtraKerningFactor (kerning);
}
}
