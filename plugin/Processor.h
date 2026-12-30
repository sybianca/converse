// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <clap-juce-extensions/clap-juce-extensions.h>

#include "Engine.h"
#include "Parameters.h"
#include "ReadState.h"
#include <deque>
#include <optional>

namespace converse
{

class Processor final : public juce::AudioProcessor, public clap_juce_extensions::clap_properties,
                        private juce::AudioProcessorParameter::Listener
{
public:
    Processor();
    ~Processor() override;

    void prepareToPlay (double sampleRate, int maximumExpectedSamplesPerBlock) override;
    void releaseResources() override {}
    void reset() override { engine.reset(); }
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Converse"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    // Finite hint for hosts that trim silence. Regeneration can outlast this.
    double getTailLengthSeconds() const override { return kTailHintSeconds; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    juce::AudioProcessorParameter* getBypassParameter() const override;
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    double displayRate() const noexcept { return uiRate.load (std::memory_order_relaxed); }
    double displayTempo() const noexcept { return uiTempo.load (std::memory_order_relaxed); }
    float displayReduction() const noexcept { return uiReduction.load (std::memory_order_relaxed); }

    void selectSlot (int);
    int activeSlot() const;
    bool undo();
    bool redo();
    bool canUndo() const;
    bool canRedo() const;
    bool loadFactory (int);
    void setMixLocked (bool);
    bool mixLocked() const;
    juce::String presetName() const;
    static juce::File presetDirectory();
    bool savePreset (const juce::File&);
    bool loadPreset (const juce::File&);

private:
    struct Patch
    {
        Values values = defaults();
        juce::String name = "Second-hand reel";
        bool operator== (const Patch&) const = default;
    };
    struct Slot
    {
        Patch patch;
        std::deque<Patch> undo, redo;
    };
    Patch capture() const;
    void applyPatch (const Patch&, bool notify);
    void record (const Patch&);
    bool recall (Patch);
    bool step (bool forward);
    void parameterGestureChanged (int, bool) override;
    void parameterValueChanged (int, float) override {}

    // Only host state calls and editor actions take this lock. Audio reads atomics.
    mutable juce::CriticalSection sessionLock;
    std::array<Slot, 2> slots;
    std::size_t active = 0;
    bool hasB = false, locked = false, applying = false;
    std::optional<Patch> gesture;
    std::unique_ptr<juce::XmlElement> extensions;

    static constexpr double kTailHintSeconds = 30.0;
    Parameters parameters;
    Engine engine;
    std::atomic<double> uiRate { 48000.0 };
    std::atomic<double> uiTempo { tempo::kDefaultBpm };
    std::atomic<float> uiReduction { 0.0f };
};

} // namespace converse
