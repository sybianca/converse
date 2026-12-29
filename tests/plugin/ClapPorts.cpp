// SPDX-License-Identifier: AGPL-3.0-only
#include <clap/clap.h>

#include <dlfcn.h>

#include <cstdlib>
#include <cstring>
#include <exception>
#include <iostream>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>

namespace
{
void require (bool condition, const std::string& message)
{
    if (! condition)
        throw std::runtime_error (message);
}

const void* CLAP_ABI hostGetExtension (const clap_host_t*, const char*) { return nullptr; }
void CLAP_ABI hostRequestRestart (const clap_host_t*) {}
void CLAP_ABI hostRequestProcess (const clap_host_t*) {}
void CLAP_ABI hostRequestCallback (const clap_host_t*) {}

struct Library
{
    explicit Library (const char* path) : handle (dlopen (path, RTLD_NOW | RTLD_LOCAL))
    {
        if (handle == nullptr)
            throw std::runtime_error (std::string ("dlopen failed: ") + dlerror());
    }
    ~Library() { if (handle != nullptr) dlclose (handle); }
    Library (const Library&) = delete;
    Library& operator= (const Library&) = delete;
    void* handle;
};

struct EntrySession
{
    explicit EntrySession (const clap_plugin_entry_t* pluginEntry, const char* bundlePath) : entry (pluginEntry)
    {
        require (entry != nullptr, "CLAP entry symbol is null");
        require (entry->init (bundlePath), "CLAP entry init failed");
        initialized = true;
    }
    ~EntrySession() { if (initialized) entry->deinit(); }
    EntrySession (const EntrySession&) = delete;
    EntrySession& operator= (const EntrySession&) = delete;
    const clap_plugin_entry_t* entry;
    bool initialized = false;
};

struct PluginSession
{
    explicit PluginSession (const clap_plugin_t* instance) : plugin (instance)
    {
        require (plugin != nullptr, "CLAP factory returned a null plugin");
    }
    ~PluginSession() { plugin->destroy (plugin); }
    PluginSession (const PluginSession&) = delete;
    PluginSession& operator= (const PluginSession&) = delete;
    const clap_plugin_t* plugin;
};

void verifyPorts (const clap_plugin_t* plugin,
                  const clap_plugin_audio_ports_t* ports,
                  uint32_t mainChannels,
                  uint32_t sideChannels)
{
    require (ports->count (plugin, true) == 2, "selected config must expose exactly two input ports");
    require (ports->count (plugin, false) == 1, "selected config must expose exactly one output port");

    for (uint32_t index = 0; index < 3; ++index)
    {
        const bool isInput = index < 2;
        const uint32_t portIndex = isInput ? index : 0;
        clap_audio_port_info_t actual {};
        require (ports->get (plugin, portIndex, isInput, &actual), "audio-ports get failed after config selection");
        if (isInput && portIndex == 0)
        {
            require (actual.channel_count == mainChannels, "main input channel count does not match selected config");
            require ((actual.flags & CLAP_AUDIO_PORT_IS_MAIN) != 0, "input port zero is not marked main");
        }
        else if (isInput)
        {
            require (actual.channel_count == sideChannels, "sidechain channel count does not match selected config");
            require ((actual.flags & CLAP_AUDIO_PORT_IS_MAIN) == 0, "sidechain is incorrectly marked main");
        }
        else
        {
            require (actual.channel_count == mainChannels, "main output channel count does not match selected config");
            require ((actual.flags & CLAP_AUDIO_PORT_IS_MAIN) != 0, "output port zero is not marked main");
        }
    }
}

void run (const char* binaryPath, const char* bundlePath)
{
    Library library (binaryPath);
    const auto* entry = static_cast<const clap_plugin_entry_t*> (dlsym (library.handle, "clap_entry"));
    require (entry != nullptr, "CLAP entry symbol not found");
    EntrySession entrySession (entry, bundlePath);

    const auto* factory = static_cast<const clap_plugin_factory_t*> (entry->get_factory (CLAP_PLUGIN_FACTORY_ID));
    require (factory != nullptr, "CLAP plugin factory not found");
    require (factory->get_plugin_count (factory) > 0, "CLAP factory has no plugins");
    const auto* descriptor = factory->get_plugin_descriptor (factory, 0);
    require (descriptor != nullptr, "CLAP plugin descriptor not found");
    require (std::strcmp (descriptor->id, "org.confine.converse") == 0, "unexpected CLAP plugin descriptor id");

    const clap_host_t host {
        CLAP_VERSION, nullptr, "Converse port test", "Converse", "https://example.invalid", "1.0",
        &hostGetExtension, &hostRequestRestart, &hostRequestProcess, &hostRequestCallback
    };
    PluginSession pluginSession (factory->create_plugin (factory, &host, descriptor->id));
    const auto* plugin = pluginSession.plugin;
    require (plugin->init (plugin), "CLAP plugin init failed");


    const auto* params = static_cast<const clap_plugin_params_t*> (plugin->get_extension (plugin, CLAP_EXT_PARAMS));
    require (params != nullptr, "CLAP params extension not found");
    require (params->count (plugin) == 33, "unexpected CLAP parameter count");
    for (uint32_t index = 0; index < params->count (plugin); ++index)
    {
        clap_param_info_t info {};
        require (params->get_info (plugin, index, &info), "CLAP parameter info query failed");
        require ((info.flags & CLAP_PARAM_IS_BYPASS) == 0, "CLAP parameter is incorrectly marked as host bypass");
    }

    const auto* configs = static_cast<const clap_plugin_audio_ports_config_t*> (
        plugin->get_extension (plugin, CLAP_EXT_AUDIO_PORTS_CONFIG));
    const auto* ports = static_cast<const clap_plugin_audio_ports_t*> (plugin->get_extension (plugin, CLAP_EXT_AUDIO_PORTS));
    require (configs != nullptr, "CLAP audio-ports-config extension not found");
    require (ports != nullptr, "CLAP audio-ports extension not found");
    require (configs->count (plugin) == 4, "expected four CLAP audio-port configurations");

    std::set<std::pair<uint32_t, uint32_t>> seenLayouts;
    for (uint32_t index = 0; index < configs->count (plugin); ++index)
    {
        clap_audio_ports_config_t config {};
        require (configs->get (plugin, index, &config), "CLAP audio-port config query failed");
        require (config.input_port_count == 2, "every CLAP config must contain two input ports");
        require (config.output_port_count == 1, "every CLAP config must contain one output port");
        require (config.has_main_input && config.has_main_output, "CLAP config must declare both main ports");
        require (config.main_input_channel_count == config.main_output_channel_count,
                 "main input and output channel counts must match");
        require (config.main_input_channel_count == 1 || config.main_input_channel_count == 2,
                 "main ports must be mono or stereo");

        require (configs->select (plugin, config.id), "CLAP config selection failed");
        clap_audio_port_info_t sideInfo {};
        require (ports->get (plugin, 1, true, &sideInfo), "sidechain config info query failed");
        require (sideInfo.channel_count == 1 || sideInfo.channel_count == 2, "sidechain must be mono or stereo");
        seenLayouts.emplace (config.main_input_channel_count, sideInfo.channel_count);

        verifyPorts (plugin, ports, config.main_input_channel_count, sideInfo.channel_count);
    }

    require (seenLayouts == std::set<std::pair<uint32_t, uint32_t>> {
        { 1, 1 }, { 1, 2 }, { 2, 1 }, { 2, 2 }
    }, "CLAP configs do not cover all mono/stereo main and sidechain layouts");
}
}

int main (int argc, char** argv)
{
    if (argc != 3)
    {
        std::cerr << "usage: converse_clap_ports <clap-binary> <clap-bundle>\n";
        return EXIT_FAILURE;
    }

    try
    {
        run (argv[1], argv[2]);
        std::cout << "CLAP descriptor, parameters, and audio-port configurations passed\n";
        return EXIT_SUCCESS;
    }
    catch (const std::exception& error)
    {
        std::cerr << "CLAP port check failed: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
