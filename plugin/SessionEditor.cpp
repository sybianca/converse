// SPDX-License-Identifier: AGPL-3.0-only
#include "SessionEditor.h"

#include "Factory.h"

#include <algorithm>

namespace converse
{

SessionEditor::SessionEditor (Processor& owner)
    : juce::AudioProcessorEditor (owner), ownerProcessor (owner),
      parameterEditor (std::make_unique<juce::GenericAudioProcessorEditor> (owner))
{
    setResizable (true, true);
    setResizeLimits (660, 220, 1100, 900);

    addAndMakeVisible (slotA);
    addAndMakeVisible (slotB);
    addAndMakeVisible (undoButton);
    addAndMakeVisible (redoButton);
    addAndMakeVisible (presetButton);
    addAndMakeVisible (loadButton);
    addAndMakeVisible (saveButton);
    addAndMakeVisible (mixLock);
    addAndMakeVisible (presetLabel);
    addAndMakeVisible (*parameterEditor);

    slotA.onClick = [this] { ownerProcessor.selectSlot (0); refresh(); };
    slotB.onClick = [this] { ownerProcessor.selectSlot (1); refresh(); };
    undoButton.onClick = [this] { ownerProcessor.undo(); refresh(); };
    redoButton.onClick = [this] { ownerProcessor.redo(); refresh(); };
    mixLock.onClick = [this] { ownerProcessor.setMixLocked (mixLock.getToggleState()); refresh(); };
    loadButton.onClick = [this] { choosePresetToLoad(); };
    saveButton.onClick = [this] { choosePresetToSave(); };
    presetButton.onClick = [this]
    {
        juce::PopupMenu menu;
        for (size_t i = 0; i < factoryPresets.size(); ++i)
            menu.addItem (static_cast<int> (i + 1), juce::String (factoryPresets[i].name.data(),
                                                                  factoryPresets[i].name.size()));

        juce::Component::SafePointer<SessionEditor> safeThis (this);
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (presetButton),
                            [safeThis] (int result)
        {
            if (safeThis != nullptr && result > 0
                && safeThis->ownerProcessor.loadFactory (result - 1))
                safeThis->refresh();
        });
    };

    presetLabel.setJustificationType (juce::Justification::centredLeft);
    presetLabel.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::bold)));
    parameterEditor->setTopLeftPosition (0, 0);
    setSize (std::max (660, parameterEditor->getWidth()),
             parameterEditor->getHeight() + 42);
    refresh();
    startTimerHz (8);
}

void SessionEditor::paint (juce::Graphics& graphics)
{
    graphics.fillAll (getLookAndFeel().findColour (juce::ResizableWindow::backgroundColourId));
    graphics.setColour (findColour (juce::Label::textColourId).withAlpha (0.25f));
    graphics.drawLine (8.0f, 40.5f, static_cast<float> (getWidth() - 8), 40.5f);
}

void SessionEditor::resized()
{
    auto area = getLocalBounds().reduced (8);
    auto bar = area.removeFromTop (32);
    slotA.setBounds (bar.removeFromLeft (30));
    bar.removeFromLeft (3);
    slotB.setBounds (bar.removeFromLeft (30));
    bar.removeFromLeft (8);
    undoButton.setBounds (bar.removeFromLeft (52));
    bar.removeFromLeft (3);
    redoButton.setBounds (bar.removeFromLeft (52));
    bar.removeFromLeft (8);
    presetButton.setBounds (bar.removeFromLeft (92));
    bar.removeFromLeft (3);
    loadButton.setBounds (bar.removeFromLeft (48));
    bar.removeFromLeft (3);
    saveButton.setBounds (bar.removeFromLeft (48));
    bar.removeFromLeft (8);
    mixLock.setBounds (bar.removeFromRight (82));
    presetLabel.setBounds (bar);
    area.removeFromTop (6);
    parameterEditor->setBounds (area);
}

void SessionEditor::timerCallback()
{
    refresh();
}

void SessionEditor::refresh()
{
    slotA.setToggleState (ownerProcessor.activeSlot() == 0, juce::dontSendNotification);
    slotB.setToggleState (ownerProcessor.activeSlot() == 1, juce::dontSendNotification);
    slotA.setClickingTogglesState (false);
    slotB.setClickingTogglesState (false);
    undoButton.setEnabled (ownerProcessor.canUndo());
    redoButton.setEnabled (ownerProcessor.canRedo());
    mixLock.setToggleState (ownerProcessor.mixLocked(), juce::dontSendNotification);
    presetLabel.setText ("Preset: " + ownerProcessor.presetName(), juce::dontSendNotification);
}

void SessionEditor::choosePresetToLoad()
{
    if (fileChooser != nullptr)
        return;

    fileChooser = std::make_unique<juce::FileChooser> (
        "Load Converse preset", Processor::presetDirectory(), "*.converse");
    juce::Component::SafePointer<SessionEditor> safeThis (this);
    fileChooser->launchAsync (juce::FileBrowserComponent::openMode
                                  | juce::FileBrowserComponent::canSelectFiles,
                              [safeThis] (const juce::FileChooser& chooser)
    {
        if (safeThis == nullptr)
            return;
        const auto file = chooser.getResult();
        if (file.existsAsFile())
        {
            if (safeThis->ownerProcessor.loadPreset (file))
                safeThis->refresh();
            else
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon,
                                                        "Preset not loaded",
                                                        "Converse could not load this preset file.");
        }
        safeThis->fileChooser.reset();
    });
}

void SessionEditor::choosePresetToSave()
{
    if (fileChooser != nullptr)
        return;

    fileChooser = std::make_unique<juce::FileChooser> (
        "Save Converse preset", Processor::presetDirectory().getChildFile ("Untitled.converse"),
        "*.converse");
    juce::Component::SafePointer<SessionEditor> safeThis (this);
    fileChooser->launchAsync (juce::FileBrowserComponent::saveMode
                                  | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::warnAboutOverwriting,
                              [safeThis] (const juce::FileChooser& chooser)
    {
        if (safeThis == nullptr)
            return;
        auto file = chooser.getResult();
        if (file != juce::File() && ! file.hasFileExtension ("converse"))
        {
            file = file.withFileExtension ("converse");
            // The chooser only confirmed overwrites for the original path.
            if (file.exists())
            {
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon,
                                                        "Preset already exists",
                                                        "Select the existing .converse file to replace it.");
                safeThis->fileChooser.reset();
                return;
            }
        }
        if (file != juce::File())
        {
            if (safeThis->ownerProcessor.savePreset (file))
                safeThis->refresh();
            else
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon,
                                                        "Preset not saved",
                                                        "Converse could not save this preset file.");
        }
        safeThis->fileChooser.reset();
    });
}

juce::AudioProcessorEditor* makeSessionEditor (Processor& processor)
{
    return new SessionEditor (processor);
}

} // namespace converse
