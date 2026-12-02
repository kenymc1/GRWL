#include "PresetBar.h"
#include "../PluginProcessor.h"

namespace toxn::ui
{
PresetBar::PresetBar (ToxnAudioProcessor& p) : proc (p)
{
    for (juce::TextButton* b : std::initializer_list<juce::TextButton*> { &prev, &next, &saveButton, &roll, &copy, &undo, &redo })
    {
        styleChip (*b, 9.5f, false);
        addAndMakeVisible (b);
    }
    prev.onClick = [this] { proc.stepPreset (-1); refresh(); };
    next.onClick = [this] { proc.stepPreset (1); refresh(); };
    saveButton.onClick = [this] { save(); };
    roll.getProperties().set ("iconPad", 26);
    undo.getProperties().set ("iconPad", 20);
    redo.getProperties().set ("iconPad", 20);
    roll.onClick = [this]
    {
        if (roll.lastMods.isPopupMenu()) { randomMenu(); return; }
        proc.randomPatch (0);
        refresh();
    };
    copy.onClick = [this] { copyMenu(); };
    undo.onClick = [this] { proc.undo(); refresh(); };
    redo.onClick = [this] { proc.redo(); refresh(); };
    prev.setTooltip ("Previous preset.");
    next.setTooltip ("Next preset.");
    saveButton.setTooltip ("Save these settings as your own preset.");
    roll.setTooltip ("RANDOM: a fresh tearout patch, built from scratch in time with your track. Press again for another, UNDO to go back. "
                     "Right-click for a clean 808, or to vary a factory preset.");
    copy.setTooltip ("Copy this snapshot to another letter.");
    undo.setTooltip ("Undo the last change.");
    redo.setTooltip ("Redo what you undid.");
    name.setTooltip ("Click to pick a preset.");
    addAndMakeVisible (name);

    const char* letters[] = { "A", "B", "C", "D" };
    for (int i = 0; i < 4; ++i)
    {
        auto& b = snaps[(size_t) i];
        b.setButtonText (letters[i]);
        b.setClickingTogglesState (false);
        styleChip (b, 11.0f, false);
        b.setTooltip ("Snapshot " + juce::String (letters[i]) + ": four sets of settings to flip between. Changes are kept in the one you are on.");
        b.onClick = [this, i] { proc.selectSnapshot (i); refresh(); };
        addAndMakeVisible (b);
    }
    refresh();
}

void PresetBar::resized()
{
    prev.setBounds (0, 0, 22, 24);
    name.setBounds (26, 0, 276, 24);
    next.setBounds (306, 0, 22, 24);
    saveButton.setBounds (334, 0, 48, 24);
    roll.setBounds (388, 0, 88, 24);
    for (int i = 0; i < 4; ++i) snaps[(size_t) i].setBounds (592 + i * 32, 0, 28, 24);
    copy.setBounds (722, 0, 46, 24);
    undo.setBounds (852, 0, 56, 24);
    redo.setBounds (912, 0, 56, 24);
}

void PresetBar::randomMenu()
{
    juce::PopupMenu m;
    m.addItem (1, "Fresh tearout patch");
    m.addItem (2, "Fresh clean 808");
    m.addItem (3, "Vary a factory preset");
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&roll), [this] (int r)
    {
        if (r == 1) proc.randomPatch (0);
        else if (r == 2) proc.randomPatch (1);
        else if (r == 3) proc.rollPreset();
        refresh();
    });
}

void PresetBar::refresh()
{
    const auto n = proc.getPresetName(), t = proc.getPresetTag();
    if (n != shownName || t != shownTag) { shownName = n; shownTag = t; name.repaint(); }
    int data = 0;
    for (int i = 0; i < 4; ++i) if (proc.snapshotHasData (i)) data |= 1 << i;
    const int a = proc.getActiveSnapshot();
    if (a != shownSnap || data != shownData)
    {
        shownSnap = a; shownData = data;
        for (int i = 0; i < 4; ++i)
        {
            snaps[(size_t) i].setToggleState (i == a, juce::dontSendNotification);
            snaps[(size_t) i].setAlpha ((data >> i) & 1 || i == a ? 1.0f : 0.6f);
        }
    }
    undo.setEnabled (proc.canUndo());
    redo.setEnabled (proc.canRedo());
}

void PresetBar::paint (juce::Graphics& g)
{
    text (g, 584.0f, 7.0f, "SNAPSHOTS", col::muted, 7.5f, W::bold, 1, 0.8f);
}

void PresetBar::paintOverChildren (juce::Graphics& g)
{
    // a dot on each snapshot letter that holds settings
    const auto& t = themeOf (*this);
    for (int i = 0; i < 4; ++i)
        if (i != shownSnap && ((shownData >> i) & 1))
        {
            const auto b = snaps[(size_t) i].getBounds().toFloat();
            g.setColour (t.acc);
            g.fillEllipse (b.getRight() - 7.0f, b.getY() + 4.0f, 3.5f, 3.5f);
        }
    for (int i = 0; i < 2; ++i)
    {
        const auto b = (i == 0 ? prev : next).getBounds().toFloat();
        const float cx = b.getCentreX(), cy = b.getCentreY(), k = i == 0 ? -1.0f : 1.0f;
        juce::Path tri; tri.addTriangle (cx - k * 2.5f, cy - 3.6f, cx - k * 2.5f, cy + 3.6f, cx + k * 3.2f, cy);
        g.setColour (juce::Colour (190, 190, 200)); g.fillPath (tri);
    }
    // the dice on RANDOM and the arrows on UNDO and REDO
    const auto rb = roll.getBounds().toFloat();
    const juce::Rectangle<float> die (rb.getX() + 8.0f, rb.getCentreY() - 7.0f, 14.0f, 14.0f);
    g.setColour (col::text);
    g.fillRoundedRectangle (die, 3.0f);
    g.setColour (juce::Colour (30, 30, 36));
    for (auto d : { -3.4f, 0.0f, 3.4f }) g.fillEllipse (die.getCentreX() + d - 1.3f, die.getCentreY() + d - 1.3f, 2.6f, 2.6f);
    for (int i = 0; i < 2; ++i)
    {
        const auto ub = (i == 0 ? undo : redo).getBounds().toFloat();
        const float ax = ub.getX() + 11.0f, cy = ub.getCentreY();
        juce::Path arc;
        arc.addCentredArc (ax, cy + 1.0f, 5.0f, 5.0f, 0.0f, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, true);
        const float alpha = (i == 0 ? undo : redo).isEnabled() ? 1.0f : 0.4f;
        g.setColour (juce::Colour (190, 190, 200).withAlpha (alpha));
        g.strokePath (arc, juce::PathStrokeType (1.5f));
        const float ex = i == 0 ? ax - 5.0f : ax + 5.0f;
        juce::Path head; head.addTriangle (ex - 3.2f, cy + 0.2f, ex + 3.2f, cy + 0.2f, ex, cy + 4.2f);
        g.fillPath (head);
    }
}

void PresetBar::NameBox::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (juce::Colour (22, 22, 28));
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (themeOf (*this).deep.interpolatedWith (juce::Colour (60, 60, 70), isMouseOver() ? 0.1f : 0.4f));
    g.drawRoundedRectangle (r, 4.0f, 1.0f);
    const auto& th = themeOf (*this);
    text (g, 10.0f, 7.0f, "PRESET", th.acc.interpolatedWith (col::muted, 0.45f), 7.0f, W::bold);
    const float nx = text (g, 50.0f, 5.0f, bar.shownName, col::text, 11.5f, W::bold);
    if (bar.shownTag.isNotEmpty() && nx < 240.0f) text (g, nx + 10.0f, 7.5f, bar.shownTag, col::muted, 7.5f, W::bold);
    juce::Path arrow; arrow.addTriangle (r.getRight() - 18.0f, 10.0f, r.getRight() - 10.0f, 10.0f, r.getRight() - 14.0f, 15.0f);
    g.setColour (juce::Colour (190, 190, 200)); g.fillPath (arrow);
}

void PresetBar::showMenu()
{
    proc.refreshUserPresets();
    const auto& list = proc.getPresets();
    juce::PopupMenu m;
    juce::String section;
    const int current = proc.getPresetIndex();
    for (int i = 0; i < (int) list.size(); ++i)
    {
        const auto& pr = list[(size_t) i];
        const auto cat = pr.factoryIndex >= 0 ? pr.category : juce::String ("YOUR PRESETS");
        if (cat != section) { section = cat; m.addSectionHeader (section); }
        m.addItem (i + 1, pr.name + (pr.tag.isNotEmpty() ? "   " + pr.tag : juce::String()), true, i == current);
    }
    m.addSeparator();
    m.addItem (10000, "Show preset folder");
    juce::Component::SafePointer<PresetBar> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&name), [safe] (int r)
    {
        if (safe == nullptr || r <= 0) return;
        if (r == 10000) { auto f = ToxnAudioProcessor::presetFolder(); f.createDirectory(); f.revealToUser(); return; }
        safe->proc.loadPreset (r - 1);
        safe->refresh();
    });
}

void PresetBar::save()
{
    saveWindow = std::make_unique<juce::AlertWindow> ("Save preset", "Give your preset a name.", juce::MessageBoxIconType::NoIcon, this);
    saveWindow->addTextEditor ("name", proc.getPresetName().startsWith ("ROLL from ") || proc.getPresetName().startsWith ("RANDOM") ? juce::String() : proc.getPresetName());
    saveWindow->addButton ("SAVE", 1, juce::KeyPress (juce::KeyPress::returnKey));
    saveWindow->addButton ("CANCEL", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    juce::Component::SafePointer<PresetBar> safe (this);
    saveWindow->enterModalState (true, juce::ModalCallbackFunction::create ([safe] (int r)
    {
        if (safe == nullptr) return;
        if (r == 1 && safe->saveWindow != nullptr)
        {
            const auto n = safe->saveWindow->getTextEditorContents ("name").trim();
            if (n.isNotEmpty())
            {
                const auto err = safe->proc.saveUserPreset (n);
                if (err.isNotEmpty())
                    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Could not save", err);
            }
        }
        safe->saveWindow.reset();
        safe->refresh();
    }), false);
}

void PresetBar::copyMenu()
{
    const int a = proc.getActiveSnapshot();
    const char* letters[] = { "A", "B", "C", "D" };
    juce::PopupMenu m;
    m.addSectionHeader ("Copy snapshot " + juce::String (letters[a]) + " to");
    for (int i = 0; i < 4; ++i) if (i != a) m.addItem (i + 1, letters[i]);
    juce::Component::SafePointer<PresetBar> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&copy), [safe] (int r)
    {
        if (safe != nullptr && r > 0) { safe->proc.copySnapshotTo (r - 1); safe->refresh(); }
    });
}
} // namespace toxn::ui
