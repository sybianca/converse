// SPDX-License-Identifier: AGPL-3.0-only
#include "Design.h"
#include "ConverseFonts.h"

namespace converse::ui
{
juce::Font font (float px, bool bold)
{
    static const auto regular = juce::Typeface::createSystemTypefaceFor (
        Fonts::IBMPlexSansRegular_ttf, Fonts::IBMPlexSansRegular_ttfSize);
    static const auto semi = juce::Typeface::createSystemTypefaceFor (
        Fonts::IBMPlexSansSemiBold_ttf, Fonts::IBMPlexSansSemiBold_ttfSize);
    return juce::Font (juce::FontOptions().withTypeface (bold ? semi : regular)
                      .withPointHeight (std::max (minimumFont, px)));
}

void text (juce::Graphics& g, juce::String label, float x, float y, float w, float h,
           float px, juce::Colour ink, bool bold, juce::Justification align)
{
    g.setColour (ink);
    g.setFont (font (px, bold));
    g.drawFittedText (label, juce::Rectangle<float> (x, y, w, h).toNearestInt(), align, 1, 0.69f);
}
}
