// SPDX-License-Identifier: AGPL-3.0-only
#include <clap/clap.h>

#if defined (_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#endif

#include <cstdlib>
#include <cstring>
#include <exception>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <random>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>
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
#if defined (_WIN32)
    explicit Library (const char* path) : handle (LoadLibraryA (path))
    {
        if (handle == nullptr)
            throw std::runtime_error ("LoadLibraryA failed");
    }
    ~Library() { if (handle != nullptr) FreeLibrary (handle); }

    void* symbol (const char* name) const
    {
        return reinterpret_cast<void*> (GetProcAddress (handle, name));
    }

    HMODULE handle;
#else
    explicit Library (const char* path) : handle (dlopen (path, RTLD_NOW | RTLD_LOCAL))
    {
        if (handle == nullptr)
            throw std::runtime_error (std::string ("dlopen failed: ") + dlerror());
    }
    ~Library() { if (handle != nullptr) dlclose (handle); }

    void* symbol (const char* name) const { return dlsym (handle, name); }

    void* handle;
#endif
    Library (const Library&) = delete;
    Library& operator= (const Library&) = delete;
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

struct EventList
{
    clap_input_events_t inputEvents { this, &getSize, &getEvent };
    std::vector<clap_event_param_value_t> values;

    static uint32_t CLAP_ABI getSize (const clap_input_events_t* list)
    {
        return static_cast<uint32_t> (static_cast<const EventList*> (list->ctx)->values.size());
    }
    static const clap_event_header_t* CLAP_ABI getEvent (const clap_input_events_t* list, uint32_t index)
    {
        const auto& events = static_cast<const EventList*> (list->ctx)->values;
        return index < events.size() ? &events[index].header : nullptr;
    }

    void add (clap_id id, double value, void* cookie = nullptr)
    {
        clap_event_param_value_t event {};
        event.header.size = sizeof (event);
        event.header.time = 0;
        event.header.space_id = CLAP_CORE_EVENT_SPACE_ID;
        event.header.type = CLAP_EVENT_PARAM_VALUE;
        event.param_id = id;
        event.cookie = cookie;
        event.note_id = -1;
        event.port_index = -1;
        event.channel = -1;
        event.key = -1;
        event.value = value;
        values.push_back (event);
    }
};

bool CLAP_ABI ignoreOutputEvent (const clap_output_events_t*, const clap_event_header_t*) { return true; }

struct MemoryStream
{
    std::vector<uint8_t> bytes;
    std::size_t position = 0;
    clap_ostream_t output { this, &write };
    clap_istream_t input { this, &read };

    static int64_t CLAP_ABI write (const clap_ostream_t* stream, const void* data, uint64_t size)
    {
        auto& self = *static_cast<MemoryStream*> (stream->ctx);
        const auto* begin = static_cast<const uint8_t*> (data);
        self.bytes.insert (self.bytes.end(), begin, begin + size);
        return static_cast<int64_t> (size);
    }
    static int64_t CLAP_ABI read (const clap_istream_t* stream, void* data, uint64_t size)
    {
        auto& self = *static_cast<MemoryStream*> (stream->ctx);
        const auto remaining = self.bytes.size() - self.position;
        const auto count = std::min<std::size_t> (remaining, static_cast<std::size_t> (size));
        std::memcpy (data, self.bytes.data() + self.position, count);
        self.position += count;
        return static_cast<int64_t> (count);
    }
};

std::vector<clap_param_info_t> parameterInfos (const clap_plugin_t* plugin, const clap_plugin_params_t* params)
{
    std::vector<clap_param_info_t> infos;
    infos.reserve (params->count (plugin));
    for (uint32_t index = 0; index < params->count (plugin); ++index)
    {
        clap_param_info_t info {};
        require (params->get_info (plugin, index, &info), "CLAP parameter info query failed");
        infos.push_back (info);
    }
    return infos;
}

void flush (const clap_plugin_t* plugin, const clap_plugin_params_t* params, EventList& events)
{
    const clap_output_events_t output { nullptr, &ignoreOutputEvent };
    params->flush (plugin, &events.inputEvents, &output);
}

void setPlain (const clap_plugin_t* plugin, const clap_plugin_params_t* params,
               const std::vector<clap_param_info_t>& infos, const char* id, double value)
{
    for (const auto& info : infos)
        if (std::strcmp (info.name, id) == 0)
        {
            EventList events;
            events.add (info.id, value, info.cookie);
            flush (plugin, params, events);
            return;
        }
    throw std::runtime_error (std::string ("CLAP parameter not found: ") + id);
}

std::vector<float> renderAudio (const clap_plugin_t*);

void verifySessionRoundTrip (const clap_plugin_t* plugin, const clap_plugin_params_t* params)
{
    const auto* state = static_cast<const clap_plugin_state_t*> (plugin->get_extension (plugin, CLAP_EXT_STATE));
    require (state != nullptr, "CLAP state extension not found");
    const auto infos = parameterInfos (plugin, params);
    require (infos.size() == 33, "unexpected CLAP parameter count in state test");
    std::mt19937 random (0x31c0ffeeU);
    EventList randomEvents;
    for (const auto& info : infos)
    {
        std::uniform_real_distribution<double> value (info.min_value, info.max_value);
        auto plain = value (random);
        if ((info.flags & CLAP_PARAM_IS_STEPPED) != 0)
            plain = std::round (plain);
        randomEvents.add (info.id, plain, info.cookie);
    }
    flush (plugin, params, randomEvents);

    // The pinned wrapper uses normalised values for all parameters.
    setPlain (plugin, params, infos, "Time sync", 0.0);
    setPlain (plugin, params, infos, "Time", 0.25);
    setPlain (plugin, params, infos, "Mix", 0.75);
    setPlain (plugin, params, infos, "Bypass", 0.0);
    const auto reference = renderAudio (plugin);

    std::vector<double> expected;
    expected.reserve (infos.size());
    for (const auto& info : infos)
    {
        double value = 0.0;
        require (params->get_value (plugin, info.id, &value), "CLAP parameter read failed before save");
        expected.push_back (value);
    }

    MemoryStream saved;
    require (state->save (plugin, &saved.output), "CLAP state save failed");
    EventList changedEvents;
    for (const auto& info : infos)
        changedEvents.add (info.id, info.min_value, info.cookie);
    flush (plugin, params, changedEvents);
    saved.position = 0;
    require (state->load (plugin, &saved.input), "CLAP state recall failed");
    for (std::size_t index = 0; index < infos.size(); ++index)
    {
        double actual = 0.0;
        require (params->get_value (plugin, infos[index].id, &actual), "CLAP parameter read failed after recall");
        require (actual == expected[index], std::string ("CLAP state changed parameter: ") + infos[index].name);
    }

    require (reference == renderAudio (plugin), "CLAP audio changed after recall");

    EventList sentinel;
    sentinel.add (infos.front().id, infos.front().min_value, infos.front().cookie);
    flush (plugin, params, sentinel);
    double beforeCorruptLoad = 0.0;
    require (params->get_value (plugin, infos.front().id, &beforeCorruptLoad), "CLAP parameter read failed before corrupt load");
    MemoryStream corrupt;
    corrupt.bytes = { 0x43, 0x4e, 0x56, 0x53, 0xff, 0x00, 0x7f };
    require (! state->load (plugin, &corrupt.input), "corrupt CLAP state was accepted");
    double afterCorruptLoad = 0.0;
    require (params->get_value (plugin, infos.front().id, &afterCorruptLoad), "CLAP parameter read failed after corrupt load");
    require (afterCorruptLoad == beforeCorruptLoad, "corrupt CLAP state changed parameters");
}

std::vector<float> renderAudio (const clap_plugin_t* plugin)
{
    constexpr uint32_t blockSize = 128;
    constexpr uint32_t blocks = 375; // 1 second at 48 kHz
    std::vector<float> left (blockSize), right (blockSize), sideLeft (blockSize), sideRight (blockSize);
    std::vector<float> outLeft (blockSize), outRight (blockSize);
    float* inputData[] { left.data(), right.data(), sideLeft.data(), sideRight.data() };
    float* outputData[] { outLeft.data(), outRight.data() };
    clap_audio_buffer_t inputs[] { { inputData, nullptr, 2, 0, 0 }, { inputData + 2, nullptr, 2, 0, 0 } };
    EventList events;
    const clap_output_events_t outgoing { nullptr, &ignoreOutputEvent };
    std::vector<float> samples;
    clap_audio_buffer_t output { outputData, nullptr, 2, 0, 0 };
    double energy = 0.0;
    require (plugin->activate (plugin, 48000.0, blockSize, blockSize), "CLAP activation failed");
    plugin->reset (plugin);
    require (plugin->start_processing (plugin), "CLAP start_processing failed");
    for (uint32_t block = 0; block < blocks; ++block)
    {
        std::fill (left.begin(), left.end(), 0.0f);
        std::fill (right.begin(), right.end(), 0.0f);
        std::fill (sideLeft.begin(), sideLeft.end(), 0.0f);
        std::fill (sideRight.begin(), sideRight.end(), 0.0f);
        if (block == 0)
        {
            left[0] = 0.5f;
            right[0] = -0.35f;
        }
        clap_process_t process {};
        process.steady_time = block * blockSize;
        process.frames_count = blockSize;
        process.audio_inputs = inputs;
        process.audio_inputs_count = 2;
        process.audio_outputs = &output;
        process.audio_outputs_count = 1;
        process.in_events = &events.inputEvents;
        process.out_events = &outgoing;
        require (plugin->process (plugin, &process) != CLAP_PROCESS_ERROR, "CLAP audio processing failed");
        samples.insert (samples.end(), outLeft.begin(), outLeft.end());
        samples.insert (samples.end(), outRight.begin(), outRight.end());
        for (uint32_t sample = 0; sample < blockSize; ++sample)
            energy += static_cast<double> (outLeft[sample]) * outLeft[sample]
                      + static_cast<double> (outRight[sample]) * outRight[sample];
    }
    plugin->stop_processing (plugin);
    plugin->deactivate (plugin);
    require (energy > 1.0e-8, "restored CLAP state rendered silence for one second");
    return samples;
}

void run (const char* binaryPath, const char* bundlePath)
{
    Library library (binaryPath);
    const auto* entry = static_cast<const clap_plugin_entry_t*> (library.symbol ("clap_entry"));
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

    verifySessionRoundTrip (plugin, params);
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
        std::cout << "CLAP descriptor, parameters, R26 session and audio-port configurations passed\n";
        return EXIT_SUCCESS;
    }
    catch (const std::exception& error)
    {
        std::cerr << "CLAP port check failed: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
