// SPDX-License-Identifier: AGPL-3.0-only
#include "Panel.h"
#include "Labels.h"
#include "ModeIcons.h"
#include "../plugin/Factory.h"

namespace converse::ui
{
namespace
{
const auto white = colour (0xecedea), grey = colour (0xb4b9bb), dimmed = colour (0xa9afb2),
           line = colour (0x50565a), dark = colour (0x222527), blue = colour (0x93cbea),
           orange = colour (0xf5a06a), pale = colour (0xc3c7c8);
constexpr auto centre = juce::Justification::centred;

void box (juce::Graphics& g, Rect r, float radius, juce::Colour fill, juce::Colour edge)
{
    g.setColour (fill);
    g.fillRoundedRectangle (r, radius);
    g.setColour (edge);
    g.drawRoundedRectangle (r.reduced (0.5f), radius, 1);
}

void titleLine (juce::Graphics& g, float x, float y, float w, const char* name)
{
    g.setColour (line);
    g.fillRect (x, y, w, 1.0f);
    text (g, name, x, y + 7, w, 17, 13, dimmed);
}

void dial (juce::Graphics& g, float x, float y, bool large, float n, float zero,
           juce::Colour accent, bool lit)
{
    juce::Graphics::ScopedSaveState save (g);
    const auto scale = large ? 1.0f : 0.5f;
    g.addTransform (juce::AffineTransform::scale (scale).translated (x, y));
    g.setColour (colour (lit ? 0x4a5054 : 0x3a3f42));
    const auto r = large ? 23.0f : 22.0f;
    g.fillEllipse (-r, -r, 2*r, 2*r);
    const auto angle = [] (float p) { return (p - 0.5f) * juce::MathConstants<float>::pi * 1.5f; };
    const auto arc = [&] (float a, float b, juce::Colour ink)
    {
        if (std::abs (a-b) < 0.002f) return;
        juce::Path path;
        path.addCentredArc (0, 0, 30, 30, 0, angle (std::min (a,b)), angle (std::max (a,b)), true);
        g.setColour (ink);
        g.strokePath (path, juce::PathStrokeType (large ? 4.0f : 7.0f));
    };
    arc (0, 1, line);
    arc (zero, n, accent);
    const auto dx = std::sin (angle (n)), dy = -std::cos (angle (n));
    juce::Path pointer;
    pointer.startNewSubPath (9*dx, 9*dy);
    pointer.lineTo (19*dx, 19*dy);
    g.setColour (white);
    g.strokePath (pointer, juce::PathStrokeType (large ? 2.5f : 5.0f, juce::PathStrokeType::curved,
                                                juce::PathStrokeType::rounded));
}

void paragraph (juce::Graphics& g, const juce::String& label, Rect r, float size, juce::Colour ink)
{
    const auto f = font (size);
    juce::String row;
    float y = r.getY();
    for (const auto& word : juce::StringArray::fromTokens (label, " ", ""))
    {
        const auto candidate = row.isEmpty() ? word : row + " " + word;
        if (juce::GlyphArrangement::getStringWidth (f, candidate) > r.getWidth() && y + 35 <= r.getBottom())
        {
            text (g, row, r.getX(), y, r.getWidth(), 18, size, ink);
            row = word;
            y += 18;
        }
        else row = candidate;
    }
    text (g, row, r.getX(), y, r.getWidth(), 18, size, ink);
}
}

Target Panel::hit (juce::Point<float> pt) const
{
    for (auto it = targets.rbegin(); it != targets.rend(); ++it)
        if (it->bounds.contains (pt)) return *it;
    return {};
}

juce::String Panel::value (Id id) const
{
    auto real = m.get (id);
    juce::String prefix;
    if (id == Id::Time || id == Id::MotionRate)
    {
        const auto sync = id == Id::Time ? Id::TimeSync : Id::MotionSync;
        if (const auto index = choice (sync))
        {
            prefix = juce::String (params::info (sync).choices[static_cast<std::size_t> (index)].data()) + juce::String::fromUTF8 (" · ");
            real = id == Id::Time ? m.timeMs() : tempo::noteRateHz (index, m.bpm, 0.02, 12.0);
        }
    }
    return prefix + juce::String::fromUTF8 (params::toText (params::info (id), real).c_str());
}

void Panel::knob (juce::Graphics& g, Id id, float x, float y, float w, bool big, bool dim)
{
    const auto sync = id == Id::Time ? Id::TimeSync : id == Id::MotionRate ? Id::MotionSync : Id::Count;
    const auto index = sync == Id::Count ? 0 : choice (sync);
    const auto& info = params::info (id);
    const auto norm = index ? static_cast<float> (index - 1) / (sync == Id::TimeSync ? 20.0f : 12.0f)
                            : static_cast<float> (params::toNormalized (info, m.get (id)));
    const auto zero = id == Id::Output || id == Id::PitchFine || id == Id::PitchSemi || id == Id::ShiftHz
                    ? static_cast<float> (params::toNormalized (info, 0)) : 0.0f;
    const auto lit = m.hot == id;
    const auto ink = dim ? dimmed : white;
    const auto cx = x + (big ? w/2 : 18), cy = y + (big ? 58 : 18);
    dial (g, cx, cy, big, norm, zero, dim ? dimmed : id == Id::Feedback && m.endless ? orange : blue, lit);
    const auto name = id == Id::Mix && locked ? "Mix • locked" : labels::names[params::index (id)];
    const float left = big ? x : x + 42, width = big ? w : w - 45;
    const auto align = big ? centre : juce::Justification::centredLeft;
    const auto vy = y + (big ? 94 : 18);
    text (g, juce::String::fromUTF8 (name), left, y, width, 18, big ? 14.0f : 13.0f,
          lit ? juce::Colours::white : ink, true, align);
    text (g, value (id), left, vy, width, big ? 20.0f : 18.0f, big ? 15.0f : 13.0f, ink, false, align);
    add ({x, y, w, big ? 114.0f : 36.0f}, Action::dial, id);
    add ({left, vy, width, big ? 20.0f : 18.0f}, Action::value, id);
    if (id == Id::Mix) add ({x, y, w, 18}, Action::mixLock, id);
    if (sync != Id::Count)
    {
        const Rect pill = big ? Rect (cx-24, y+114, 48, 24) : Rect (x + (minimumFont > 14 ? 84 : 76), y, 42, 18);
        box (g, pill, pill.getHeight()/2, index ? white : juce::Colours::transparentBlack, index ? white : line);
        text (g, "Sync", pill.getX()+2, pill.getY(), pill.getWidth()-4, pill.getHeight(), 12,
              index ? dark : grey, false, centre);
        add (pill, Action::sync, id);
    }
}

void Panel::segment (juce::Graphics& g, Id id, Rect r, bool dim)
{
    auto names = params::info (id).choices;
    float total = 0;
    const auto width = [&] (std::size_t i)
    {
        return juce::GlyphArrangement::getStringWidth (font (12, static_cast<int> (i) == choice (id)),
                                                       juce::String (names[i].data()));
    };
    for (std::size_t i=0; i<names.size(); ++i) total += width (i);
    const auto gap = (r.getWidth()-2-total) / static_cast<float> (names.size());
    box (g, r, 4, juce::Colours::transparentBlack, line);
    float x = r.getX()+1;
    for (std::size_t i=0; i<names.size(); ++i)
    {
        const auto w = width (i)+gap;
        const Rect cell (x, r.getY()+1, w, r.getHeight()-2);
        const bool selected = static_cast<int> (i) == choice (id);
        if (selected)
        {
            g.setColour (dim ? dimmed : white);
            g.fillRect (cell);
        }
        text (g, names[i].data(), x+1, cell.getY(), w-2, cell.getHeight(), 12,
              selected ? dark : dim ? dimmed : grey, selected, centre);
        add (cell, Action::choice, id, static_cast<int> (i));
        x += w;
    }
}

void Panel::modes (juce::Graphics& g)
{
    for (int i=0; i<5; ++i)
    {
        const auto x = 24.0f + 70.0f*static_cast<float> (i);
        const bool selected = i == choice (Id::Mode);
        const auto ink = selected ? dark : grey;
        Rect cell (x, 308, 64, 78);
        box (g, cell, 4, selected ? white : juce::Colours::transparentBlack, selected ? white : line);
        juce::Path path;
        for (int k=0; k<2; ++k)
        {
            const auto start = x+7+27*static_cast<float> (k);
            path.startNewSubPath (start, 348);
            for (int j=0; j<=40; ++j)
            {
                const auto px = start + 0.55f*static_cast<float> (j);
                if (i==3 && j) path.lineTo (px, 324+modeY[i][k][j-1]);
                path.lineTo (px, 324+modeY[i][k][j]);
            }
            path.lineTo (start+22, 348);
        }
        g.setColour (ink);
        g.strokePath (path, juce::PathStrokeType (1.4f));
        text (g, params::kModeNames[static_cast<std::size_t> (i)].data(), x+2, 357, 60, 18, 13, ink, selected, centre);
        add (cell, Action::choice, Id::Mode, i);
    }
    paragraph (g, labels::mode[choice (Id::Mode)], {24,394,344,54}, 13, pale);
}

void Panel::header (juce::Graphics& g)
{
    text (g, "Converse", 24, 0, 170, 48, 17, white, true);
    add ({16, 5, 112, 38}, Action::settings);
    box (g, {380,8,240,32}, 4, dark, line);
    text (g, title + (modified ? " *" : ""), 387, 8, 226, 32, 14, white, false, centre);
    add ({380,8,240,32}, Action::browser);
    for (int i=0; i<2; ++i)
    {
        const float side = i ? 1.0f : -1.0f;
        const float x = 500 + side*140;
        g.setColour (grey);
        juce::Path arrow;
        arrow.startNewSubPath (x-2*side, 19);
        arrow.lineTo (x+3*side, 24);
        arrow.lineTo (x-2*side, 29);
        g.strokePath (arrow, juce::PathStrokeType (1.6f));
        add ({x-16,8,32,32}, i ? Action::next : Action::previous);
        const auto cx = i ? 894.0f : 862.0f;
        g.setColour (grey.withAlpha ((i ? canRedo : canUndo) ? 1.0f : 0.4f));
        juce::Path hook;
        hook.startNewSubPath (cx+2*side,28);
        hook.lineTo (cx-3*side,28);
        hook.cubicTo (cx-8*side,28,cx-8*side,21,cx-3*side,21);
        hook.lineTo (cx+5*side,21);
        hook.startNewSubPath (cx+2*side,18);
        hook.lineTo (cx+5*side,21);
        hook.lineTo (cx+2*side,24);
        g.strokePath (hook, juce::PathStrokeType (1.6f));
        add ({cx-16,8,32,32}, i ? Action::redo : Action::undo);
    }
    box (g, {910,8,66,32}, 4, juce::Colours::transparentBlack, line);
    for (int i=0; i<2; ++i)
    {
        const float x = i ? 943.0f : 911.0f;
        const Rect r (x,9,32,30);
        if (slot==i) { g.setColour (white); g.fillRect (r); }
        text (g, i ? "B" : "A", x, 9, 32, 30, 12, slot==i ? dark : grey, slot==i, centre);
        add (r, Action::slot, Id::Count, i);
    }
}

void Panel::presets (juce::Graphics& g)
{
    g.setColour (colour (0x191b1d));
    g.fillRect (0,48,1000,216);
    for (int i=0; i<10; ++i)
    {
        const float x = 24 + 192.8f * static_cast<float> (i/2);
        const float y = i%2 ? 159.0f : 83.0f;
        const auto index = static_cast<std::size_t> (i);
        if (i%2 == 0) text (g, params::kModeNames[index/2].data(), x+12, 59, 150, 21, 13, dimmed);
        const Rect r (x,y,180.8f,72);
        if (factoryIndex == i || (hot.action == Action::preset && hot.option == i))
        {
            g.setColour (colour (0x3a3f42));
            g.fillRoundedRectangle (r, 4);
        }
        text (g, factoryPresets[index].name.data(), x+12, y+5, 157, 21, 14, white, true);
        paragraph (g, labels::descriptions[index], {x+12,y+26,157,40}, 12, grey);
        add (r, Action::preset, Id::Count, i);
    }
    text (g, juce::String::fromUTF8 ("Load…"), 24, 235, 84, 26, 13, white, false, centre);
    text (g, juce::String::fromUTF8 ("Save as…"), 108, 235, 96, 26, 13, white, false, centre);
    add ({24,235,84,26}, Action::load);
    add ({108,235,96,26}, Action::save);
}

void Panel::help (juce::Graphics& g)
{
    g.setColour (dark);
    g.fillRect (0,710,1000,42);
    juce::String name, hint = labels::help[0];
    const auto id = hot.id;
    if (hot.action == Action::handle) { name = "First repeat"; hint = labels::help[1]; }
    else if (hot.action == Action::meter) { name = "Reduction"; hint = labels::help[2]; }
    else if (id == Id::Mode)
    {
        name = params::kModeNames[static_cast<std::size_t> (hot.option)].data();
        hint = labels::mode[hot.option];
    }
    else if (id != Id::Count)
    {
        name = labels::names[params::index (id)];
        hint = labels::hints[params::index (id)];
        if (id >= Id::Drive && id <= Id::Wobble)
        {
            const auto mode = choice (Id::Mode);
            hint = labels::character[5*(static_cast<int> (id)-static_cast<int> (Id::Drive))+mode];
            hint = juce::String (params::kModeNames[static_cast<std::size_t> (mode)].data()) + ": "
                 + hint.substring (0,1).toLowerCase() + hint.substring (1) + " 0 % removes it.";
        }
    }
    const auto w = name.isEmpty() ? 0.0f : juce::GlyphArrangement::getStringWidth (font (14,true), name) + 12;
    if (w>0) text (g,name,24,710,w,42,14,white,true);
    text (g,hint,24+w,710,952-w,42,14,pale);
}

void Panel::paint (juce::Graphics& g)
{
    targets.clear();
    g.fillAll (colour (0x2a2d2f));
    header (g);
    m.hot = hot.id;
    m.handleHot = hot.action == Action::handle;
    {
        juce::Graphics::ScopedSaveState save (g);
        g.addTransform (juce::AffineTransform::translation (0,48));
        g.reduceClipRegion (0,0,1000,216);
        const float x = drawGraph (g,m,m.hot==Id::MotionPlace || m.hot==Id::MotionType,frozen);
        if (! browser) add ({std::min (976.0f,x)-22,92,44,136}, Action::handle);
    }
    if (browser) presets (g);
    titleLine (g,24,276,344,"Mode");
    titleLine (g,384,276,240,"Echo");
    titleLine (g,640,276,112,"Blend");
    titleLine (g,768,276,208,"Stereo and level");
    titleLine (g,24,456,568,"Character");
    titleLine (g,608,456,368,"Loop filters");
    titleLine (g,24,540,952,"Motion");
    titleLine (g,24,624,952,"Ducking");
    modes (g);
    knob (g,Id::Time,384,308,120,true);
    knob (g,Id::Feedback,504,308,120,true);
    knob (g,Id::Mix,640,308,112,true);
    segment (g,Id::Stereo,{768,308,208,28});
    knob (g,Id::Width,768,364,104);
    knob (g,Id::Output,872,364,104);
    knob (g,Id::Drive,24,488,189);
    knob (g,Id::Wear,213,488,189);
    knob (g,Id::Wobble,402,488,189);
    knob (g,Id::LowCut,608,488,184);
    knob (g,Id::HighCut,792,488,184);

    const int motion = choice (Id::MotionType);
    if (motion) lastMotion = motion;
    segment (g,Id::MotionType,{24,576,276,28});
    segment (g,Id::MotionPlace,{314,576,112,28},!motion);
    constexpr Id cells[][3] {{Id::MotionRate,Id::PhaserDepth,Id::PhaserRes},
                             {Id::MotionRate,Id::FilterFreq,Id::FilterRes},
                             {Id::MotionRate,Id::ShiftHz,Id::ShiftDepth},
                             {Id::PitchFine,Id::PitchSemi,Id::PitchGrain}};
    const auto& row = cells[lastMotion-1];
    knob (g,row[0],440,572,144,false,!motion);
    knob (g,row[1],598,572,118,false,!motion);
    knob (g,row[2],730,572,122,false,!motion);
    text (g,"Type",866,572,110,18,13,motion==2 ? white : dimmed,true);
    segment (g,Id::FilterType,{866,590,110,18},motion!=2);
    const bool off = m.get (Id::Duck)==0 && m.get (Id::DuckDry)==0;
    knob (g,Id::Duck,24,656,156);
    knob (g,Id::DuckDry,180,656,156);
    text (g,"Source",336,656,146,18,13,off ? dimmed : white,true);
    segment (g,Id::DuckSource,{336,674,146,18},off);
    knob (g,Id::DuckThreshold,508,656,156,false,off);
    knob (g,Id::DuckRelease,664,656,156,false,off);
    text (g,"Reduction",820,656,156,18,13,off ? dimmed : white,true);
    g.setColour (line);
    g.fillRect (820,680,96,6);
    g.setColour (blue);
    g.fillRect (820.0f,680.0f,std::min (96.0f,m.duckDb*4),6.0f);
    const auto db = juce::roundToInt (m.duckDb);
    text (g,(db ? juce::String::fromUTF8 ("−") : juce::String()) + juce::String (db) + " dB",
          924,674,52,18,13,off ? dimmed : white);
    add ({820,656,156,36},Action::meter);
    help (g);
    if (focus.action!=Action::none)
    {
        g.setColour (white);
        g.drawRoundedRectangle (focus.bounds.reduced (1), 3, 1.5f);
    }
}
}
