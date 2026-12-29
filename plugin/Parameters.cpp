// SPDX-License-Identifier: AGPL-3.0-only
#include "Parameters.h"

#include "Engine.h"
#include "ParamTable.h"

#include <memory>

namespace converse
{
namespace
{
// Some hosts automate switches with continuous values. Publish the same
// snapped value that the engine uses and the session stores.
class Switch final : public juce::AudioParameterBool
{
public:
    using juce::AudioParameterBool::AudioParameterBool;
    float getValue() const override { return get() ? 1.0f : 0.0f; }
};

juce::String juceString (std::string_view text)
{
    return juce::String::fromUTF8 (text.data(), static_cast<int> (text.size()));
}

std::unique_ptr<juce::RangedAudioParameter> makeParameter (const params::Info& info)
{
    const juce::ParameterID id { juceString (info.id), info.since };
    const juce::String name = juceString (info.name);
    const auto minimum = static_cast<float> (info.min);
    const auto maximum = static_cast<float> (info.max);
    const auto initial = static_cast<float> (info.def);

    switch (info.kind)
    {
        case params::Kind::Choice:
        {
            juce::StringArray choices;
            for (const auto choice : info.choices)
                choices.add (juceString (choice));
            return std::make_unique<juce::AudioParameterChoice> (id, name, choices, static_cast<int> (info.def));
        }
        case params::Kind::Toggle:
            return std::make_unique<Switch> (id, name, info.def >= 0.5);
        case params::Kind::Integer:
            return std::make_unique<juce::AudioParameterInt> (id, name, static_cast<int> (info.min),
                                                              static_cast<int> (info.max), static_cast<int> (info.def));
        case params::Kind::Float:
        {
            const juce::NormalisableRange<float> range {
                minimum, maximum,
                [&info] (float, float, float value)
                {
                    return static_cast<float> (params::fromNormalized (info, value));
                },
                [&info] (float, float, float value)
                {
                    return static_cast<float> (params::toNormalized (info, value));
                }
            };
            const auto attributes = juce::AudioParameterFloatAttributes()
                .withValueFromStringFunction ([&info] (const juce::String& text)
                {
                    return static_cast<float> (params::fromText (info, text.toStdString()).value_or (info.def));
                });
            return std::make_unique<juce::AudioParameterFloat> (id, name, range, initial, attributes);
        }
    }
    jassertfalse;
    return {};
}

juce::AudioProcessorValueTreeState::ParameterLayout makeLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    for (const auto& info : params::kAll)
        layout.add (makeParameter (info));
    return layout;
}
} // namespace

Parameters::Parameters (juce::AudioProcessor& processor)
    : state (processor, nullptr, "Converse", makeLayout())
{
    for (std::size_t i = 0; i < params::kAll.size(); ++i)
        values_[i] = state.getRawParameterValue (juceString (params::kAll[i].id));
    bypass_ = state.getParameter (juceString (params::info (params::Id::Bypass).id));
}

void Parameters::apply (Engine& engine) const noexcept
{
    for (std::size_t i = 0; i < params::kAll.size(); ++i)
    {
        const auto* value = values_[i];
        if (value != nullptr)
            engine.setParameter (static_cast<params::Id> (i), static_cast<double> (value->load()));
    }
}

juce::AudioProcessorParameter* Parameters::bypass() const noexcept
{
    return bypass_;
}

} // namespace converse
