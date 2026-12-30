// SPDX-License-Identifier: AGPL-3.0-only
#include "Design.h"
#include "LoopEstimate.h"
#include "Outline.h"
#include "EchoLoop.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace converse::ui
{
namespace
{
constexpr float x0 = 24.0f;
constexpr float graphWidth = 952.0f;
constexpr float axisY = 112.0f;
constexpr float halfHeight = 62.0f;
float heightFor (double level)
{
    if (level <= 0.001) return 0.0f;
    return clamp01 (static_cast<float> (1.0 + 20.0 * std::log10 (level) / 48.0));
}
juce::String msText (double ms)
{
    if (ms >= 1000.0) return juce::String (ms / 1000.0, 2) + " s";
    return juce::String (ms < 100.0 ? ms : std::round (ms), ms < 100.0 ? 1 : 0) + " ms";
}
}

double spanSeconds (double timeMs)
{
    for (double span : {0.15,0.3,0.6,1.0,2.0,4.0,6.0,10.0,14.0})
        if (span >= timeMs * 0.0064 - 1e-9) return span;
    return 14;
}

float drawGraph (juce::Graphics& g, const Model& m, bool hover, double frozenSeconds)
{
    const auto time = std::clamp (m.timeMs(), 20.0, 2000.0);
    const auto axisTime = frozenSeconds > 0 ? frozenSeconds : spanSeconds (time);
    const auto xAt = [axisTime] (double seconds) { return x0 + graphWidth * static_cast<float> (seconds / axisTime); };
    const auto firstX = xAt (time / 1000.0);
    const auto mode = static_cast<int> (m.get (params::Id::Mode));

    bool sustaining = false;
    const auto levels = estimateLevels (m, sustaining);
    m.endless = sustaining;
    const auto traceColour = colour (sustaining ? 0xf5a06a : 0x93cbea);
    const auto feedback = m.get (params::Id::Feedback);
    const auto mix = m.get (params::Id::Mix);
    const auto stereo = static_cast<int> (m.get (params::Id::Stereo));
    const auto width = m.get (params::Id::Width) / 100.0;
    const auto base = std::max (3.0f, graphWidth * static_cast<float> (time / 1000.0 / axisTime) * (mode == 4 ? 0.62f : 0.66f));
    const auto visible = std::min (levels.size(), static_cast<std::size_t> (std::max (1.0, std::floor (axisTime * 1000.0 / time + 0.001))));

    g.fillAll (colour (0x191B1D));
    double step = 2;
    for (const auto d : {0.02,0.05,0.1,0.2,0.5,1.0,2.0})
        if (axisTime/d <= 8) { step = d; break; }
    for (int i=0; i*step<=axisTime+1e-6; ++i)
    {
        const auto t = i*step;
        const float x = xAt (t);
        g.setColour (colour (0x2e3235));
        g.fillRect (x-0.5f,36.0f,1.0f,152.0f);
        const auto label = !i ? juce::String ("0") : axisTime<=1 ? juce::String (juce::roundToInt (t*1000))+" ms"
                        : juce::String (t, t==std::floor (t) ? 0 : 1)+" s";
        text (g,label,!i ? x : x>950 ? x-70 : x-35,191,70,20,12,colour (0xa3a9ac),false,
              !i ? juce::Justification::centredLeft : x>950 ? juce::Justification::centredRight : juce::Justification::centred);
    }
    g.setColour (colour (0x5a6165));
    g.fillRect (x0,axisY-0.5f,graphWidth,1.0f);
    text (g,"L",0,axisY-40,18,18,12,colour (0x91999d),false,juce::Justification::centredRight);
    text (g,"R",0,axisY+20,18,18,12,colour (0x91999d),false,juce::Justification::centredRight);
    text (g,"Input",24,9,90,20,13,colour (0xecedea));
    // The meter reports the deeper of the two reductions. Both follow the
    // same detector, so apportion dB by the two depth settings.
    const auto attenuation = [&m] (params::Id id)
    {
        const double depth = std::max (m.get (params::Id::Duck), m.get (params::Id::DuckDry));
        if (depth <= 0 || m.get (params::Id::Bypass) > 0) return 1.0f;
        return static_cast<float> (std::pow (10.0, -0.6 * m.duckDb * m.get (id) / (20 * depth)));
    };
    const auto wet = static_cast<float> (0.4+0.6*std::min (1.0,mix/50)) * attenuation (params::Id::Duck);
    g.setColour (colour (0xecedea).withAlpha (static_cast<float> (0.25+0.75*std::min (1.0,(100-mix)/50)) * attenuation (params::Id::DuckDry)));
    g.fillRect (x0,axisY-halfHeight,2.5f,halfHeight*2);
    g.saveState();
    g.reduceClipRegion (juce::Rectangle<int> (24, 30, 952, 160));
    for (std::size_t r = visible; r > 0; --r)
    {
        const auto k = static_cast<int> (r);
        const auto h = heightFor (levels[r - 1]);
        if (h <= 0.004f) continue;
        const auto age = 1.0f - std::pow (1.0f - 0.42f * static_cast<float> (m.get (params::Id::Wear) / 100.0), static_cast<float> (k));
        const auto wide = base * (mode == 4 ? 1.0f + 0.85f * age : mode == 1 ? 1.0f + 0.12f * age : 1.0f);
        const auto repeatX = xAt (k * time / 1000.0);

        const auto passes = m.get (params::Id::MotionPlace) > 0.5 ? 1 : k;
        const auto motion = static_cast<int> (m.get (params::Id::MotionType));
        const auto lean = outlineLean (m, k);
        for (int channel = 0; channel < 2; ++channel)
        {
            auto gain = 1.0;
            if (stereo == 2) gain = ((k % 2 == 1) == (channel == 0)) ? std::min (1.0, (1.0 + width) / 2.0) : std::min (1.0, std::abs (1.0 - width) / 2.0);
            if (gain < 0.01) continue;
            const auto amp = h * halfHeight * std::max (0.04f, heightFor (gain));
            const auto sign = channel == 0 ? -1.0f : 1.0f;
            const auto offset = stereo == 1 && channel == 1 ? std::max (1.5f, xAt (EchoLoop::kWideDelayMs / 1000) - x0) * static_cast<float> (std::min (1.0, width)) : 0.0f;
            const auto n = std::max (12, static_cast<int> (std::round (std::min (150.0f, wide * 1.5f))));
            juce::Path path;
            path.startNewSubPath (repeatX + offset, axisY + sign);
            float previousY = axisY + sign;
            for (int i = 0; i <= n; ++i)
            {
                const auto u = static_cast<float> (i) / static_cast<float> (n);
                const auto a = outline (m, k, stereo == 1 ? channel : 0, u);
                const auto x = repeatX + offset + wide * u + lean * a * amp * .55f;
                const auto y = axisY + sign * (1.0f + a * amp);
                if (mode == 3 && i > 0) path.lineTo (x, previousY);
                path.lineTo (x, y);
                previousY = y;
            }
            path.lineTo (repeatX + offset + wide, axisY + sign);
            path.closeSubPath();
            const auto cloud = mode == 4 ? age : 0.0f;
            g.setColour (traceColour.withAlpha (wet * (0.34f - 0.16f * cloud)));
            g.fillPath (path);
            if (mode == 4)
            {
                g.setColour (traceColour.withAlpha (wet * (0.35f + 0.5f * cloud)));
                for (int j = 0; j < 20 + juce::roundToInt (90*cloud); ++j)
                {
                    const auto u = random01 (k * 31 + channel, j);
                    const auto a = outline (m, k, channel, u);
                    const auto y = axisY + sign * (2.0f + a * amp * (0.1f + random01 (k * 17 + channel, j + 500)));
                    g.fillRect (repeatX + offset + wide * u, y, 1.5f, 1.5f);
                }
            }
            if (motion == 4)
            {
                juce::Graphics::ScopedSaveState save (g);
                g.reduceClipRegion (path);
                const auto pitch = m.get (params::Id::PitchSemi) + m.get (params::Id::PitchFine) / 100;
                const auto spacing = static_cast<float> (std::clamp (5.5 * std::exp2 (-pitch * passes / 24), 1.7, 24.));
                g.setColour (traceColour.withAlpha (wet * .7f));
                for (float x = repeatX + offset; x < repeatX + offset + wide; x += spacing)
                    g.fillRect (x, axisY - (channel ? 0.f : halfHeight), std::min (1.f, spacing * .4f), halfHeight);
            }
            g.setColour (traceColour.withAlpha (wet * (1.0f - 0.72f * cloud)));
            g.strokePath (path, juce::PathStrokeType (k == 1 ? 1.8f : 1.4f, mode == 3 ? juce::PathStrokeType::mitered : juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        if (hover && m.get (params::Id::MotionType) > 0.0 && graphWidth * time / 1000.0 / axisTime > 22.0f)
            text (g, juce::String (juce::CharPointer_UTF8 ("×")) + (m.get (params::Id::MotionPlace) > 0.5 ? "1" : juce::String (k)), repeatX, 174, 36, 18, 12, colour (0xECEDEA));
    }
    if (m.hot == params::Id::Feedback)
    {
        g.setColour (colour (0xECEDEA).withAlpha (0.85f));
        for (const auto sign : { -1.0f, 1.0f })
        {
            const float dash[] {3,4};
            juce::Point<float> previous;
            for (std::size_t i=0; i<visible; ++i)
            {
                if (levels[i] < .001) break;
                juce::Point<float> next {xAt (static_cast<double> (i+1)*time/1000),
                                         axisY+sign*(1+heightFor (levels[i])*halfHeight)};
                if (i) g.drawDashedLine ({previous,next},dash,2,1.2f);
                previous=next;
            }
        }
    }
    g.restoreState();
    const auto lit = m.handleHot || m.hot == params::Id::Time || m.hot == params::Id::Feedback;
    g.setColour (colour (lit ? 0xecedea : 0x191b1d));
    g.fillEllipse (firstX-4.5f,axisY-4.5f,9,9);
    g.setColour (colour (0xecedea));
    g.drawEllipse (firstX-4.5f,axisY-4.5f,9,9,1.5f);
    juce::String head;
    if (m.handleHot || m.hot == params::Id::Time)
    {
        head = "Time ";
        const auto note = static_cast<std::size_t> (m.get (params::Id::TimeSync));
        if (note) head += juce::String (params::info (params::Id::TimeSync).choices[note].data())
                       + juce::String::fromUTF8 (" · ");
        head += msText (time);
    }
    if (m.handleHot || m.hot == params::Id::Feedback)
    {
        if (head.isNotEmpty()) head += "   ";
        head += "Feedback " + juce::String::fromUTF8 (params::toText (params::info (params::Id::Feedback), feedback).c_str());
    }
    if (m.hot==params::Id::MotionPlace && m.get (params::Id::MotionType)>0)
        head = m.get (params::Id::MotionPlace)>0 ? "Every repeat is changed once" : "Each repeat is changed again";
    if (m.hot==params::Id::Wear) head = "Fifth repeat has been through five times";
    text (g,head,std::clamp (firstX,240.0f,500.0f)-170,9,340,20,13,colour (0xecedea),true,juce::Justification::centred);
    const auto it = std::find_if (levels.begin(),levels.end(),[] (double v) { return v<0.001; });
    const auto seconds = static_cast<double> (it-levels.begin()+1)*time/1000;
    auto label = sustaining ? juce::String ("Sustains itself") : feedback > 100 ? juce::String ("Held back by the filters")
        : it==levels.end() ? juce::String ("Fades very slowly")
        : juce::String::fromUTF8 ("−60 dB after ") + (seconds < 10 ? juce::String (seconds, 1) : juce::String (juce::roundToInt (seconds))) + " s";
    text (g,label,675,9,301,20,13,traceColour,false,juce::Justification::centredRight);
    return firstX;
}
}
