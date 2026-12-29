// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

namespace converse
{
inline std::unique_ptr<juce::XmlElement> readState (const void* data, int bytes)
{
    auto xml = juce::AudioProcessor::getXmlFromBinary (data, bytes);
    if (! xml || ! xml->hasTagName ("Converse") || xml->getIntAttribute ("stateVersion", 1) > 1)
        return {};
    return xml;
}
}
