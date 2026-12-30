// SPDX-License-Identifier: AGPL-3.0-only
#include "../../plugin/Factory.h"
#include "../../ui/Panel.h"

#include <catch2/catch_test_macros.hpp>

#include <juce_graphics/juce_graphics.h>

#include <array>
#include <utility>

namespace
{
using converse::params::Id;
using converse::ui::Panel;

converse::ui::Model defaults()
{
    converse::ui::Model model;
    for (std::size_t i = 0; i < model.values.size(); ++i)
        model.values[i] = converse::params::kAll[i].def;
    return model;
}

converse::ui::Model fromFactory (std::size_t index)
{
    auto model = defaults();
    for (std::size_t i = 0; i < converse::params::kCount; ++i)
        model.values[i] = converse::factoryPresets[index].values[i];
    return model;
}

void set (converse::ui::Model& model, Id id, double value)
{
    model.values[converse::params::index (id)] = value;
}

juce::Image render (converse::ui::Model model, std::size_t preset = 4)
{
    juce::Image image (juce::Image::ARGB, 2000, 1504, true);
    juce::Graphics graphics (image);
    graphics.addTransform (juce::AffineTransform::scale (2.0f));
    Panel panel;
    panel.m = std::move (model);
    panel.hot.id = panel.m.hot;
    panel.title = converse::factoryPresets[preset].name.data();
    panel.modified = panel.m.hot != Id::Count || panel.m.duckDb > 0;
    panel.paint (graphics);
    return image;
}

bool savePng (const juce::Image& image, const juce::File& file)
{
    juce::FileOutputStream stream (file);
    if (! stream.openedOk()) return false;
    juce::PNGImageFormat png;
    stream.setPosition (0);
    stream.truncate();
    if (! png.writeImageToStream (image, stream)) return false;
    stream.flush();
    return stream.getStatus().wasOk();
}

void saveBlindSheet (const std::array<juce::Image, 5>& images,
                     const std::array<std::size_t, 5>& blindOrder, const juce::File& file)
{
    constexpr int graphHeight = 432;
    juce::Image blind (juce::Image::ARGB, 2000, graphHeight * 5, true);
    juce::Graphics blindGraphics (blind);
    blindGraphics.fillAll (juce::Colour (0xff191b1d));
    for (std::size_t i = 0; i < blindOrder.size(); ++i)
    {
        const auto top = static_cast<int> (i) * graphHeight;
        blindGraphics.drawImage (images[blindOrder[i]], 0, top, 2000, graphHeight, 0, 96, 2000, graphHeight);
        blindGraphics.setColour (juce::Colour (0xff191b1d));
        blindGraphics.fillRect (0, top, 2000, 60);
        blindGraphics.setColour (juce::Colour (0xffecedea));
        blindGraphics.setFont (converse::ui::font (42, true));
        blindGraphics.drawText (juce::String::charToString (static_cast<juce::juce_wchar> ('A' + static_cast<int> (i))),
                                juce::Rectangle<int> (18, top, 48, 56), juce::Justification::centred);
    }
    REQUIRE (savePng (blind, file));
}

struct Scene
{
    const char* filename;
    converse::ui::Model model;
    std::size_t preset = 4;
};
}

TEST_CASE ("Graph scenes can be reviewed and compared", "[plugin][CNVS41][visual]")
{
    juce::ScopedJuceInitialiser_GUI initialise;
    std::array<Scene, 5> modeScenes {
        Scene { "graph-clean.png", fromFactory (4) },
        Scene { "graph-bucket.png", fromFactory (4) },
        Scene { "graph-tape.png", fromFactory (4) },
        Scene { "graph-digital.png", fromFactory (4) },
        Scene { "graph-diffuse.png", fromFactory (4) }
    };
    for (std::size_t i = 0; i < modeScenes.size(); ++i)
        set (modeScenes[i].model, Id::Mode, static_cast<double> (i));

    auto pingPong = fromFactory (7);
    auto sustain = fromFactory (3);

    auto motionLoop = defaults();
    set (motionLoop, Id::Mode, 2);
    set (motionLoop, Id::Feedback, 85);
    set (motionLoop, Id::Wear, 25);
    set (motionLoop, Id::MotionType, 1);
    set (motionLoop, Id::PhaserDepth, 75);
    set (motionLoop, Id::MotionPlace, 0);
    motionLoop.hot = Id::MotionPlace;

    auto motionPost = motionLoop;
    set (motionPost, Id::MotionPlace, 1);

    auto ducking = defaults();
    set (ducking, Id::Mode, 2);
    set (ducking, Id::Duck, 85);
    set (ducking, Id::DuckDry, 0);
    set (ducking, Id::DuckSource, 1);
    ducking.duckDb = 20.4f;

    const std::array<Scene, 5> scenes {
        Scene { "graph-ping-pong.png", pingPong, 7 },
        Scene { "graph-sustain.png", sustain, 3 },
        Scene { "graph-motion-loop.png", motionLoop },
        Scene { "graph-motion-post.png", motionPost },
        Scene { "graph-ducking.png", ducking }
    };
    const juce::File directory (CONVERSE_TEST_TMP_DIR);
    REQUIRE (directory.createDirectory().wasOk());

    std::array<juce::Image, 5> modeImages;
    for (std::size_t i = 0; i < modeScenes.size(); ++i)
    {
        modeImages[i] = render (modeScenes[i].model);
        INFO ("Capture: " << modeScenes[i].filename);
        REQUIRE (modeImages[i].getWidth() == 2000);
        REQUIRE (modeImages[i].getHeight() == 1504);
        REQUIRE (savePng (modeImages[i], directory.getChildFile (modeScenes[i].filename)));
    }
    for (const auto& scene : scenes)
    {
        INFO ("Capture: " << scene.filename);
        const auto image = render (scene.model, scene.preset);
        REQUIRE (image.getWidth() == 2000);
        REQUIRE (image.getHeight() == 1504);
        REQUIRE (savePng (image, directory.getChildFile (scene.filename)));
    }

    saveBlindSheet (modeImages, { 3, 0, 4, 1, 2 }, directory.getChildFile ("graph-blind.png"));

    // Keep the five settings identical except for mode. Vary the common
    // settings and order between trials to avoid recognition by position.
    for (std::size_t i = 0; i < modeScenes.size(); ++i)
    {
        auto model = modeScenes[i].model;
        set (model, Id::Wear, 78);
        set (model, Id::Time, 310);
        set (model, Id::Feedback, 74);
        modeImages[i] = render (model);
    }
    saveBlindSheet (modeImages, { 1, 2, 0, 3, 4 }, directory.getChildFile ("graph-blind-2.png"));
}
