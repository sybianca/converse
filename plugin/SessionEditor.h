// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "Processor.h"
#include "../ui/Gestures.h"
#include "../ui/Panel.h"

namespace converse
{
class SessionEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit SessionEditor (Processor&);
    ~SessionEditor() override;
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;
private:
    void timerCallback() override;
    struct Control;
    void syncControls();
    void showSettings();
    void refresh();
    void choosePresetToLoad();
    void choosePresetToSave();
    void activate (ui::Target);
    void finish (bool);
    int nearest (bool, double) const;
    float zoom() const;
    Processor& ownerProcessor;
    ui::Gestures gestures;
    ui::Panel panel;
    ui::Target pressed;
    ui::Id editing = ui::Id::Count;
    double initialTime = 0;
    int axis = 0;
    std::vector<std::unique_ptr<Control>> controls;
    juce::TextEditor entry;
    std::unique_ptr<juce::FileChooser> fileChooser;
};
juce::AudioProcessorEditor* makeSessionEditor (Processor&);
}
