// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "../engine/ParamTable.h"
#include <sstream>
#include <locale>
#include <cmath>

namespace converse
{
using Values = std::array<float, params::kCount>;

inline Values defaults()
{
    Values result {};
    for (std::size_t i = 0; i < result.size(); ++i)
        result[i] = static_cast<float> (params::kAll[i].def);
    return result;
}

// Decode the whole document before touching any live parameter.
inline bool readValues (const juce::XmlElement& xml, Values& values)
{
    values = defaults();
    std::array<bool, params::kCount> seen {};
    for (auto* child : xml.getChildWithTagNameIterator ("PARAM"))
    {
        const auto key = child->getStringAttribute ("id");
        if (key.isEmpty())
            return false;
        const auto id = params::idOf (key.toStdString());
        if (! id)
            continue;
        const auto index = params::index (*id);
        const auto text = child->getStringAttribute ("value").toStdString();
        double real = 0.0;
        std::istringstream input (text);
        input.imbue (std::locale::classic());
        if (seen[index] || ! (input >> real) || ! input.eof() || ! std::isfinite (real))
            return false;
        seen[index] = true;
        values[index] = static_cast<float> (params::sanitise (params::info (*id), real));
    }
    return true;
}

inline bool validState (const juce::XmlElement& xml)
{
    if (! xml.hasTagName ("Converse") || xml.getStringAttribute ("stateVersion") != "1")
        return false;
    for (auto key : { "active", "mixLocked" })
    {
        const auto flag = xml.getStringAttribute (key, "0");
        if (flag != "0" && flag != "1")
            return false;
    }
    Values scratch;
    auto* other = xml.getChildByName ("OTHER");
    return readValues (xml, scratch) && (! other || (other->getNextElementWithTagName ("OTHER") == nullptr
            && readValues (*other, scratch))) && (other || xml.getIntAttribute ("active") == 0);
}

inline std::unique_ptr<juce::XmlElement> readState (const void* data, int bytes)
{
    if (data == nullptr || bytes < 9 || juce::ByteOrder::littleEndianInt (static_cast<const char*> (data) + 4)
            > static_cast<unsigned> (bytes - 8))
        return {};
    auto xml = juce::AudioProcessor::getXmlFromBinary (data, bytes);
    if (! xml || ! validState (*xml))
        return {};
    return xml;
}
}
