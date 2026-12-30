// SPDX-License-Identifier: AGPL-3.0-only
#include "Design.h"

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
constexpr float pi = 3.14159265358979323846f;

double value (const Model& m, params::Id id) { return m.get (id); }
float clamp01 (float v) { return std::clamp (v, 0.0f, 1.0f); }
float smooth (float a, float b, float x)
{
    const auto t = clamp01 ((x - a) / (b - a));
    return t * t * (3.0f - 2.0f * t);
}
float heightFor (double level)
{
    if (level <= 0.001) return 0.0f;
    return clamp01 (static_cast<float> (1.0 + 20.0 * std::log10 (level) / 48.0));
}
float random01 (int k, int j)
{
    auto x = (static_cast<std::uint32_t> (k)*374761393u + static_cast<std::uint32_t> (j)*668265263u)*1274126177u;
    x = (x ^ (x >> 13))*1274126177u;
    return static_cast<float> (x ^ (x >> 16)) / 4294967296.0f;
}
juce::String msText (double ms)
{
    if (ms >= 1000.0) return juce::String (ms / 1000.0, 2) + " s";
    return juce::String (ms < 100.0 ? ms : std::round (ms), ms < 100.0 ? 1 : 0) + " ms";
}
float outline (const Model& m, int repeat, int channel, float u)
{
    const auto mode = static_cast<int> (value (m, params::Id::Mode));
    const float wear = static_cast<float> (value (m, params::Id::Wear) / 100.0);
    const float drive = static_cast<float> (value (m, params::Id::Drive) / 100.0);
    const float wobble = static_cast<float> (value (m, params::Id::Wobble) / 100.0);
    const float age = 1.0f - std::pow (1.0f - 0.42f * wear, static_cast<float> (repeat));
    float v = u;
    if (mode == 3)
    {
        const auto n = std::max (4, static_cast<int> (std::round (26.0 * std::pow (1.0 - 0.8 * age, 1.15))));
        v = (std::floor (u * static_cast<float> (n)) + 0.5f) / static_cast<float> (n);
    }
    auto pluck = [] (float x) {
        return std::min (1.0f, x / 0.045f) * (std::exp (-2.1f * x) * (0.86f + 0.14f * std::cos (x * 31.0f)) + 0.02f) * smooth (0.0f, 0.12f, 1.0f - x);
    };
    float a = pluck (v);
    if (mode == 0) a *= 1.0f - 0.25f * age * (1.0f - u);
    if (mode == 1)
    {
        const auto mix = 0.55f + 0.45f * age;
        a = a * (1.0f - mix) + mix * 0.92f * std::pow (std::max (0.0f, std::sin (pi * clamp01 (v))), 0.8f);
    }
    if (mode == 2)
    {
        const auto s = 0.18f + 0.12f * age;
        a = smooth (0.0f, s, v) * std::exp (-1.5f * v) * 1.1f * smooth (0.0f, 0.25f, 1.0f - v);
        a *= 1.0f + (0.10f + 0.42f * age) * (0.35f + 0.65f * wobble) * std::sin (2.0f * pi * (v * (4.2f + random01 (repeat, channel)) + random01 (repeat, 7 + channel)));
        const auto cut = 0.3f + 0.5f * random01 (repeat, 3);
        a *= 1.0f - 0.75f * smooth (0.25f, 1.0f, age) * std::exp (-std::pow ((v - cut) / 0.05f, 2.0f));
    }
    if (mode == 3)
    {
        const auto q = std::max (3.0f, std::round (14.0f * (1.0f - 0.82f * age)));
        a = std::ceil (a * q - 0.35f) / q;
    }
    if (mode == 4)
    {
        const auto s = 0.17f + 0.05f * age;
        a = a * std::pow (1.0f - age, 1.6f) * 0.9f + (0.15f + 0.85f * age) * (1.0f - 0.42f * age) * std::exp (-std::pow ((v - 0.34f) / (s * 1.35f), 2.0f));
    }
    if (mode != 2 && mode != 3)
        a *= 1.0f + 0.10f * wobble * std::sin (2.0f * pi * (3.0f * v + (mode == 1 ? 0.25f : random01 (repeat, 1))));
    if (drive > 0.0f) a = std::tanh (a * (1.0f + 2.6f * drive)) / std::tanh (1.0f + 2.6f * drive);

    const auto motion = static_cast<int> (value (m, params::Id::MotionType));
    if (motion == 1)
    {
        const auto n = value (m, params::Id::MotionPlace) > 0.5 ? 1.0 : static_cast<double> (repeat);
        const auto depth = 1.0 - std::pow (1.0 - 0.5 * value (m, params::Id::PhaserDepth) / 100.0, n);
        const auto spread = 0.075 - 0.035 * value (m, params::Id::PhaserRes) / 100.0;
        for (const auto centre : { 0.2, 0.46, 0.72 }) a *= static_cast<float> (1.0 - depth * std::exp (-std::pow ((v - centre - 0.05 * std::sin (n * 0.8)) / spread, 2.0)));
    }
    if (motion == 2)
    {
        const auto n = value (m, params::Id::MotionPlace) > 0.5 ? 1.0 : static_cast<double> (repeat);
        const auto depth = 1.0 - std::pow (0.62, n);
        const auto centre = 0.2 + 0.45 * clamp01 (static_cast<float> (std::log (value (m, params::Id::FilterFreq) / 80.0) / std::log (100.0)));
        const auto res = value (m, params::Id::FilterRes) / 100.0;
        const auto spread = 0.3 - 0.16 * res;
        const auto type = static_cast<int> (value (m, params::Id::FilterType));
        if (type == 0) a *= 1.0f - static_cast<float> (depth * smooth (static_cast<float> (centre), static_cast<float> (centre + 0.3), v) * 0.95);
        if (type == 1) a *= 1.0f - static_cast<float> (depth * (1.0 - std::exp (-std::pow ((v - centre) / spread, 2.0))));
        if (type == 2) a *= 1.0f - static_cast<float> (depth * std::exp (-std::pow ((v - centre) / (spread * 0.6), 2.0)));
    }
    return std::clamp (a, 0.0f, 1.05f);
}

std::array<double, 400> estimateLevels (const Model& m, bool& sustaining)
{
    const auto mode = static_cast<int> (value (m, params::Id::Mode));
    const auto feedback = value (m, params::Id::Feedback) / 100.0;
    const auto wear = value (m, params::Id::Wear) / 100.0;
    const auto low = value (m, params::Id::LowCut);
    const auto high = value (m, params::Id::HighCut);
    double peak = 0.0;
    std::array<double, 28> bands {}, weights {};
    double total = 0;
    for (std::size_t i = 0; i < bands.size(); ++i)
    {
        const auto f = 40.0 * std::pow (400.0, static_cast<double> (i) / 27.0);
        double h = 1.0;
        if (mode == 0) h = 1.0 / std::sqrt (1.0 + std::pow (f / (40000.0 * std::pow (4500.0 / 40000.0, wear)), 2.0));
        if (mode == 1) h = std::pow (1.0 / std::sqrt (1.0 + std::pow (f / (7000.0 * std::pow (1500.0 / 7000.0, wear)), 8.0)), 1.0);
        if (mode == 2) h = 1.0 / std::sqrt (1.0 + std::pow (f / (14000.0 * std::pow (2800.0 / 14000.0, wear)), 4.0));
        if (mode == 3) h = 1.0 / std::sqrt (1.0 + std::pow (f / (15000.0 * std::pow (2200.0 / 15000.0, wear)), 12.0));
        if (mode == 4) h = 1.0 / std::sqrt (1.0 + std::pow (f / 14000.0, 2.0));
        if (mode == 0) h /= std::hypot (1.0, 10*std::pow (22.0, wear)/f);
        if (mode == 1) h /= std::hypot (1.0, 30/f);
        if (mode == 2) h /= std::hypot (1.0, 25*std::pow (4.4, wear)/f);
        peak = std::max (peak,h);
        weights[i] = 1/(1+f/300);
        total += weights[i];
        if (low >= 21.0) h *= 1.0 / std::sqrt (1.0 + std::pow (low / f, 4.0));
        if (high <= 19500.0) h *= 1.0 / std::sqrt (1.0 + std::pow (f / high, 4.0));
        bands[i] = h;

    }
    for (auto& h : bands) h = peak > 0.0 ? h / peak : 0.0;
    // Exponential per-pass envelope estimate matching the mockup's 28-band model.
    std::array<double, 400> levels {};
    for (auto& level : levels)
    {
        double energy = 0;
        for (std::size_t i=0; i<bands.size(); ++i)
        {
            const auto term = weights[i]*bands[i]*bands[i];
            energy += term;
            weights[i] = term*feedback*feedback;
        }
        level = std::min (1.0,std::sqrt (energy/total));
        if (level < 0.001) break;
    }
    sustaining = feedback * *std::max_element (bands.begin(),bands.end()) >= 1;
    return levels;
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
    const auto mode = static_cast<int> (value (m, params::Id::Mode));

    bool sustaining = false;
    const auto levels = estimateLevels (m, sustaining);
    m.endless = sustaining;
    const auto traceColour = colour (sustaining ? 0xf5a06a : 0x93cbea);
    const auto feedback = value (m, params::Id::Feedback);
    const auto mix = value (m, params::Id::Mix);
    const auto stereo = static_cast<int> (value (m, params::Id::Stereo));
    const auto width = value (m, params::Id::Width) / 100.0;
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
    const auto wet = static_cast<float> (0.4+0.6*std::min (1.0,mix/50));
    g.setColour (colour (0xecedea).withAlpha (static_cast<float> (0.25+0.75*std::min (1.0,(100-mix)/50))));
    g.fillRect (x0,axisY-halfHeight,2.5f,halfHeight*2);
    g.saveState();
    g.reduceClipRegion (juce::Rectangle<int> (24, 30, 952, 160));
    for (std::size_t r = visible; r > 0; --r)
    {
        const auto k = static_cast<int> (r);
        const auto h = heightFor (levels[r - 1]);
        if (h <= 0.004f) continue;
        const auto age = 1.0f - std::pow (1.0f - 0.42f * static_cast<float> (value (m, params::Id::Wear) / 100.0), static_cast<float> (k));
        const auto wide = base * (mode == 4 ? 1.0f + 0.85f * age : mode == 1 ? 1.0f + 0.12f * age : 1.0f);
        const auto repeatX = xAt (k * time / 1000.0);
        const auto amp = h * halfHeight;
        const auto passes = m.get (params::Id::MotionPlace) > 0.5 ? 1 : k;
        const auto motion = static_cast<int> (m.get (params::Id::MotionType));
        const auto lean = motion == 3 ? static_cast<float> (std::clamp (
            std::cbrt (m.get (params::Id::ShiftHz) / 1000) * passes * .42, -1.5, 1.5)) : 0.f;
        for (int channel = 0; channel < 2; ++channel)
        {
            auto gain = 1.0;
            if (stereo == 2) gain = ((k % 2 == 1) == (channel == 0)) ? std::min (1.0, (1.0 + width) / 2.0) : std::min (1.0, std::abs (1.0 - width) / 2.0);
            if (gain < 0.01) continue;
            const auto sign = channel == 0 ? -1.0f : 1.0f;
            const auto offset = stereo == 1 && channel == 1 ? std::max (1.5f, xAt (0.011) - x0) * static_cast<float> (std::min (1.0, width)) : 0.0f;
            const auto n = std::max (12, static_cast<int> (std::round (std::min (150.0f, wide * 1.5f))));
            juce::Path path;
            path.startNewSubPath (repeatX + offset, axisY + sign);
            juce::Array<juce::Point<float>> points;
            for (int i = 0; i <= n; ++i)
            {
                const auto u = static_cast<float> (i) / static_cast<float> (n);
                const auto a = outline (m, k, stereo == 1 ? channel : 0, u);
                points.add ({ repeatX + offset + wide * u + lean * a * amp * .55f, axisY + sign * (1.0f + a * amp * std::max (0.04f, heightFor (gain))) });
            }
            for (int i = 0; i < points.size(); ++i)
            {
                if (mode == 3 && i > 0) path.lineTo (points.getReference (i).x, points.getReference (i - 1).y);
                path.lineTo (points.getReference (i));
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
            g.strokePath (path, juce::PathStrokeType (k == 1 ? 1.8f : 1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        if (hover && value (m, params::Id::MotionType) > 0.0 && graphWidth * time / 1000.0 / axisTime > 22.0f)
            text (g, juce::String (juce::CharPointer_UTF8 ("×")) + (value (m, params::Id::MotionPlace) > 0.5 ? "1" : juce::String (k)), repeatX, 174, 36, 18, 12, colour (0xECEDEA));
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
    if (lit)
        head = "Time " + msText (time) + "   Feedback " + juce::String (feedback, feedback > 80 ? 1 : 0) + " %";
    if (m.hot==params::Id::MotionPlace && m.get (params::Id::MotionType)>0)
        head = m.get (params::Id::MotionPlace)>0 ? "Every repeat is changed once" : "Each repeat is changed again";
    if (m.hot==params::Id::Wear) head = "Fifth repeat has been through five times";
    text (g,head,std::clamp (firstX,240.0f,500.0f)-170,9,340,20,13,colour (0xecedea),true,juce::Justification::centred);
    const auto it = std::find_if (levels.begin(),levels.end(),[] (double v) { return v<0.001; });
    const auto seconds = static_cast<double> (it-levels.begin()+1)*time/1000;
    auto label = sustaining ? juce::String ("Sustains itself") : feedback > 100 ? juce::String ("Held back by the filters")
        : it==levels.end() ? juce::String ("Fades very slowly")
        : juce::String::fromUTF8 ("−60 dB after ") + juce::String (seconds,seconds<10 ? 1 : 0) + " s";
    text (g,label,675,9,301,20,13,traceColour,false,juce::Justification::centredRight);
    return firstX;
}
}
