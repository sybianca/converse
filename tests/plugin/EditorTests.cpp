// SPDX-License-Identifier: AGPL-3.0-only
#include "Processor.h"

#include <catch2/catch_test_macros.hpp>

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_graphics/juce_graphics.h>

#include <array>
#include <algorithm>
#include <cmath>

namespace
{
juce::RangedAudioParameter* parameterWithId (juce::AudioProcessor& processor, const juce::String& id)
{
    for (auto* parameter : processor.getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (parameter);
            ranged != nullptr && ranged->paramID == id)
            return ranged;
    return nullptr;
}

void setParameter (juce::AudioProcessor& processor, const juce::String& id, float actualValue)
{
    auto* parameter = parameterWithId (processor, id);
    REQUIRE (parameter != nullptr);
    parameter->setValueNotifyingHost (parameter->getNormalisableRange().convertTo0to1 (actualValue));
}

double luminance (juce::Colour colour)
{
    const auto linear = [] (float c)
    {
        return c <= 0.04045f ? c / 12.92f : std::pow ((c + 0.055f) / 1.055f, 2.4f);
    };
    return 0.2126 * linear (colour.getFloatRed()) + 0.7152 * linear (colour.getFloatGreen())
         + 0.0722 * linear (colour.getFloatBlue());
}

double contrast (juce::Colour first, juce::Colour second)
{
    const auto a = luminance (first);
    const auto b = luminance (second);
    return (std::max (a, b) + 0.05) / (std::min (a, b) + 0.05);
}

bool saveSnapshot (juce::AudioProcessorEditor& editor, const juce::File& file, int width, int height,
                   int& visiblePixels)
{
    editor.setSize (width, height);
    editor.setVisible (true);
    const auto image = editor.createComponentSnapshot ({ 0, 0, width, height }, true, 1.0f);
    if (image.isNull() || image.getWidth() != width || image.getHeight() != height)
        return false;

    const auto background = image.getPixelAt (0, 0);
    visiblePixels = 0;
    for (int y = 0; y < height; y += 2)
        for (int x = 0; x < width; x += 2)
        {
            const auto pixel = image.getPixelAt (x, y);
            if (pixel.getBrightness() > 0.45f && pixel != background)
                ++visiblePixels;
        }

    juce::FileOutputStream stream (file);
    if (! stream.openedOk())
        return false;
    juce::PNGImageFormat png;
    stream.setPosition (0); stream.truncate();
    if (! png.writeImageToStream (image, stream)) return false;
    stream.flush();
    return stream.getStatus().wasOk();
}

struct EditorCleanup
{
    converse::Processor& processor;
    juce::AudioProcessorEditor* editor;
    ~EditorCleanup()
    {
        if (editor != nullptr)
        {
            processor.editorBeingDeleted (editor);
            delete editor;
        }
    }
};
}

TEST_CASE ("The editor stays visible and legible at the supported window sizes", "[plugin][R27][editor]")
{
    juce::ScopedJuceInitialiser_GUI juceInitialiser;
    converse::Processor processor;
    auto* editor = processor.createEditorAndMakeActive();
    REQUIRE (editor != nullptr);
    EditorCleanup cleanup { processor, editor };

    const juce::File directory (CONVERSE_TEST_TMP_DIR);
    if (! directory.isDirectory())
        REQUIRE (directory.createDirectory().wasOk());
    constexpr std::array<const char*, 5> modes { "clean", "bucket", "tape", "digital", "diffuse" };
    constexpr std::array<int, 3> sizes { 750, 1000, 2000 };
    constexpr std::array<int, 3> heights { 564, 752, 1504 };

    int captured = 0;
    int visiblePixelsTotal = 0;
    for (std::size_t mode = 0; mode < modes.size(); ++mode)
    {
        setParameter (processor, "mode", static_cast<float> (mode));
        for (std::size_t scale = 0; scale < sizes.size(); ++scale)
        {
            const auto name = juce::String (modes[mode]) + "-" + juce::String (sizes[scale] / 10) + ".png";
            int visiblePixels = 0;
            INFO ("Capture: " << name);
            CHECK (saveSnapshot (*editor, directory.getChildFile (name), sizes[scale], heights[scale], visiblePixels));
            CHECK (visiblePixels > 100);
            visiblePixelsTotal += visiblePixels;
            ++captured;
        }
    }

    constexpr std::array<const char*, 5> motionNames { "off", "phaser", "filter", "shift", "pitch" };
    for (std::size_t motion = 0; motion < motionNames.size(); ++motion)
    {
        setParameter (processor, "motion_type", static_cast<float> (motion));
        const auto name = juce::String ("motion-") + motionNames[motion] + "-100.png";
        int visiblePixels = 0;
        INFO ("Capture: " << name);
        CHECK (saveSnapshot (*editor, directory.getChildFile (name), 1000, 752, visiblePixels));
        CHECK (visiblePixels > 100);
        visiblePixelsTotal += visiblePixels;
        ++captured;
    }

    const auto background = juce::Colour (0xff191b1d);
    CHECK (contrast (juce::Colour (0xffecedea), background) >= 4.5);
    CHECK (contrast (juce::Colour (0xff93cbea), background) >= 4.5);
    CHECK (contrast (juce::Colour (0xfff5a06a), background) >= 4.5);
    CHECK (captured == 20);
    CHECK (visiblePixelsTotal > 2000);
}

TEST_CASE ("The first repeat keeps the axis chosen at the start of the drag", "[plugin][R27][gesture]")
{
    juce::ScopedJuceInitialiser_GUI initialise;
    converse::Processor processor;
    auto* editor = processor.createEditorAndMakeActive();
    REQUIRE (editor != nullptr);
    EditorCleanup cleanup { processor, editor };
    editor->setSize (1000, 752);
    editor->setVisible (true);
    REQUIRE_FALSE (editor->createComponentSnapshot (editor->getLocalBounds()).isNull());

    auto* time = parameterWithId (processor, "time");
    auto* feedback = parameterWithId (processor, "feedback");
    REQUIRE (time != nullptr);
    REQUIRE (feedback != nullptr);
    const auto originalTime = time->getValue();
    const auto originalFeedback = feedback->getValue();
    const juce::Point<float> start { 113, 160 }; // 375 ms on the four-second axis.
    const auto now = juce::Time::getCurrentTime();
    const auto event = [&] (float dx, float dy)
    {
        return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(),
                                 start.translated (dx, dy), juce::ModifierKeys::leftButtonModifier,
                                 1, 0, 0, 0, 0, editor, editor, now, start, now, 1, dx != 0 || dy != 0);
    };
    editor->mouseDown (event (0, 0));
    SECTION ("Horizontal then vertical")
    {
        editor->mouseDrag (event (10, 0));
        editor->mouseDrag (event (10, -70));
        editor->mouseUp (event (10, -70));
        CHECK (time->getValue() > originalTime);
        CHECK (feedback->getValue() == originalFeedback);
    }
    SECTION ("Vertical then horizontal")
    {
        editor->mouseDrag (event (0, -10));
        editor->mouseDrag (event (70, -10));
        editor->mouseUp (event (70, -10));
        CHECK (feedback->getValue() > originalFeedback);
        CHECK (time->getValue() == originalTime);
    }
    REQUIRE (processor.undo());
    CHECK (time->getValue() == originalTime);
    CHECK (feedback->getValue() == originalFeedback);
}
