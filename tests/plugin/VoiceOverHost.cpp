// SPDX-License-Identifier: AGPL-3.0-only
// A silent macOS test window for the real editor, independent of host keyboard shortcuts.
#include "Processor.h"
#include <CoreFoundation/CoreFoundation.h>
#include <iostream>

namespace
{
class VoiceOverWindow final : public juce::DocumentWindow
{
public:
    explicit VoiceOverWindow (converse::Processor& processor)
        : DocumentWindow ("Converse VoiceOver", juce::Colours::black, closeButton)
    {
        setUsingNativeTitleBar (true);
        setContentOwned (processor.createEditor(), true);
        centreWithSize (getWidth(), getHeight());
        setVisible (true);
        toFront (true);
    }
    void closeButtonPressed() override { juce::JUCEApplication::quit(); }
};

class VoiceOverApp final : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return "Converse VoiceOver"; }
    const juce::String getApplicationVersion() override { return "1.0"; }
    void initialise (const juce::String& args) override
    {
        processor = std::make_unique<converse::Processor>();
        window = std::make_unique<VoiceOverWindow> (*processor);
        juce::Timer::callAfterDelay (150, [safe = juce::Component::SafePointer<VoiceOverWindow> (window.get())]
        {
            if (safe != nullptr && ! safe->hasKeyboardFocus (true))
                safe->getContentComponent()->grabKeyboardFocus();
        });
        if (args.contains ("--check"))
            juce::Timer::callAfterDelay (400, [this]
            {
                const auto available = CFBundleCopyBundleLocalizations (CFBundleGetMainBundle());
                const auto preferred = CFBundleCopyPreferredLocalizationsFromArray (available);
                const auto language = juce::String::fromCFString (static_cast<CFStringRef> (CFArrayGetValueAtIndex (preferred, 0)));
                std::cout << "VoiceOver host language: " << language << '\n';
                CFRelease (preferred);
                CFRelease (available);
                auto* handler = window->getContentComponent()->getAccessibilityHandler();
                setApplicationReturnValue (handler != nullptr && handler->getChildren().size() > 25 ? 0 : 1);
                quit();
            });
    }
    void shutdown() override
    {
        window.reset();
        processor.reset();
    }
private:
    std::unique_ptr<converse::Processor> processor;
    std::unique_ptr<VoiceOverWindow> window;
};
}
START_JUCE_APPLICATION (VoiceOverApp)
