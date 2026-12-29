// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>

#include "Processor.h"

namespace converse
{

class SessionEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit SessionEditor (Processor&);
    ~SessionEditor() override = default;

    void paint (juce::Graphics&) override;
    void resized() override;
    void timerCallback() override;

private:
    void refresh();
    void choosePresetToLoad();
    void choosePresetToSave();

    Processor& ownerProcessor;
    std::unique_ptr<juce::AudioProcessorEditor> parameterEditor;
    juce::TextButton slotA { "A" }, slotB { "B" };
    juce::TextButton undoButton { "Undo" }, redoButton { "Redo" };
    juce::TextButton presetButton { "Factory" };
    juce::TextButton loadButton { "Load" }, saveButton { "Save" };
    juce::ToggleButton mixLock { "Lock Mix" };
    juce::Label presetLabel;
    std::unique_ptr<juce::FileChooser> fileChooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SessionEditor)
};

juce::AudioProcessorEditor* makeSessionEditor (Processor&);

} // namespace converse
