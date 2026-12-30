// SPDX-License-Identifier: AGPL-3.0-only
#include "SessionEditor.h"
#include "Factory.h"

namespace converse
{
using ui::Id;
using ui::Action;

SessionEditor::SessionEditor (Processor& owner)
    : juce::AudioProcessorEditor (owner), ownerProcessor (owner), gestures (owner)
{
    setOpaque (true);
    setWantsKeyboardFocus (true);
    setResizable (true, false);
    setResizeLimits (750, 564, 2000, 1504);
    getConstrainer()->setFixedAspectRatio (1000.0 / 752);
    setSize (1000, 752);
    addChildComponent (entry);
    entry.onReturnKey = [this] { finish (true); };
    entry.onEscapeKey = [this] { finish (false); };
    entry.onFocusLost = [this] { finish (true); };
    startTimerHz (30);
}

SessionEditor::~SessionEditor()
{
    stopTimer();
    finish (false);
}

float SessionEditor::zoom() const
{
    return std::min (static_cast<float> (getWidth()) / 1000, static_cast<float> (getHeight()) / 752);
}

void SessionEditor::refresh()
{
    panel.browser = false;
    panel.focus = {};
    repaint();
}

void SessionEditor::timerCallback()
{
    const auto& p = ownerProcessor.getParameters();
    for (int i = 0; i < p.size(); ++i)
    {
        auto* param = static_cast<juce::RangedAudioParameter*> (p[i]);
        if (panel.m.values[static_cast<std::size_t> (i)] != param->convertFrom0to1 (param->getValue()))
            return repaint();
    }
    if (panel.m.sampleRate != ownerProcessor.displayRate() || panel.m.bpm != ownerProcessor.displayTempo() || panel.m.duckDb != ownerProcessor.displayReduction()
        || panel.canUndo != ownerProcessor.canUndo() || panel.canRedo != ownerProcessor.canRedo()
        || panel.locked != ownerProcessor.mixLocked() || panel.slot != ownerProcessor.activeSlot()
        || panel.title != ownerProcessor.presetName())
        repaint();
}

void SessionEditor::paint (juce::Graphics& g)
{
    const auto& p = ownerProcessor.getParameters();
    for (int i = 0; i < p.size(); ++i)
    {
        auto* param = static_cast<juce::RangedAudioParameter*> (p[i]);
        panel.m.values.at (static_cast<std::size_t> (i)) = param->convertFrom0to1 (param->getValue());
    }
    panel.m.sampleRate = ownerProcessor.displayRate();
    panel.m.bpm = ownerProcessor.displayTempo();
    panel.m.duckDb = ownerProcessor.displayReduction();
    panel.title = ownerProcessor.presetName();
    panel.slot = ownerProcessor.activeSlot();
    panel.locked = ownerProcessor.mixLocked();
    panel.canUndo = ownerProcessor.canUndo();
    panel.canRedo = ownerProcessor.canRedo();
    panel.factoryIndex = -1;
    for (std::size_t i = 0; i < factoryPresets.size(); ++i)
        if (panel.title == factoryPresets[i].name.data())
            panel.factoryIndex = static_cast<int> (i);
    panel.modified = false;
    if (panel.factoryIndex >= 0)
    {
        const auto& preset = factoryPresets[static_cast<std::size_t> (panel.factoryIndex)];
        for (int i = 0; i < p.size(); ++i)
        {
            const auto id = static_cast<Id> (i);
            if (id == Id::Bypass || (id == Id::Mix && panel.locked)) continue;
            auto* param = static_cast<juce::RangedAudioParameter*> (p[i]);
            const auto expected = param->convertTo0to1 (preset.values[params::index (id)]);
            if (std::abs (expected - param->getValue()) > 1.e-6f)
            {
                panel.modified = true;
                break;
            }
        }
    }
    const auto scale = zoom();
    if (scale <= 0) return;
    g.addTransform (juce::AffineTransform::scale (scale));
    juce::ScopedValueSetter<float> floorSize (ui::minimumFont, 12.0f / scale);
    panel.paint (g);
}

int SessionEditor::nearest (bool time, double value) const
{
    double best = 1.0e9;
    int result = 1;
    for (int i = 1; i <= (time ? 21 : 13); ++i)
    {
        const auto duration = tempo::noteDuration (i, panel.m.bpm, 20, 2000);
        const double rate = panel.m.bpm / (60 * tempo::beatsAt (tempo::kMotionSyncBeats, i));
        const auto distance = std::abs (std::log ((time ? duration.ms : tempo::noteRateHz (i, panel.m.bpm, .02, 12)) / value))
                            + ((time ? duration.halvings != 0 : rate < .02 || rate > 12) ? 100 : 0);
        if (distance < best) { best = distance; result = i; }
    }
    return result;
}

void SessionEditor::finish (bool commit)
{
    const auto id = std::exchange (editing, Id::Count);
    if (id == Id::Count) return;
    if (commit) gestures.enter (id, entry.getText());
    entry.setVisible (false);
    repaint();
}

void SessionEditor::activate (ui::Target t)
{
    const auto id = t.id;
    switch (t.action)
    {
        case Action::dial:
        case Action::value:
            editing = id;
            entry.setBounds (t.bounds.withSizeKeepingCentre (105, 26).toFloat().transformedBy (
                juce::AffineTransform::scale (zoom())).toNearestInt().constrainedWithin (getLocalBounds()));
            entry.setFont (ui::font (std::max (12.f, 14 * zoom())));
            entry.setText (panel.value (id).upToFirstOccurrenceOf (" ", false, false), false);
            entry.setVisible (true);
            entry.grabKeyboardFocus();
            entry.selectAll();
            break;
        case Action::choice: gestures.set (id, t.option); break;
        case Action::sync:
        {
            const auto sync = id == Id::Time ? Id::TimeSync : Id::MotionSync;
            gestures.set (sync, panel.choice (sync) ? 0 : nearest (id == Id::Time, panel.m.get (id)));
            break;
        }
        case Action::mixLock: ownerProcessor.setMixLocked (! panel.locked); break;
        case Action::browser: panel.browser = ! panel.browser; break;
        case Action::previous: ownerProcessor.loadFactory ((std::max (0, panel.factoryIndex) + 9) % 10); refresh(); break;
        case Action::next: ownerProcessor.loadFactory ((panel.factoryIndex + 1) % 10); refresh(); break;
        case Action::preset: ownerProcessor.loadFactory (t.option); refresh(); break;
        case Action::load: choosePresetToLoad(); refresh(); break;
        case Action::save: choosePresetToSave(); refresh(); break;
        case Action::slot: ownerProcessor.selectSlot (t.option); break;
        case Action::undo: ownerProcessor.undo(); break;
        case Action::redo: ownerProcessor.redo(); break;
        case Action::bypass: gestures.set (Id::Bypass, 1 - panel.choice (Id::Bypass)); break;
        default: break;
    }
    repaint();
}

void SessionEditor::mouseMove (const juce::MouseEvent& e)
{
    const auto t = panel.hit (e.position / zoom());
    if (t == panel.hot) return;
    panel.hot = t;
    setMouseCursor (t.action == Action::dial ? juce::MouseCursor::UpDownResizeCursor :
                    t.action == Action::none ? juce::MouseCursor::NormalCursor : juce::MouseCursor::PointingHandCursor);
    repaint();
}

void SessionEditor::mouseExit (const juce::MouseEvent&) { panel.hot = {}; repaint(); }

void SessionEditor::mouseDown (const juce::MouseEvent& e)
{
    finish (true);
    gestures.end();
    panel.focus = pressed = {};
    if (e.mods.isPopupMenu())
    {
        juce::PopupMenu menu;
        menu.addItem (1, "Bypass", true, panel.choice (Id::Bypass) != 0);
        for (int i = 75; i <= 200; i += 25)
            menu.addItem (i, juce::String (i) + "%", true, juce::roundToInt (zoom() * 100) == i);
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this),
            [safe = juce::Component::SafePointer<SessionEditor> (this)] (int item)
            {
                if (safe == nullptr || ! item) return;
                if (item == 1) safe->gestures.set (Id::Bypass, 1 - safe->panel.choice (Id::Bypass));
                else safe->setSize (item * 10, item * 752 / 100);
            });
        return;
    }
    pressed = panel.hit (e.position / zoom());
    axis = 0;
    if (pressed.action == Action::dial || pressed.action == Action::handle)
    {
        if (e.getNumberOfClicks() > 1)
        {
            gestures.reset (pressed.action == Action::handle ? Id::Time : pressed.id);
            pressed = {};
        }
        else
        {
            initialTime = panel.m.timeMs();
            if (pressed.action == Action::handle || pressed.id == Id::Time)
                panel.frozen = ui::spanSeconds (initialTime);
            if (pressed.action == Action::dial) gestures.begin (pressed.id);
        }
    }
    else activate (pressed);
    repaint();
}

void SessionEditor::mouseDrag (const juce::MouseEvent& e)
{
    const auto d = e.getOffsetFromDragStart().toFloat() / zoom();
    if (pressed.action == Action::handle)
    {
        if (! axis)
        {
            if (d.getDistanceFromOrigin() < 4) return;
            axis = std::abs (d.x) > std::abs (d.y) ? 1 : 2;
            panel.hot = { Action::dial, axis == 1 ? Id::Time : Id::Feedback, 0, pressed.bounds };
            gestures.begin (panel.hot.id);
        }
        if (axis == 1)
        {
            const auto ms = std::clamp (initialTime + d.x * panel.frozen * (e.mods.isShiftDown() ? 150 : 1000) / 952, 20., 2000.);
            gestures.update (panel.choice (Id::TimeSync) ? nearest (true, ms) : ms);
        }
        else gestures.drag (-d.y, e.mods.isShiftDown());
    }
    else if (pressed.action == Action::dial) gestures.drag (-d.y, e.mods.isShiftDown());
    repaint();
}

void SessionEditor::mouseUp (const juce::MouseEvent& e)
{
    gestures.end();
    panel.frozen = 0;
    panel.hot = panel.hit (e.position / zoom());
    pressed = {};
    repaint();
}

void SessionEditor::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (pressed.action != Action::none) return;
    const auto t = panel.hit (e.position / zoom());
    if ((t.action == Action::dial || t.action == Action::value) && w.deltaY != 0)
        gestures.nudge (t.id, w.deltaY > 0 ? 1 : -1, e.mods.isShiftDown());
}

bool SessionEditor::keyPressed (const juce::KeyPress& k)
{
    using Key = juce::KeyPress;
    const auto code = k.getKeyCode();
    const auto shift = k.getModifiers().isShiftDown();
    if (code == Key::escapeKey) { refresh(); return true; }
    if (k.getModifiers().isCommandDown() && code == 'Z')
    {
        gestures.end();
        return shift ? ownerProcessor.redo() : ownerProcessor.undo();
    }
    auto& t = panel.focus;
    if (code == Key::tabKey && ! panel.targets.empty())
    {
        const auto& a = panel.targets;
        auto it = std::find (a.begin(), a.end(), t);
        if (shift) it = (it == a.begin() ? a.end() : it) - 1;
        else if (it == a.end() || ++it == a.end()) it = a.begin();
        panel.hot = t = *it;
        repaint();
        return true;
    }
    if (t.action == Action::none) return false;
    if (code == Key::returnKey || code == Key::spaceKey) { activate (t); return true; }
    if (t.action == Action::handle)
    {
        if (code == Key::leftKey || code == Key::rightKey)
            gestures.nudge (Id::Time, code == Key::rightKey ? 1 : -1, shift);
        else if (code == Key::upKey || code == Key::downKey)
            gestures.nudge (Id::Feedback, code == Key::upKey ? 1 : -1, shift);
        else return false;
        return true;
    }
    if (t.id == Id::Mix && code == 'L')
    {
        ownerProcessor.setMixLocked (! panel.locked);
        repaint();
        return true;
    }
    if (t.id == Id::Count) return false;
    if (code == Key::homeKey || code == Key::endKey) gestures.edge (t.id, code == Key::endKey);
    else if (code == Key::upKey || code == Key::rightKey || code == Key::pageUpKey)
        gestures.nudge (t.id, code == Key::pageUpKey ? 10 : 1, shift);
    else if (code == Key::downKey || code == Key::leftKey || code == Key::pageDownKey)
        gestures.nudge (t.id, code == Key::pageDownKey ? -10 : -1, shift);
    else return false;
    return true;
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
