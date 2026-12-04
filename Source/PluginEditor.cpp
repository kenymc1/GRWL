#include "PluginEditor.h"

using namespace toxn;
using namespace toxn::ui;

namespace
{
juce::Colour rgb (int r, int g, int b, float a = 1.0f) { return juce::Colour ((juce::uint8) r, (juce::uint8) g, (juce::uint8) b, a); }
}

ToxnAudioProcessorEditor::ToxnAudioProcessorEditor (ToxnAudioProcessor& p)
    : AudioProcessorEditor (&p), proc (p),
      voice (p.apvts, "voice_mode", { "MONO", "POLY" }),
      glide (p.apvts, "glide", "GLIDE"), bend (p.apvts, "bend", "BEND"), output (p.apvts, "out_gain", "OUTPUT"),
      presetBar (p), display (p), talkPad (p),
      tiles (p, [this] (int m) { setMacrosShown (false); selectModule (m); }),
      macroPanel (p), master (p), core (p), lane (p), keyTray (p.keyboardState), dragOut (p)
{
    seenLearn = p.learnCount();
    lnf.setTheme (p.getTheme());
    setLookAndFeel (&lnf);
    board.setLookAndFeel (&lnf);
    addAndMakeVisible (board);

    for (int m = 0; m < kNumModules; ++m)
    {
        editors[(size_t) m] = makeModuleEditor (p, m);
        board.addChildComponent (*editors[(size_t) m]);
        editors[(size_t) m]->setBounds (16, 304, 684, 216);
    }
    board.addChildComponent (macroPanel);
    macroPanel.setBounds (16, 304, 684, 216);
    toxn::ui::styleChip (macrosButton, 8.0f);
    macrosButton.setTooltip ("MACROS: four knobs that each turn up to eight others at once. Right-click any knob to put it on a macro.");
    macrosButton.onClick = [this] { setMacrosShown (! macrosShown); };
    for (juce::Component* c : std::initializer_list<juce::Component*> { &voice, &glide, &bend, &output, &presetBar, &display, &talkPad,
                                                                         &tiles, &master, &core, &lane, &themePicker, &keysToggle, &dragOut, &macrosButton })
        board.addAndMakeVisible (c);
    keyTray.setLookAndFeel (&lnf);
    addChildComponent (keyTray);
    keysToggle.onClick = [this] { setKeysShown (! keysShown); };

    voice.gap = 4; voice.setFontSize (11.0f);
    for (auto* k : { &glide, &bend, &output })
    {
        k->titleSize = 8.0f; k->valueSize = 10.0f; k->brightValue = true; k->titleH = 14; k->valueH = 14;
    }
    bend.grey().noGlow();
    output.grey().noGlow();
    bend.format = [] (float v) { return juce::String (juce::CharPointer_UTF8 ("\xc2\xb1")) + juce::String (juce::roundToInt (v)); };

    voice.setBounds (474, 26, 142, 26);
    glide.setBounds (774, 10, 52, 56);
    bend.setBounds (834, 10, 52, 56);
    output.setBounds (918, 10, 52, 56);
    presetBar.setBounds (16, 82, 968, 24);
    macrosButton.setBounds (790, 82, 70, 24);
    display.setBounds (16, 114, 684, 118);
    talkPad.setBounds (708, 114, 276, 118);
    tiles.setBounds (16, 240, 968, 56);
    master.setBounds (708, 304, 276, 216);
    core.setBounds (16, 528, 432, 100);
    lane.setBounds (456, 528, 528, 100);
    themePicker.setBounds (880, 664, 104, 24);
    keysToggle.setBounds (18, 664, 72, 24);
    dragOut.setBounds (808, 636, 176, 24);   // the info bar stops short of it

    // the TOXN logo opens About: the version, and how to use TOXN with a MIDI controller (in the current theme's colours)
    logoHotspot.setTooltip ("About TOXN: the version, and how to use TOXN with a MIDI controller.");
    logoHotspot.onClick = [this] { if (about != nullptr) { about->setInfo (makeAboutInfo()); about->show(); } };
    logoHotspot.setBounds (16, 6, 210, 72);
    board.addAndMakeVisible (logoHotspot);
    about = std::make_unique<mcea::AboutSplash> (makeAboutInfo());
    about->setBounds (0, 0, designW, designH);
    board.addChildComponent (*about);

    selectModule (p.getSelectedModule());

    setResizable (true, true);
    keysShown = ! p.getShowKeys();   // so the call below always lays out
    setKeysShown (p.getShowKeys());
    startTimerHz (30);
}

ToxnAudioProcessorEditor::~ToxnAudioProcessorEditor()
{
    stopTimer();
    keyTray.setLookAndFeel (nullptr);
    board.setLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

void ToxnAudioProcessorEditor::resized()
{
    const float s = (float) getWidth() / designW;
    board.setBounds (0, 0, designW, designH);
    board.setTransform (juce::AffineTransform::scale (s));
    keyTray.setBounds (0, designH, designW, KeyTray::designH);
    keyTray.setTransform (juce::AffineTransform::scale (s));
}

void ToxnAudioProcessorEditor::setKeysShown (bool show)
{
    if (show == keysShown) return;
    keysShown = show;
    if (proc.getShowKeys() != show) proc.setShowKeys (show);
    keysToggle.shown = show;
    keysToggle.repaint();
    keyTray.setVisible (show);
    const int h = designH + (show ? KeyTray::designH : 0);
    const int w = getWidth() > 0 ? getWidth() : designW;
    if (auto* c = getConstrainer()) c->setFixedAspectRatio (0.0);   // let the new height through
    setResizeLimits (designW * 6 / 10, h * 6 / 10, designW * 2, h * 2);
    setSize (w, juce::roundToInt ((float) w * (float) h / (float) designW));
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) designW / h);
}

void ToxnAudioProcessorEditor::paint (juce::Graphics& g) { g.fillAll (col::bg); }

void ToxnAudioProcessorEditor::selectModule (int m)
{
    m = juce::jlimit (0, (int) kNumModules - 1, m);
    if (m == selected) return;
    selected = m;
    proc.setSelectedModule (m);
    for (int i = 0; i < kNumModules; ++i) editors[(size_t) i]->setVisible (i == m && ! macrosShown);
    tiles.setSelected (m);
}

void ToxnAudioProcessorEditor::setMacrosShown (bool show)
{
    if (show == macrosShown) return;
    macrosShown = show;
    macroPanel.update();
    macroPanel.setVisible (show);
    for (int i = 0; i < kNumModules; ++i) editors[(size_t) i]->setVisible (i == selected && ! show);
    macrosButton.setToggleState (show, juce::dontSendNotification);
}

void ToxnAudioProcessorEditor::applyTheme (int t)
{
    t = juce::jlimit (0, col::numThemes - 1, t);
    if (proc.getTheme() != t) proc.setTheme (t);
    if (lnf.getThemeIndex() == t) return;
    lnf.setTheme (t);
    board.repaint();
}

juce::String ToxnAudioProcessorEditor::hoverText() const
{
    auto* c = juce::Desktop::getInstance().getMainMouseSource().getComponentUnderMouse();
    if (c == nullptr || ! (board.isParentOf (c) || c == &keyTray || keyTray.isParentOf (c))) return {};
    for (; c != nullptr && c != &board && c != this; c = c->getParentComponent())
        if (auto* t = dynamic_cast<juce::TooltipClient*> (c))
        {
            auto s = t->getTooltip();
            if (s.isNotEmpty()) return s;
        }
    return {};
}

void ToxnAudioProcessorEditor::timerCallback()
{
    // the session may have been restored while the window is open
    if (proc.getTheme() != lnf.getThemeIndex()) applyTheme (proc.getTheme());
    if (proc.getAnalyzer() != display.getMode()) display.setMode (proc.getAnalyzer());
    if (proc.getSelectedModule() != selected) selectModule (proc.getSelectedModule());
    if (proc.getShowKeys() != keysShown) setKeysShown (proc.getShowKeys());

    presetBar.refresh();
    display.update();
    talkPad.update();
    tiles.update();
    master.update();
    lane.update();
    dragOut.update();
    if (macrosShown) macroPanel.update();
    else if (auto& ed = editors[(size_t) selected]) ed->tick();

    auto& e = proc.getEngine();
    const juce::String t1 = juce::String (e.bpm.load(), 1);
    const bool sync = e.hostSync.load();
    juce::String i;
    const auto now = juce::Time::getMillisecondCounter();
    if (proc.learnCount() != seenLearn) { seenLearn = proc.learnCount(); learnedUntil = now + 4000; }
    const auto learning = proc.learningParam();
    if (! learning.empty())
        i = "MIDI LEARN: move a knob, fader or button on your controller to take over " + juce::String (def (learning).name)
          + ". Right-click it again to cancel.";
    else if (now < learnedUntil && ! proc.lastLearned().empty())
        i = juce::String (def (proc.lastLearned()).name) + " now follows your controller's " + proc.midiLabel (proc.lastLearned()) + ".";
    else
        i = hoverText();
    if (i.isEmpty())
        i = "Play TOXN from a MIDI clip. PRINT bounces the sound into a new layer so you can mangle it again. Right-click any control to MIDI learn it.";
    if (t1 != tempoText || sync != tempoSync || i != info)
    {
        tempoText = t1; tempoSync = sync; info = i;
        board.repaint (juce::Rectangle<int> (630, 4, 114, 56));
        board.repaint (juce::Rectangle<int> (16, 636, 786, 24));
    }
}

//==============================================================================
void ToxnAudioProcessorEditor::paintLogo (juce::Graphics& g)
{
    const auto& t = lnf.theme();
    juce::GlyphArrangement ga;
    ga.addLineOfText (LnF::inter (W::displayBlack, 54.0f, 0.5f), "TOXN", 0.0f, 0.0f);
    juce::Path text;
    ga.createPath (text);
    const auto b = text.getBounds();
    text.applyTransform (juce::AffineTransform::translation (-b.getX(), -b.getY())
                            .sheared (-0.2f, 0.0f)
                            .translated (36.0f, 14.0f));
    const auto tb = text.getBounds();

    for (int i = 4; i > 0; --i)
    {
        g.setColour (t.acc.withAlpha (0.06f));
        g.strokePath (text, juce::PathStrokeType ((float) i * 3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    juce::ColourGradient tg (t.hi, 0.0f, tb.getY(), t.lo, 0.0f, tb.getBottom(), false);
    tg.addColour (0.5, t.acc);
    g.setGradientFill (tg);
    g.fillPath (text);

    // a torn, snarling wave slicing under the name
    const float x0 = 22.0f, x1 = tb.getRight() + 12.0f;
    juce::Path wave;
    for (int i = 0; i <= 160; ++i)
    {
        const float x = x0 + (x1 - x0) * (float) i / 160.0f;
        const float env = std::exp (-((x - x0) / (x1 - x0)) * 1.2f);
        const float s = std::sin (x * 0.55f);
        const float y = 68.0f + 5.5f * env * (s >= 0.0f ? 1.0f : -1.0f) * std::pow (std::abs (s), 0.3f);
        if (i == 0) wave.startNewSubPath (x, y); else wave.lineTo (x, y);
    }
    strokeGlow (g, wave, t.acc, 1.6f, 0.9f);
}

void ToxnAudioProcessorEditor::paintBoard (juce::Graphics& g)
{
    const auto& t = lnf.theme();
    const float W_ = (float) designW;
    g.fillAll (col::bg);
    {
        juce::ColourGradient glow (t.deep.withAlpha (0.5f), 140.0f, 30.0f, col::bg.withAlpha (0.0f), 140.0f, 240.0f, true);
        g.setGradientFill (glow);
        g.fillRect (0.0f, 0.0f, 520.0f, 200.0f);
    }
    paintLogo (g);

    // tagline
    const float tx = 238.0f;
    text (g, tx, 22.0f, "808 BASS SYNTH", col::text, 13.0f, W::bold, -1, 2.4f);
    g.setColour (t.dim (0.55f));
    g.fillRect (tx, 44.0f, 180.0f, 1.0f);
    {
        juce::Path d;
        d.addQuadrilateral (tx + 90.0f, 40.5f, tx + 93.5f, 44.0f, tx + 90.0f, 47.5f, tx + 86.5f, 44.0f);
        g.setColour (t.acc); g.fillPath (d);
    }
    text (g, tx + 1.0f, 52.0f, "+ TEAROUT ENGINE", t.acc, 13.0f, W::bold, -1, 2.4f);

    // voice switch
    drawPanel (g, { 470.0f, 22.0f, 150.0f, 34.0f }, rgb (22, 22, 28), col::edge2, 6.0f);
    text (g, 479.0f, 9.0f, "VOICE", col::muted, 7.5f, W::bold, -1, 0.8f);

    // tempo
    drawPanel (g, { 634.0f, 22.0f, 106.0f, 34.0f }, rgb (22, 22, 28), tempoSync ? t.dim (0.45f) : col::edge2, 6.0f);
    text (g, 643.0f, 9.0f, tempoSync ? "SYNC TO HOST" : "INTERNAL", col::muted, 7.5f, W::bold, -1, 0.8f);
    const float bx = text (g, 645.0f, 27.0f, tempoText, col::text, 15.0f, W::extraBold);
    text (g, bx + 5.0f, 33.0f, "BPM", col::muted, 8.0f, W::bold);
    g.setColour (tempoSync ? t.acc : col::faint);
    g.fillEllipse (728.0f, 36.0f, 6.0f, 6.0f);

    // header divider
    juce::ColourGradient line (col::edge, 16.0f, 76.0f, col::edge, W_ - 16.0f, 76.0f, false);
    line.addColour (0.3, t.dim (0.5f));
    g.setGradientFill (line);
    g.fillRect (16.0f, 76.0f, W_ - 32.0f, 1.0f);

    // info bar
    {
        const juce::Rectangle<float> r (16.0f, 636.0f, 786.0f, 24.0f);
        g.setColour (rgb (26, 26, 30));
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (t.acc);
        g.fillEllipse (28.0f, 645.0f, 6.0f, 6.0f);
        g.setColour (rgb (190, 190, 200));
        g.setFont (LnF::inter (W::regular, 9.0f));
        g.drawFittedText (info, r.withTrimmedLeft (26.0f).withTrimmedRight (12.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.8f);
    }

    paintCompanyLogo (g, 500.0f, 680.0f);
}

/** The McEastlandAudio logo (style C) centred on (cx, cy), its level bars in the theme's colour. The footer and About use it. */
void ToxnAudioProcessorEditor::paintCompanyLogo (juce::Graphics& g, float cx, float cy)
{
    const auto& t = lnf.theme();
    {
        const float h = 9.0f;
        const auto fb = LnF::inter (W::extraBold, h * 1.38f), fl = LnF::inter (W::light, h * 1.38f);
        const float w1 = juce::GlyphArrangement::getStringWidth (fb, "McEastland");
        const float w2 = juce::GlyphArrangement::getStringWidth (fl, "Audio");
        const float tw = w1 + w2, x = cx - tw * 0.5f;
        const float base = cy + fb.getAscent() * 0.36f;
        g.setFont (fb); g.setColour (rgb (236, 236, 240));
        g.drawSingleLineText ("McEastland", juce::roundToInt (x), juce::roundToInt (base));
        g.setFont (fl); g.setColour (rgb (160, 160, 172));
        g.drawSingleLineText ("Audio", juce::roundToInt (x + w1), juce::roundToInt (base));

        static const float heights[] = { 1.0f, 0.8f, 0.66f, 0.92f, 0.55f, 0.7f, 0.42f };   // nearest the word first
        const float bw = h * 0.22f, gap = h * 0.2f, pad = h * 0.55f, mh = h * 1.15f;
        for (int side = -1; side <= 1; side += 2)
            for (int i = 0; i < 7; ++i)
            {
                const float hh = heights[i] * mh * (1.0f - 0.06f * (float) i);
                const float xc = side < 0 ? cx - tw * 0.5f - pad - (float) i * (bw + gap) - bw * 0.5f
                                          : cx + tw * 0.5f + pad + (float) i * (bw + gap) + bw * 0.5f;
                const float fade = 0.1f * (float) i;
                const auto edge = t.lo.interpolatedWith (rgb (14, 14, 16), fade), mid = t.hi.interpolatedWith (t.acc, 0.35f + fade);
                juce::ColourGradient gr (edge, xc, cy - hh * 0.5f, edge, xc, cy + hh * 0.5f, false);
                gr.addColour (0.5, mid);
                g.setGradientFill (gr);
                g.fillRect (xc - bw * 0.5f, cy - hh * 0.5f, bw, hh);
            }
    }
}

mcea::AboutInfo ToxnAudioProcessorEditor::makeAboutInfo()
{
    const auto& t = lnf.theme();
    mcea::AboutInfo i;
    i.name = "TOXN";
    i.tagline = "808 bass synth + tearout engine";
    i.version = JucePlugin_VersionString;
    // the logo as it sits at the top left (the word and its torn wave), centred in the card
    i.drawLogo = [this] (juce::Graphics& g, juce::Rectangle<float> box)
    {
        const juce::Rectangle<float> logo (20.0f, 10.0f, 200.0f, 66.0f);
        juce::Graphics::ScopedSaveState s (g);
        g.addTransform (juce::AffineTransform::translation (box.getCentreX() - logo.getCentreX(), box.getCentreY() - logo.getCentreY()));
        paintLogo (g);
    };
    juce::StringArray eight;
    for (size_t k = 0; k < 8 && k < paramDefs().size(); ++k) eight.add (paramDefs()[k].name);
    i.tips = mcea::standardMidiTips ("TOXN", eight,
        "Right-click any control and pick MIDI Learn, then turn a knob, fader or button on your controller.",
        "Right-click a control and pick Forget MIDI to let go of its knob.",
        "TOXN is an instrument, so set its track's MIDI From to your controller and its Monitor to In (or arm the track).");
    auto& s = i.style;
    s.card = col::panel; s.edge = col::edge2;
    s.ink = col::text; s.label = col::label; s.muted = col::muted;
    s.heading = t.acc; s.accentLo = t.lo; s.accentHi = t.hi;
    s.font = [] (mcea::AboutWeight w, float size, float tracking)
    {
        const W tw = w == mcea::AboutWeight::regular ? W::regular : w == mcea::AboutWeight::medium ? W::medium
                   : w == mcea::AboutWeight::bold ? W::bold : W::extraBold;
        return LnF::inter (tw, size, tracking);
    };
    s.drawCompanyLogo = [this] (juce::Graphics& g, float cx, float cy) { paintCompanyLogo (g, cx, cy); };
    return i;
}

//==============================================================================
int ToxnAudioProcessorEditor::ThemePicker::hit (juce::Point<float> p) const
{
    for (int i = 0; i < col::numThemes; ++i)
    {
        const juce::Point<float> c ((float) getWidth() - 10.0f - (float) (col::numThemes - 1 - i) * 18.0f, (float) getHeight() * 0.5f);
        if (p.getDistanceFrom (c) < 8.5f) return i;
    }
    return -1;
}

void ToxnAudioProcessorEditor::ThemePicker::paint (juce::Graphics& g)
{
    const int cur = ed.lnf.getThemeIndex();
    const float cy = (float) getHeight() * 0.5f;
    const float firstX = (float) getWidth() - 10.0f - (float) (col::numThemes - 1) * 18.0f;
    text (g, firstX - 12.0f, cy - 4.5f, "COLOR", col::muted, 7.0f, W::bold, 1, 0.8f);
    for (int i = 0; i < col::numThemes; ++i)
    {
        const auto& t = col::theme (i);
        const float cx = firstX + (float) i * 18.0f;
        if (i == cur)
        {
            g.setColour (t.acc.withAlpha (0.25f)); g.fillEllipse (cx - 9.0f, cy - 9.0f, 18.0f, 18.0f);
        }
        juce::ColourGradient gr (t.hi, cx, cy - 5.0f, t.lo, cx, cy + 5.0f, false);
        g.setGradientFill (gr);
        g.fillEllipse (cx - 5.0f, cy - 5.0f, 10.0f, 10.0f);
        g.setColour (i == cur ? juce::Colours::white : (i == hover ? col::label : col::edge2));
        g.drawEllipse (cx - 6.5f, cy - 6.5f, 13.0f, 13.0f, i == cur ? 1.4f : 1.0f);
    }
}

void ToxnAudioProcessorEditor::ThemePicker::mouseUp (const juce::MouseEvent& e)
{
    const int h = hit (e.position);
    if (h >= 0) ed.applyTheme (h);
}

void ToxnAudioProcessorEditor::ThemePicker::mouseMove (const juce::MouseEvent& e)
{
    const int h = hit (e.position);
    if (h != hover) { hover = h; repaint(); }
}

juce::String ToxnAudioProcessorEditor::ThemePicker::getTooltip()
{
    const int h = hover >= 0 ? hover : ed.lnf.getThemeIndex();
    return juce::String ("COLOR: ") + col::theme (h).name + ". Click a swatch to change TOXN's colors. It is saved with your session.";
}
