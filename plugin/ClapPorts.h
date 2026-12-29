// SPDX-License-Identifier: AGPL-3.0-only
// Included inside ClapJuceWrapper. IDs 0..3 select mono side and main with bits 0 and 1.
bool implementsAudioPortsConfig() const noexcept override { return true; }
uint32_t audioPortsConfigCount() const noexcept override { return 4; }

bool audioPortsGetConfig (uint32_t index, clap_audio_ports_config* config) const noexcept override
{
    if (index >= audioPortsConfigCount() || config == nullptr)
        return false;

    const bool mono = (index & 2u) != 0;
    *config = {};
    config->id = index;
    std::snprintf (config->name, sizeof (config->name), "%s + %s sidechain",
                   mono ? "Mono" : "Stereo", (index & 1u) ? "mono" : "stereo");
    config->input_port_count = 2;
    config->output_port_count = 1;
    config->has_main_input = config->has_main_output = true;
    config->main_input_channel_count = config->main_output_channel_count = mono ? 1u : 2u;
    config->main_input_port_type = config->main_output_port_type = mono ? CLAP_PORT_MONO : CLAP_PORT_STEREO;
    return true;
}

bool audioPortsSetConfig (clap_id id) noexcept override
{
    if (id >= audioPortsConfigCount() || isActive())
        return false;

    using Set = juce::AudioChannelSet;
    const auto main = (id & 2u) ? Set::mono() : Set::stereo();
    auto layout = processor->getBusesLayout();
    layout.getChannelSet (true, 0) = main;
    layout.getChannelSet (false, 0) = main;
    layout.getChannelSet (true, 1) = (id & 1u) ? Set::mono() : Set::stereo();
    return processor->setBusesLayout (layout);
}
