#include "Panels.h"
#include "PluginProcessor.h"
#include "dsp/Modules.h"

namespace toxn::ui
{
namespace
{
juce::Colour rgb (int r, int g, int b, float a = 1.0f) { return juce::Colour ((juce::uint8) r, (juce::uint8) g, (juce::uint8) b, a); }
const juce::Colour editorFill = rgb (22, 22, 27), cardFill = rgb (27, 27, 33), cardEdge = rgb (44, 44, 54);

const char* shortType (int t) { static const char* k[] = { "OFF", "TUBE", "CLIP", "FOLD", "CRUSH", "RECT", "ASYM", "FUZZ" }; return k[juce::jlimit (0, 7, t)]; }

/** What a GRIT type does to a wave going from -1 to 1, for the little curve on each stage. */
float transfer (int type, float u, float drive, float bias)
{
    const float x = u * (1.0f + drive * 5.0f) + bias * 0.5f;
    switch (type)
    {
        case 1: return std::tanh (x);
        case 2: return juce::jlimit (-1.0f, 1.0f, x);
        case 3: return std::sin (x * 1.4f);
        case 4: { const float q = 2.0f + (1.0f - drive) * 10.0f; return std::round (juce::jlimit (-1.0f, 1.0f, u + bias * 0.3f) * q) / q; }
        case 5: return std::abs (std::tanh (x)) * 2.0f - 1.0f;
        case 6: return x > 0.0f ? std::tanh (x) : std::tanh (x * 0.35f) * 0.6f;
        case 7: return (x > 0.0f ? 1.0f : -1.0f) * (1.0f - std::exp (-std::abs (x) * 2.5f));
        default: return u;
    }
}

} // namespace

void para (juce::Graphics& g, const juce::String& t, float x, float y, float w, float size, juce::Colour c, W weight, float leading)
{
    const auto f = LnF::inter (weight, size);
    juce::GlyphArrangement ga;
    ga.addJustifiedText (f, t, x, y + f.getAscent(), w, juce::Justification::left, size * (leading - 1.0f) + 1.0f);
    g.setColour (c);
    ga.draw (g);
}

//==============================================================================
void BoardPanel::paint (juce::Graphics& g)
{
    g.addTransform (juce::AffineTransform::translation ((float) -getX(), (float) -getY()));
    paintBoard (g);
}

void BoardPanel::put (juce::Component& c, float x, float y, float w, float h)
{
    if (c.getParentComponent() != this) addAndMakeVisible (c);
    c.setBounds (juce::Rectangle<float> (x - (float) getX(), y - (float) getY(), w, h).toNearestInt());
}

void BoardPanel::putKnob (Knob& k, float cx, float titleY, float r, float width)
{
    const float d = 2.0f * r + 2.0f;
    const float w = std::max (width, d);
    const float th = k.showTitle ? (float) k.titleH : 0.0f, vh = k.showValue ? (float) k.valueH : 0.0f;
    put (k, cx - w * 0.5f, titleY, w, th + d + vh);
}

//==============================================================================
ChainTiles::ChainTiles (ToxnAudioProcessor& p, std::function<void (int)> cb) : proc (p), onSelect (std::move (cb))
{
    for (int m = 1; m < kNumModules; ++m) power.add (new PowerButton (p.apvts, moduleOnId (m)));
    selected = p.getSelectedModule();
}

juce::Rectangle<float> ChainTiles::tile (int i) const
{
    // tiles sit in chain order on screen (SAMPLE comes right after LAYER), whatever their number
    const float gap = 10.0f, tw = (968.0f - (float) (kNumModules - 1) * gap) / (float) kNumModules;
    return { 16.0f + (float) displaySlot (i) * (tw + gap), 240.0f, tw, 56.0f };
}

int ChainTiles::hit (juce::Point<float> pos) const
{
    for (int i = 0; i < kNumModules; ++i) if (tile (i).contains (pos)) return i;
    return -1;
}

bool ChainTiles::isOn (int m) const { return m == kCore ? proc.getPlain ("print_on") < 0.5f : proc.getPlain (moduleOnId (m)) > 0.5f; }

void ChainTiles::mouseUp (const juce::MouseEvent& e)
{
    const int h = hit (e.position + getPosition().toFloat());
    if (h >= 0 && e.mouseWasClicked() && onSelect) onSelect (h);
}

void ChainTiles::mouseMove (const juce::MouseEvent& e)
{
    const int h = hit (e.position + getPosition().toFloat());
    setMouseCursor (h >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    if (h != hover) { hover = h; repaint(); }
}

juce::String ChainTiles::getTooltip()
{
    static const char* tips[] = {
        "808: the bass itself. Click to open its tone, length and pitch-drop controls.",
        "LAYER: an FM growl that plays with the 808 and only feeds the mangler, so the sub stays clean. UNISON and NOISE live here too. Click to open it, use the power button to switch it on or off.",
        "GRIT: three distortions in a row, side by side, or one per band. Click to open it, use the power button to switch it on or off.",
        "FILTER: a resonant drive filter: low-pass, band-pass, high-pass or notch. Click to open it, sweep it from the MOVE matrix.",
        "TALK: formant and comb filters that make the bass speak. Click to open it.",
        "MOVE: a wobble you draw, in time with your track. Click to open it, draw the shape in the lane at the bottom.",
        "SQUASH: heavy three-band compression. Click to open it.",
        "PRINT: records the sound so you can mangle it again. Click to open it.",
        "SAMPLE: your own sound, played with each note beside the 808, clean or through the mangler. Click to open it and load a file." };
    return hover >= 0 ? tips[hover] : juce::String ("The chain, left to right. Click a module to open it below.");
}

juce::String ChainTiles::subtitle (int m) const
{
    switch (m)
    {
        case kCore:
        {
            if (proc.getPlain ("print_on") > 0.5f) return "Playing the print";
            static const char* w[] = { "Sine", "Triangle", "Square", "Saw", "FM" };
            juce::String s = w[juce::jlimit (0, 4, (int) proc.getPlain ("osc_wave"))];
            if (proc.getPlain ("sub_level") > 0.5f) s << " + Sub";
            return s;
        }
        case kLayer:
        {
            static const char* r[] = { "1:1", "2:1", "3:2", "1:2" };
            juce::String s = juce::String ("FM ") + r[juce::jlimit (0, 3, (int) proc.getPlain ("mid_ratio"))] + " growl";
            if (proc.getPlain ("mid_type") > 0.5f)
            {
                const int tb = (int) proc.getPlain ("wt_table");
                auto u = proc.getEngine().getUserWavetable();
                s = "Table: " + (tb == kUserTable && u != nullptr ? u->name : juce::String (def ("wt_table").choices[(size_t) tb]));
            }
            const int uni = (int) proc.getPlain ("uni_voices");
            if (uni > 1) s << " x" << uni;
            if (proc.getPlain ("noise_level") > 0.5f) s << " + noise";
            return s;
        }
        case kGrit:
        {
            juce::StringArray names;
            for (int k = 0; k < kNumStages; ++k)
            {
                const int t = (int) proc.getPlain (stageId (k, "type"));
                if (t > 0) names.add (juce::String (shortType (t)).substring (0, 1) + juce::String (shortType (t)).substring (1).toLowerCase());
            }
            if (names.isEmpty()) return "No stages";
            const int order = (int) proc.getPlain ("grit_order");
            if (order == 2) return "Bands: " + names.joinIntoString (" / ");
            return names.joinIntoString (order == 1 ? " + " : " > ");
        }
        case kFilter:
        {
            const float hz = proc.getPlain ("filt_cutoff");
            static const char* ft[] = { "Low-pass ", "Band-pass ", "High-pass ", "Notch " };
            return juce::String (ft[juce::jlimit (0, 3, (int) proc.getPlain ("filt_type"))])
                   + (hz >= 1000.0f ? juce::String (hz / 1000.0f, 1) + " kHz" : juce::String (juce::roundToInt (hz)) + " Hz");
        }
        case kTalk:
        {
            const int md = (int) proc.getPlain ("talk_mode");
            const float v = proc.getPlain ("talk_vowel") / 100.0f;
            if (md == 1) return "Comb " + proc.apvts.getParameter ("comb_tune")->getCurrentValueAsText();
            juce::String s = "Vowel  " + juce::String (vowelName (v));
            const float mv = proc.getPlain ("move_to_vowel") / 100.0f;
            if (proc.getPlain ("move_on") > 0.5f && std::abs (mv) > 0.05f)
                s << "-" << vowelName (juce::jlimit (0.0f, 1.0f, v + mv));
            if (md == 2) s << " + Comb";
            return s;
        }
        case kMove:   return juce::String (moveRates()[(size_t) juce::jlimit (0, 9, (int) proc.getPlain ("move_rate"))]) + " drawn wobble";
        case kSquash:
        {
            const float a = proc.getPlain ("squash_amt");
            return juce::String ("3-band, ") + (a < 35.0f ? "light" : (a < 70.0f ? "heavy" : "hard"));
        }
        case kSample:
        {
            auto sd = proc.getSample();
            if (sd == nullptr || sd->samples.empty()) return "No sound loaded";
            return sd->name;
        }
        case kPrint:
        {
            auto pd = proc.getPrint();
            if (pd == nullptr || pd->samples.empty()) return "Nothing printed";
            return juce::String (pd->layers) + (pd->layers == 1 ? " layer" : " layers");
        }
        default: return {};
    }
}

void ChainTiles::update()
{
    auto& e = proc.getEngine();
    const float env = e.envNow.load();
    std::array<float, kNumModules> now {};
    now[kCore] = env;
    now[kLayer] = e.layerLevel.exchange (0.0f);
    now[kGrit] = e.gritLevel.exchange (0.0f);
    now[kTalk] = e.talkLevel.exchange (0.0f);
    now[kFilter] = e.filtLevel.exchange (0.0f);
    now[kMove] = proc.getPlain ("move_on") > 0.5f && env > 0.01f ? e.moveValue.load() : 0.0f;
    float gr = 0.0f;
    for (auto& b : e.squashGr) gr = std::max (gr, std::abs (b.load()));
    now[kSquash] = proc.getPlain ("squash_on") > 0.5f ? juce::jlimit (0.0f, 1.0f, gr / 12.0f) * std::min (1.0f, env * 3.0f) : 0.0f;
    now[kPrint] = e.printPlayhead.load() >= 0.0f ? env : 0.0f;
    now[kSample] = e.sampleLevel.exchange (0.0f);
    for (int m = 0; m < kNumModules; ++m)
    {
        const float v = isOn (m) ? juce::jlimit (0.0f, 1.0f, now[(size_t) m]) : 0.0f;
        auto& l = level[(size_t) m];
        l = v > l ? v : std::max (v, l - 0.04f);
        history[(size_t) m][(size_t) histPos] = l;
    }
    histPos = (histPos + 1) % 48;
    repaint();
}

void ChainTiles::resized()
{
    for (int m = 1; m < kNumModules; ++m)
    {
        const auto t = tile (m);
        put (*power[m - 1], t.getRight() - 25.0f, t.getY() + 5.0f, 20.0f, 20.0f);
    }
}

void ChainTiles::paintBoard (juce::Graphics& g)
{
    const auto& t = themeOf (*this);
    for (int i = 0; i < kNumModules; ++i)
    {
        const auto r = tile (i);
        const bool on = isOn (i), sel = i == selected;
        if (sel)
        {
            drawGlow (g, r, t.acc, 6.0f, 8.0f, 1.2f);
            drawPanel (g, r, col::panel.interpolatedWith (t.deep, 0.55f), t.acc, 6.0f);
            g.setColour (t.acc); g.drawRoundedRectangle (r.reduced (0.8f), 6.0f, 1.6f);
        }
        else drawPanel (g, r, i == hover ? col::panel2 : col::panel, col::edge, 6.0f);

        // the module's recent activity, as a small line on the right
        juce::Path p;
        const float x0 = r.getX() + r.getWidth() * 0.45f, x1 = r.getRight() - 8.0f;
        for (int k = 0; k < 48; ++k)
        {
            const float v = history[(size_t) i][(size_t) ((histPos + k) % 48)];
            const float x = x0 + (x1 - x0) * (float) k / 47.0f, y = r.getBottom() - 12.0f - 18.0f * v;
            if (k == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        g.setColour (t.acc.withAlpha (on ? (sel ? 0.65f : 0.35f) : 0.12f));
        g.strokePath (p, juce::PathStrokeType (1.1f));

        text (g, r.getX() + 10.0f, r.getY() + 8.0f, moduleTitle (i), on && sel ? t.acc : (on ? col::text : rgb (120, 120, 132)), 12.0f, W::extraBold, -1, 0.4f);
        g.setColour (on ? col::label : rgb (100, 100, 112));
        g.setFont (LnF::inter (W::medium, 8.0f));
        g.drawText (subtitle (i), juce::Rectangle<float> (r.getX() + 10.0f, r.getY() + 25.0f, r.getWidth() - 16.0f, 12.0f),
                    juce::Justification::centredLeft, true);   // long names end in "..." inside the tile
        if (i == kCore && on)
        {
            g.setColour (t.acc);
            g.fillEllipse (r.getRight() - 18.0f, r.getY() + 11.0f, 6.0f, 6.0f);
        }
        if (on)
        {
            const float lv = std::max (0.06f, level[(size_t) i]);
            g.setColour (sel ? t.acc : t.dim (0.4f));
            g.fillRoundedRectangle (r.getX() + 10.0f, r.getBottom() - 9.0f, (r.getWidth() - 20.0f) * lv, 3.0f, 1.0f);
        }
        if (displaySlot (i) < kNumModules - 1)
        {
            juce::Path a;
            const float ax = r.getRight() + 6.0f, ay = r.getCentreY();
            a.addTriangle (ax - 2.6f, ay - 3.2f, ax - 2.6f, ay + 3.2f, ax + 3.0f, ay);
            g.setColour (rgb (110, 110, 122)); g.fillPath (a);
        }
    }
}

//==============================================================================
bool ModuleEditor::moduleOn() const
{
    return module == kCore ? true : proc.getPlain (moduleOnId (module)) > 0.5f;
}

void ModuleEditor::paintBoard (juce::Graphics& g)
{
    const auto& t = themeOf (*this);
    drawPanel (g, box(), editorFill, col::edge, 6.0f);
    const bool on = moduleOn();
    text (g, 30.0f, 314.0f, moduleTitle (module), on ? t.acc : col::muted, 20.0f, W::displayBlack, -1, 0.5f);
    if (! on) text (g, 140.0f, 322.0f, "OFF", col::muted, 7.5f, W::bold, 1, 1.2f);
    para (g, blurb, 30.0f, 342.0f, 112.0f, 8.8f, col::label);
    paintBody (g);
}

void ModuleEditor::tick()
{
    double sig = (double) liveSignature() * 7919.0;
    int i = 0;
    for (auto* prm : proc.getParameters())
        sig += (double) prm->getValue() * (double) (1 + (++i % 97)) * 1.000003;
    if (std::abs (sig - lastSig) > 1.0e-6) { lastSig = sig; repaint(); }
    update();
}

void ModuleEditor::card (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& badge, const juce::String& title, bool on)
{
    const auto& t = themeOf (*this);
    drawPanel (g, r, cardFill, cardEdge, 6.0f);
    const juce::Rectangle<float> b (r.getX() + 8.0f, r.getY() + 8.0f, 18.0f, 18.0f);
    g.setColour (on ? t.deep.interpolatedWith (t.acc, 0.25f) : rgb (40, 40, 48));
    g.fillRoundedRectangle (b, 4.0f);
    text (g, b.getCentreX(), b.getY() + 2.5f, badge, on ? t.hi : col::muted, 9.5f, W::extraBold, 0);
    text (g, r.getX() + 32.0f, r.getY() + 9.0f, title, on ? col::text : col::muted, 12.0f, W::extraBold, -1, 0.3f);
}

namespace
{
constexpr float cardY = 314.0f, cardH = 196.0f;
float cardW() { return (690.0f - 152.0f - 2.0f * 10.0f) / 3.0f; }
float cardX (int i) { return 152.0f + (float) i * (cardW() + 10.0f); }
juce::Rectangle<float> cardRect (int i) { return { cardX (i), cardY, cardW(), cardH }; }
float smallX (int i, int j) { return cardX (i) + 26.0f + (float) j * (cardW() - 52.0f) * 0.5f; }

struct BigKnob : Knob
{
    BigKnob (APVTS& s, const std::string& pid, juce::String t = {}) : Knob (s, pid, t) { titleSize = 8.0f; valueSize = 11.0f; brightValue = true; titleH = 14; valueH = 18; }
};
struct SmallKnob : Knob
{
    SmallKnob (APVTS& s, const std::string& pid, juce::String t = {}) : Knob (s, pid, t)
    { titleSize = 7.0f; valueSize = 8.0f; titleColour = col::muted; noGlow(); titleH = 12; valueH = 14; }
};

/** A labelled card's small graph box. */
juce::Rectangle<float> graphBox (int i) { return { cardX (i) + cardW() - 70.0f, 380.0f, 58.0f, 56.0f }; }
void graphFrame (juce::Graphics& g, juce::Rectangle<float> r)
{
    drawPanel (g, r, col::well, rgb (36, 36, 44), 3.0f);
    g.setColour (rgb (32, 32, 40));
    g.fillRect (r.getX(), r.getCentreY(), r.getWidth(), 1.0f);
    g.fillRect (r.getCentreX(), r.getY(), 1.0f, r.getHeight());
}
} // namespace

//============================================================================== 808
class CoreEditor final : public ModuleEditor
{
public:
    explicit CoreEditor (ToxnAudioProcessor& p)
        : ModuleEditor (p, kCore), wave (p.apvts, "osc_wave"), lengthMode (p.apvts, "amp_mode", { "808 DECAY", "HOLD" }),
          subOct (p.apvts, "sub_oct", { "SAME", "-1 OCT" }),
          shape (p.apvts, "osc_shape"), decay (p.apvts, "amp_decay"), drop (p.apvts, "drop_amt"),
          tune (p.apvts, "osc_tune"), fine (p.apvts, "osc_fine"), attack (p.apvts, "amp_attack"), release (p.apvts, "amp_release"),
          time (p.apvts, "drop_time", "TIME"), click (p.apvts, "click"), sub (p.apvts, "sub_level"), body (p.apvts, "body", "BODY"),
          glideMode (p.apvts, "glide_mode", { "OVERLAP", "ALWAYS" }), glideCurve (p.apvts, "glide_curve")
    {
        blurb = "The bass itself, before any mangling. Shape its tone, how long it rings and how hard it punches.";
        for (auto* c : { &lengthMode, &subOct, &glideMode }) { c->setFontSize (7.5f); c->gap = 3; }
        glideMode.setFontSize (6.8f);
        glideCurve.setTooltip (def ("glide_curve").tip);
        for (auto* b : glideMode.buttons) b->setTooltip (def ("glide_mode").tip);
    }
    void resized() override
    {
        put (wave, cardX (0) + 8.0f, 348.0f, cardW() - 16.0f, 18.0f);
        put (lengthMode, cardX (1) + 8.0f, 348.0f, cardW() - 16.0f, 18.0f);
        put (subOct, cardX (2) + 8.0f, 348.0f, cardW() - 16.0f, 18.0f);
        putKnob (shape, cardX (0) + 44.0f, 371.0f, 23.0f, 70.0f);
        putKnob (decay, cardX (1) + 44.0f, 371.0f, 23.0f, 70.0f);
        putKnob (drop, cardX (2) + 44.0f, 371.0f, 23.0f, 70.0f);
        putKnob (tune, smallX (0, 0), 457.0f, 10.0f, 50.0f);
        putKnob (fine, smallX (0, 1), 457.0f, 10.0f, 50.0f);
        putKnob (body, smallX (0, 2), 457.0f, 10.0f, 50.0f);
        put (glideMode, 30.0f, 452.0f, 110.0f, 16.0f);
        put (glideCurve, 30.0f, 474.0f, 110.0f, 16.0f);
        putKnob (attack, smallX (1, 0), 457.0f, 10.0f, 50.0f);
        putKnob (release, smallX (1, 1), 457.0f, 10.0f, 50.0f);
        putKnob (time, smallX (2, 0), 457.0f, 10.0f, 50.0f);
        putKnob (click, smallX (2, 1), 457.0f, 10.0f, 50.0f);
        putKnob (sub, smallX (2, 2), 457.0f, 10.0f, 50.0f);
    }
private:
    void paintBody (juce::Graphics& g) override
    {
        card (g, cardRect (0), "1", "TONE");
        card (g, cardRect (1), "2", "LENGTH");
        card (g, cardRect (2), "3", "PUNCH");
        const auto& t = themeOf (*this);
        text (g, 30.0f, 441.0f, "GLIDE", col::muted, 7.5f, W::bold, -1, 0.8f);
        // the wave, drawn: the engine's own oscillator with BODY, at its SHAPE right now (MOVE, ENV and the WHEEL included)
        {
            const auto r = graphBox (0); graphFrame (g, r);
            const int w = (int) proc.getPlain ("osc_wave");
            const float sh = juce::jlimit (0.0f, 1.0f, proc.getEngine().shapeNow.load());
            std::array<float, 96> cyc {};
            oscCycle (w, sh, proc.getPlain ("body") / 100.0f, cyc.data(), (int) cyc.size());
            float pk = 1.0f;
            for (float v : cyc) pk = std::max (pk, std::abs (v));
            juce::Path p;
            for (int i = 0; i < (int) cyc.size(); ++i)
            {
                const float ph = (float) i / (float) (cyc.size() - 1);
                const float v = cyc[(size_t) i] / pk;
                const float x = r.getX() + 3.0f + (r.getWidth() - 6.0f) * ph, y = r.getCentreY() - v * (r.getHeight() - 10.0f) * 0.5f;
                if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
            }
            strokeGlow (g, p, t.hi, 1.1f, 0.7f);
        }
        // the envelope, drawn: ATTACK, then DECAY (or HOLD), then RELEASE
        {
            const auto r = graphBox (1); graphFrame (g, r);
            const bool hold = proc.getPlain ("amp_mode") > 0.5f;
            const float dec = proc.getPlain ("amp_decay") / 1000.0f;
            const float atk = proc.getPlain ("amp_attack") / 1000.0f, rel = proc.getPlain ("amp_release") / 1000.0f;
            juce::Path p;
            for (int i = 0; i <= 56; ++i)
            {
                const float tt = 3.0f * (float) i / 56.0f;
                const float a = atk > 0.0005f ? std::min (1.0f, tt / atk) : 1.0f;
                const float v = a * (hold ? (tt < 2.2f ? 1.0f : std::exp (-(tt - 2.2f) * 6.9f / std::max (0.005f, rel)))
                                          : std::exp (-tt * 6.9f / std::max (0.05f, dec)));
                const float x = r.getX() + 3.0f + (r.getWidth() - 6.0f) * (float) i / 56.0f, y = r.getBottom() - 4.0f - v * (r.getHeight() - 8.0f);
                if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
            }
            strokeGlow (g, p, t.hi, 1.1f, 0.7f);
        }
        // the pitch drop, drawn
        {
            const auto r = graphBox (2); graphFrame (g, r);
            const float tau = std::max (0.0005f, proc.getPlain ("drop_time") * 0.001f / 3.0f);
            const float amt = proc.getPlain ("drop_amt") / 48.0f;
            juce::Path p;
            for (int i = 0; i <= 56; ++i)
            {
                const float u = (float) i / 56.0f;
                const float tt = 0.6f * u * u;   // a square-root time axis, so short and long drops both show
                const float v = amt * std::exp (-tt / tau);
                const float x = r.getX() + 3.0f + (r.getWidth() - 6.0f) * (float) i / 56.0f, y = r.getBottom() - 6.0f - v * (r.getHeight() - 12.0f);
                if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
            }
            strokeGlow (g, p, t.hi, 1.1f, 0.7f);
        }
    }
    float liveSignature() const override { return std::round (proc.getEngine().shapeNow.load() * 200.0f); }
    ChoiceBox wave;
    ChoiceChips lengthMode, subOct;
    BigKnob shape, decay, drop;
    SmallKnob tune, fine, attack, release, time, click, sub, body;
    ChoiceChips glideMode;
    ChoiceBox glideCurve;
};

//============================================================================== LAYER
namespace
{
/** One cycle of the LAYER (two-operator FM with feedback), the same sum the engine runs. */
std::array<float, 128> layerCycle (int ratioIdx, float fm, float fb)
{
    static const float ratios[] = { 1.0f, 2.0f, 1.5f, 0.5f };
    const float r = ratios[juce::jlimit (0, 3, ratioIdx)];
    std::array<float, 128> out {};
    float prev = 0.0f, prev2 = 0.0f;
    const int cycles = r < 1.0f ? 2 : 1, n = 128 * cycles;
    for (int pass = 0; pass < 2; ++pass)   // run it twice so the feedback settles
        for (int i = 0; i < n; ++i)
        {
            const float ph = (float) i / 128.0f;
            const float m = std::sin (juce::MathConstants<float>::twoPi * ph * r + fb * 1.1f * 0.5f * (prev + prev2));
            prev2 = prev; prev = m;
            const float c = std::sin (juce::MathConstants<float>::twoPi * ph + 9.0f * fm * m);
            if (pass == 1 && i < 128) out[(size_t) i] = c;
        }
    return out;
}
} // namespace

class LayerEditor final : public ModuleEditor, public juce::FileDragAndDropTarget
{
public:
    explicit LayerEditor (ToxnAudioProcessor& p)
        : ModuleEditor (p, kLayer), ratio (p.apvts, "mid_ratio", { "1:1", "2:1", "3:2", "1:2" }),
          type (p.apvts, "mid_type", { "FM", "WAVETABLE" }), table (p.apvts, "wt_table"),
          level (p.apvts, "mid_level", "LEVEL"), fm (p.apvts, "mid_fm", "FM"), pos (p.apvts, "wt_pos", "POSITION"),
          moveFm (p.apvts, modId (0, kDestShape), "MOVE > FM"), movePos (p.apvts, modId (0, kDestShape), "MOVE > POS"),
          clean (p.apvts, "grit_clean", "LOW END"), fb (p.apvts, "mid_fb", "FEEDBACK"), warp (p.apvts, "wt_warp", "WARP"),
          envFm (p.apvts, modId (1, kDestShape), "ENV > FM"), envPos (p.apvts, modId (1, kDestShape), "ENV > POS"),
          noise (p.apvts, "noise_level", "NOISE"), color (p.apvts, "noise_color", "COLOR"),
          detune (p.apvts, "uni_detune", "DETUNE"), voices (p.apvts, "uni_voices", "UNISON"), spread (p.apvts, "uni_spread", "SPREAD")
    {
        ratio.setFontSize (7.5f); ratio.gap = 3;
        type.setFontSize (6.8f); type.gap = 3;
        for (auto* b : type.buttons) b->setTooltip (def ("mid_type").tip);
        table.setTooltip (def ("wt_table").tip);
        table.format = [this] (int i)
        {
            if (i == kUserTable)
                if (auto u = proc.getEngine().getUserWavetable()) return "YOURS: " + u->name.toUpperCase();
            return juce::String (def ("wt_table").choices[(size_t) i]).toUpperCase();
        };
        load.setButtonText ("LOAD");
        styleChip (load, 7.0f);
        load.setTooltip ("Load your own WAV as a wavetable. A file of 2048-sample waves plays as a full table; a single cycle works too. You can also drop a WAV here.");
        load.onClick = [this] { choose(); };
    }
    void resized() override
    {
        put (type, 30.0f, 452.0f, 110.0f, 16.0f);
        put (ratio, cardX (0) + 8.0f, 348.0f, cardW() - 16.0f, 18.0f);
        put (table, cardX (1) + 8.0f, 348.0f, cardW() - 58.0f, 18.0f);
        put (load, cardX (1) + cardW() - 46.0f, 348.0f, 38.0f, 18.0f);
        putKnob (level, cardX (0) + 44.0f, 371.0f, 23.0f, 70.0f);
        putKnob (fm, cardX (1) + 44.0f, 371.0f, 23.0f, 70.0f);
        putKnob (pos, cardX (1) + 44.0f, 371.0f, 23.0f, 70.0f);
        putKnob (detune, cardX (2) + 44.0f, 371.0f, 23.0f, 70.0f);
        putKnob (clean, smallX (0, 0), 457.0f, 10.0f, 50.0f);
        putKnob (noise, smallX (0, 1), 457.0f, 10.0f, 50.0f);
        putKnob (color, smallX (0, 2), 457.0f, 10.0f, 50.0f);
        putKnob (fb, smallX (1, 0), 457.0f, 10.0f, 50.0f);
        putKnob (warp, smallX (1, 0), 457.0f, 10.0f, 50.0f);
        putKnob (moveFm, smallX (1, 1), 457.0f, 10.0f, 50.0f);
        putKnob (movePos, smallX (1, 1), 457.0f, 10.0f, 50.0f);
        putKnob (envFm, smallX (1, 2), 457.0f, 10.0f, 50.0f);
        putKnob (envPos, smallX (1, 2), 457.0f, 10.0f, 50.0f);
        putKnob (voices, smallX (2, 0), 457.0f, 10.0f, 50.0f);
        putKnob (spread, smallX (2, 1), 457.0f, 10.0f, 50.0f);
        shownWt = -1;
        update();
    }
    void update() override
    {
        const bool wt = proc.getPlain ("mid_type") > 0.5f;
        auto cur = wt ? proc.currentWavetable() : nullptr;
        if ((int) wt != shownWt || cur.get() != shownTable)
        {
            shownWt = (int) wt; shownTable = cur.get();
            for (auto* c : std::initializer_list<juce::Component*> { &fm, &fb, &moveFm, &envFm }) c->setVisible (! wt);
            for (auto* c : std::initializer_list<juce::Component*> { &pos, &warp, &movePos, &envPos, &table, &load }) c->setVisible (wt);
            blurb = wt ? "A wavetable growl that plays with the 808. Only the mangler hears it, so your sub stays clean."
                       : "An FM growl that plays with the 808. Only the mangler hears it, so your sub stays clean.";
            table.repaint();
            repaint();
        }
    }
    bool isInterestedInFileDrag (const juce::StringArray& files) override { return files.size() == 1 && readable (juce::File (files[0])); }
    void filesDropped (const juce::StringArray& files, int, int) override { if (! files.isEmpty()) loadFile (juce::File (files[0])); }
private:
    static bool readable (const juce::File& f) { return f.existsAsFile() && f.hasFileExtension ("wav;aif;aiff;flac;ogg"); }
    void loadFile (const juce::File& f)
    {
        message = proc.loadWavetableFile (f);
        if (message.isEmpty()) lastFolder = f.getParentDirectory();
        shownWt = -1;
        update();
        repaint();
    }
    void choose()
    {
        auto dir = lastFolder;
        if (! dir.isDirectory())
            if (auto u = proc.getEngine().getUserWavetable(); u != nullptr && u->path.isNotEmpty()) dir = juce::File (u->path).getParentDirectory();
        if (! dir.isDirectory()) dir = juce::File::getSpecialLocation (juce::File::userMusicDirectory);
        chooser = std::make_unique<juce::FileChooser> ("Load a wavetable into TOXN", dir, "*.wav;*.aif;*.aiff;*.flac;*.ogg");
        juce::Component::SafePointer<LayerEditor> safe (this);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [safe] (const juce::FileChooser& fc)
                              {
                                  if (safe == nullptr) return;
                                  const auto f = fc.getResult();
                                  if (f.existsAsFile()) safe->loadFile (f);
                              });
    }
    float liveSignature() const override
    {
        const auto& e = proc.getEngine();
        return std::round (e.growlNow.load() * 200.0f) + 1000.0f * std::round (e.wtPosNow.load() * 200.0f) + 1.0e6f * std::round (e.wtWarpNow.load() * 100.0f);
    }
    void paintBody (juce::Graphics& g) override
    {
        const auto& t = themeOf (*this);
        const bool on = moduleOn();
        const bool wt = proc.getPlain ("mid_type") > 0.5f;
        auto& e = proc.getEngine();
        card (g, cardRect (0), "1", "SOURCE", on);
        card (g, cardRect (1), "2", wt ? "WAVETABLE" : "FM", on);
        card (g, cardRect (2), "3", "UNISON", on);
        text (g, 30.0f, 441.0f, "LAYER TYPE", col::muted, 7.5f, W::bold, -1, 0.8f);
        if (! wt)
            para (g, "FEEDBACK buzzes it. MOVE, ENV and GROWL push the FM.", cardX (1) + 8.0f, 349.0f, cardW() - 16.0f, 7.8f, col::label);
        para (g, "Stacks detuned copies, wide. The low end stays mono.", cardX (2) + 8.0f, 349.0f, cardW() - 16.0f, 7.8f, col::label);
        if (message.isNotEmpty())
            para (g, message, 30.0f, 474.0f, 112.0f, 6.8f, col::muted);
        // the unison stack: each copy's detune across, the outer ones lean left and right with SPREAD
        {
            const auto r = graphBox (2); graphFrame (g, r);
            const int n = (int) proc.getPlain ("uni_voices");
            const float det = proc.getPlain ("uni_detune") / 100.0f, spr = proc.getPlain ("uni_spread") / 100.0f;
            const int nx = n - 1, half = std::max (1, (nx + 1) / 2);
            const auto c = on ? t.hi : col::muted;
            g.setColour (c);
            g.fillRect (r.getCentreX() - 0.75f, r.getY() + 4.0f, 1.5f, r.getHeight() - 8.0f);
            for (int kk = 1; kk <= nx; ++kk)
            {
                const float sign = (kk & 1) ? 1.0f : -1.0f;
                const float off = sign * (float) ((kk + 1) / 2) / (float) half;
                const float x = r.getCentreX() + off * det * (r.getWidth() * 0.5f - 6.0f);
                const float h = (r.getHeight() - 8.0f) * (0.55f + 0.25f * (1.0f - std::abs (off)));
                g.setColour ((on ? t.acc : col::muted).withAlpha (0.45f + 0.5f * spr));
                g.fillRect (x - 0.75f, r.getBottom() - 4.0f - h, 1.5f, h);
            }
            if (n <= 1) text (g, r.getCentreX(), r.getCentreY() + 6.0f, "OFF", col::muted, 6.5f, W::bold, 0, 0.6f);
        }
        // one cycle of the layer, as it plays now (FM with MOVE, ENV and GROWL; or the table at its live position and warp)
        std::array<float, 128> cyc {};
        std::shared_ptr<const toxn::Wavetable> tab;
        float posNow = 0.0f, warpNow = 0.0f;
        if (wt)
        {
            tab = proc.currentWavetable();
            const bool playing = e.envNow.load() > 0.001f;
            posNow = playing ? e.wtPosNow.load() : proc.getPlain ("wt_pos") / 100.0f;
            warpNow = playing ? e.wtWarpNow.load() : proc.getPlain ("wt_warp") / 100.0f;
            if (tab != nullptr) tab->drawWave (posNow, warpNow, cyc.data(), (int) cyc.size());
        }
        else
        {
            // while it plays, the FM amount and feedback as the engine has them (MOVE, ENV, the WHEEL and GROWL included)
            const bool playing = e.envNow.load() > 0.001f;
            const float fmNow = playing ? e.wtPosNow.load() : juce::jlimit (0.0f, 1.0f, proc.getPlain ("mid_fm") / 100.0f + 0.55f * e.growlNow.load());
            const float fbNow = playing ? e.wtWarpNow.load() : proc.getPlain ("mid_fb") / 100.0f;
            cyc = layerCycle ((int) proc.getPlain ("mid_ratio"), fmNow, fbNow);
        }
        {
            const auto r = graphBox (0); graphFrame (g, r);
            float pk = 1.0e-6f;
            for (float v : cyc) pk = std::max (pk, std::abs (v));
            juce::Path p;
            for (int i = 0; i < 128; ++i)
            {
                const float x = r.getX() + 3.0f + (r.getWidth() - 6.0f) * (float) i / 127.0f, y = r.getCentreY() - cyc[(size_t) i] / pk * (r.getHeight() - 10.0f) * 0.5f;
                if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
            }
            strokeGlow (g, p, on ? t.hi : col::muted, 1.1f, 0.7f);
        }
        if (wt)
        {
            // the table: a stack of its waves, back to front, with the one playing now lit
            const auto r = graphBox (1); graphFrame (g, r);
            if (tab != nullptr && tab->numFrames > 0)
            {
                const int rows = std::min (6, tab->numFrames);
                const int lit = juce::jlimit (0, rows - 1, juce::roundToInt (posNow * (float) (rows - 1)));
                std::array<float, 48> w {};
                for (int k = rows - 1; k >= 0; --k)
                {
                    const float fp = rows > 1 ? (float) k / (float) (rows - 1) : 0.0f;
                    tab->drawWave (fp, 0.0f, w.data(), (int) w.size());
                    const float dx = (float) k * 1.8f, dy = (float) (rows - 1 - k) * 6.6f;
                    const float ww = r.getWidth() - 10.0f - (float) (rows - 1) * 1.8f, hh = 7.0f;
                    juce::Path p;
                    for (int i = 0; i < (int) w.size(); ++i)
                    {
                        const float x = r.getX() + 4.0f + dx + ww * (float) i / (float) (w.size() - 1);
                        const float y = r.getY() + 5.0f + hh + dy - juce::jlimit (-1.0f, 1.0f, w[(size_t) i]) * hh;
                        if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
                    }
                    if (k == lit) strokeGlow (g, p, on ? t.hi : col::muted, 1.1f, 0.7f);
                    else { g.setColour ((on ? t.acc : col::muted).withAlpha (0.35f)); g.strokePath (p, juce::PathStrokeType (0.7f)); }
                }
            }
        }
        else
        {
            // its harmonics: how bright the growl is
            const auto r = graphBox (1); graphFrame (g, r);
            const int bars = 16;
            for (int h = 1; h <= bars; ++h)
            {
                float re = 0.0f, im = 0.0f;
                for (int i = 0; i < 128; ++i)
                {
                    const float a = juce::MathConstants<float>::twoPi * (float) (h * i) / 128.0f;
                    re += cyc[(size_t) i] * std::cos (a); im += cyc[(size_t) i] * std::sin (a);
                }
                const float mag = std::sqrt (re * re + im * im) / 64.0f;
                const float db = juce::jlimit (0.0f, 1.0f, 1.0f + juce::Decibels::gainToDecibels (mag, -60.0f) / 48.0f);
                const float bw = (r.getWidth() - 8.0f) / (float) bars;
                const float x = r.getX() + 4.0f + bw * (float) (h - 1);
                g.setColour ((on ? t.acc : col::muted).withAlpha (0.35f + 0.65f * db));
                g.fillRect (x + 0.5f, r.getBottom() - 4.0f - db * (r.getHeight() - 8.0f), bw - 1.0f, db * (r.getHeight() - 8.0f));
            }
        }
    }
    ChoiceChips ratio, type;
    ChoiceBox table;
    juce::TextButton load;
    BigKnob level, fm, pos, detune;
    SmallKnob moveFm, movePos, clean, fb, warp, envFm, envPos, noise, color, voices, spread;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::File lastFolder;
    juce::String message;
    int shownWt = -1;
    const toxn::Wavetable* shownTable = nullptr;
};

//============================================================================== GRIT
class GritEditor final : public ModuleEditor
{
public:
    explicit GritEditor (ToxnAudioProcessor& p)
        : ModuleEditor (p, kGrit), order (p.apvts, "grit_order"), clean (p.apvts, "grit_clean", "LOW END"),
          xlo (p.apvts, "grit_xlo", "LO SPLIT"), xhi (p.apvts, "grit_xhi", "HI SPLIT")
    {
        blurb = "Three distortions: in a row, side by side, or one per band.";
        for (auto* k : { &clean, &xlo, &xhi }) { k->titleSize = 6.5f; k->valueSize = 7.5f; k->titleColour = col::muted; k->noGlow(); k->titleH = 11; k->valueH = 13; }
        auto hz = [] (float v) { return v >= 1000.0f ? juce::String (v / 1000.0f, 1) + "k" : juce::String (juce::roundToInt (v)); };
        xlo.format = hz; xhi.format = hz;
        for (int k = 0; k < kNumStages; ++k)
        {
            auto& s = stages[(size_t) k];
            s.type = std::make_unique<ChoiceBox> (p.apvts, stageId (k, "type"));
            s.drive = std::make_unique<BigKnob> (p.apvts, stageId (k, "drive"), "DRIVE");
            s.tone = std::make_unique<SmallKnob> (p.apvts, stageId (k, "tone"), "TONE");
            s.bias = std::make_unique<SmallKnob> (p.apvts, stageId (k, "bias"), "BIAS");
            s.mix = std::make_unique<SmallKnob> (p.apvts, stageId (k, "mix"), "MIX");
        }
    }
    void resized() override
    {
        put (order, 30.0f, 406.0f, 110.0f, 18.0f);
        putKnob (clean, 46.0f, 434.0f, 9.0f, 38.0f);
        putKnob (xlo, 86.0f, 434.0f, 9.0f, 38.0f);
        putKnob (xhi, 126.0f, 434.0f, 9.0f, 38.0f);
        for (int k = 0; k < kNumStages; ++k)
        {
            auto& s = stages[(size_t) k];
            put (*s.type, cardX (k) + 8.0f, 348.0f, cardW() - 16.0f, 18.0f);
            putKnob (*s.drive, cardX (k) + 44.0f, 371.0f, 23.0f, 70.0f);
            putKnob (*s.tone, smallX (k, 0), 457.0f, 10.0f, 50.0f);
            putKnob (*s.bias, smallX (k, 1), 457.0f, 10.0f, 50.0f);
            putKnob (*s.mix, smallX (k, 2), 457.0f, 10.0f, 50.0f);
        }
        update();
    }
private:
    void paintBody (juce::Graphics& g) override
    {
        const auto& t = themeOf (*this);
        text (g, 30.0f, 394.0f, "ORDER", col::muted, 7.5f, W::bold, -1, 0.8f);
        const bool bands = (int) proc.getPlain ("grit_order") == 2;
        para (g, bands ? "The SPLITS set where the lows, mids and highs meet."
                       : "LOW END keeps the sub clean under the grit.", 30.0f, 482.0f, 112.0f, 7.0f, col::label);
        static const char* bandName[] = { "LOWS", "MIDS", "HIGHS" };
        for (int k = 0; k < kNumStages; ++k)
        {
            const int type = (int) proc.getPlain (stageId (k, "type"));
            card (g, cardRect (k), juce::String (k + 1), bands ? juce::String (bandName[k]) + "  " + shortType (type) : juce::String (shortType (type)), type > 0);
            const auto r = graphBox (k); graphFrame (g, r);
            const float drive = proc.getPlain (stageId (k, "drive")) / 100.0f, bias = proc.getPlain (stageId (k, "bias")) / 100.0f;
            juce::Path p;
            for (int i = 0; i <= 60; ++i)
            {
                const float u = -1.0f + 2.0f * (float) i / 60.0f;
                const float x = r.getX() + 3.0f + (r.getWidth() - 6.0f) * (u + 1.0f) * 0.5f;
                const float y = r.getCentreY() - juce::jlimit (-1.0f, 1.0f, transfer (type, u, drive, bias)) * (r.getHeight() - 8.0f) * 0.5f;
                if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
            }
            strokeGlow (g, p, type > 0 ? t.hi : col::muted, 1.1f, type > 0 ? 0.8f : 0.0f);
        }
    }
public:
    void update() override
    {
        const bool bands = (int) proc.getPlain ("grit_order") == 2;
        if (xlo.isVisible() != bands) { xlo.setVisible (bands); xhi.setVisible (bands); repaint(); }
    }
private:
    struct Stage { std::unique_ptr<ChoiceBox> type; std::unique_ptr<Knob> drive, tone, bias, mix; };
    ChoiceBox order;
    Knob clean, xlo, xhi;
    std::array<Stage, kNumStages> stages;
};

//============================================================================== FILTER
class FilterEditor final : public ModuleEditor
{
public:
    explicit FilterEditor (ToxnAudioProcessor& p)
        : ModuleEditor (p, kFilter), type (p.apvts, "filt_type", { "LOW-PASS", "BAND-PASS", "HIGH-PASS", "NOTCH" }, true),
          cutoff (p.apvts, "filt_cutoff", "CUTOFF"), reso (p.apvts, "filt_reso", "RESO"), key (p.apvts, "filt_key", "KEY FOLLOW"),
          drive (p.apvts, "filt_drive", "DRIVE"), clean (p.apvts, "grit_clean", "LOW END")
    {
        blurb = "A resonant drive filter. Sweep it from the MOVE matrix.";
        type.gap = 4; type.setFontSize (8.0f);
        cutoff.format = [] (float v) { return v >= 1000.0f ? juce::String (v / 1000.0f, 1) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz"; };
    }
    void resized() override
    {
        put (type, 30.0f, 398.0f, 110.0f, 74.0f);
        putKnob (cutoff, cardX (0) + 44.0f, 371.0f, 23.0f, 70.0f);
        putKnob (reso, cardX (1) + 44.0f, 371.0f, 23.0f, 70.0f);
        putKnob (key, cardX (2) + 44.0f, 371.0f, 23.0f, 70.0f);
        putKnob (clean, smallX (0, 0), 457.0f, 10.0f, 50.0f);
        putKnob (drive, smallX (1, 0), 457.0f, 10.0f, 50.0f);
    }
    void update() override
    {
        const float hz = proc.getEngine().cutoffNow.load();
        if (std::abs (hz - shownHz) > 0.5f) { shownHz = hz; repaint(); }
    }
private:
    /** The filter's response in dB at f, as the engine runs it. */
    static float responseDb (float f, float fc, float q, int type)
    {
        const float w = f / fc;
        const float den = std::sqrt ((1.0f - w * w) * (1.0f - w * w) + (w / q) * (w / q));
        const float mag = type == 1 ? (w / q) / den * std::sqrt (q)
                        : type == 2 ? w * w / den
                        : type == 3 ? std::abs (1.0f - w * w) / den
                        : 1.0f / den;
        return juce::Decibels::gainToDecibels (mag, -60.0f);
    }
    void paintBody (juce::Graphics& g) override
    {
        const auto& t = themeOf (*this);
        const bool on = moduleOn();
        const int ftype = juce::jlimit (0, 3, (int) proc.getPlain ("filt_type"));
        const float r01 = proc.getPlain ("filt_reso") / 100.0f;
        const float q = 0.5f + r01 * r01 * 11.5f;
        text (g, 30.0f, 386.0f, "TYPE", col::muted, 7.5f, W::bold, -1, 0.8f);
        para (g, "LOW-PASS darkens. BAND-PASS talks. HIGH-PASS thins. NOTCH carves a hole.", 30.0f, 478.0f, 112.0f, 7.3f, col::label);
        card (g, cardRect (0), "1", "CUTOFF", on);
        card (g, cardRect (1), "2", "RESONANCE", on);
        card (g, cardRect (2), "3", "KEY + MOD", on);

        // response: the knob's setting faint, the live cutoff bright
        {
            const auto r = graphBox (0); graphFrame (g, r);
            auto curve = [&] (float fc)
            {
                juce::Path p;
                for (int i = 0; i <= 60; ++i)
                {
                    const float f = 30.0f * std::pow (600.0f, (float) i / 60.0f);
                    const float db = juce::jlimit (-36.0f, 18.0f, responseDb (f, fc, q, ftype));
                    const float x = r.getX() + 3.0f + (r.getWidth() - 6.0f) * (float) i / 60.0f;
                    const float y = r.getY() + 4.0f + (r.getHeight() - 8.0f) * (18.0f - db) / 54.0f;
                    if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
                }
                return p;
            };
            const float set = proc.getPlain ("filt_cutoff");
            g.setColour (col::muted.withAlpha (0.6f));
            g.strokePath (curve (set), juce::PathStrokeType (0.8f));
            const float live = on && proc.getEngine().envNow.load() > 0.001f ? shownHz : set;
            strokeGlow (g, curve (live), on ? t.hi : col::muted, 1.1f, on ? 0.8f : 0.0f);
        }
        // resonance: the peak at the cutoff, close up (RESO makes it ring), with DRIVE's curve faint behind it
        {
            const auto r = graphBox (1); graphFrame (g, r);
            const float d = proc.getPlain ("filt_drive") / 100.0f, gn = 1.0f + 7.0f * d;
            if (d > 0.001f)
            {
                juce::Path dp;
                for (int i = 0; i <= 40; ++i)
                {
                    const float u = -1.0f + 2.0f * (float) i / 40.0f;
                    const float y = std::tanh (u * gn) / gn * (1.0f + d);
                    const float px = r.getX() + 3.0f + (r.getWidth() - 6.0f) * (u + 1.0f) * 0.5f;
                    const float py = r.getCentreY() - juce::jlimit (-1.0f, 1.0f, y) * (r.getHeight() - 8.0f) * 0.5f;
                    if (i == 0) dp.startNewSubPath (px, py); else dp.lineTo (px, py);
                }
                g.setColour ((on ? t.acc : col::muted).withAlpha (0.35f));
                g.strokePath (dp, juce::PathStrokeType (0.8f));
            }
            juce::Path p;
            for (int i = 0; i <= 60; ++i)
            {
                const float f = 1000.0f * std::pow (2.0f, -2.5f + 5.0f * (float) i / 60.0f);   // 2.5 octaves either side
                const float db = juce::jlimit (-30.0f, 24.0f, responseDb (f, 1000.0f, q, ftype));
                const float x = r.getX() + 3.0f + (r.getWidth() - 6.0f) * (float) i / 60.0f;
                const float y = r.getY() + 4.0f + (r.getHeight() - 8.0f) * (24.0f - db) / 54.0f;
                if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
            }
            strokeGlow (g, p, on ? t.hi : col::muted, 1.1f, on ? 0.8f : 0.0f);
        }
        // where the cutoff is right now, on a 30 Hz to 18 kHz scale
        {
            const auto r = graphBox (2); graphFrame (g, r);
            const float lv = std::log (juce::jlimit (30.0f, 18000.0f, shownHz) / 30.0f) / std::log (600.0f);
            segMeter (g, { r.getX() + 22.0f, r.getY() + 6.0f, 14.0f, r.getHeight() - 12.0f }, on ? lv : 0.0f, 12, t.lo, t.acc, t.hi);
        }
        para (g, "Rings at the cutoff. DRIVE pushes the sound in harder.", cardX (1) + 8.0f, 349.0f, cardW() - 16.0f, 7.8f, col::label);
        para (g, "Cutoff follows the note. Sweep it in the MOVE matrix.", cardX (2) + 8.0f, 349.0f, cardW() - 16.0f, 7.8f, col::label);
        para (g, "Send MOVE, ENV or VELOCITY to FILTER for wah, yoi and plucks.", cardX (2) + 10.0f, 460.0f, cardW() - 20.0f, 7.3f, col::muted);
    }
    ChoiceChips type;
    BigKnob cutoff, reso, key;
    SmallKnob drive, clean;
    float shownHz = 1200.0f;
};

//============================================================================== TALK
class TalkEditor final : public ModuleEditor
{
public:
    explicit TalkEditor (ToxnAudioProcessor& p)
        : ModuleEditor (p, kTalk), mode (p.apvts, "talk_mode", { "VOWEL", "COMB", "VOWEL + COMB" }, true),
          vowel (p.apvts, "talk_vowel", "VOWEL"), comb (p.apvts, "comb_tune", "TUNE"), mix (p.apvts, "talk_mix", "MIX"),
          size (p.apvts, "talk_size", "MOUTH"), reso (p.apvts, "talk_reso", "RESO"), fb (p.apvts, "comb_fb", "FEEDBACK"),
          clean (p.apvts, "grit_clean", "LOW END"), drive (p.apvts, "post_drive", "DRIVE")
    {
        blurb = "Filters that make the bass talk. Drag the TALK PAD above to play it.";
        mode.gap = 4; mode.setFontSize (8.0f);
        vowel.format = [] (float v) { return juce::String (vowelName (v / 100.0f)) + "  " + juce::String (juce::roundToInt (v)) + "%"; };
    }
    void resized() override
    {
        put (mode, 30.0f, 406.0f, 110.0f, 74.0f);
        putKnob (vowel, cardX (0) + 44.0f, 371.0f, 23.0f, 70.0f);
        putKnob (comb, cardX (1) + 44.0f, 371.0f, 23.0f, 70.0f);
        putKnob (mix, cardX (2) + 44.0f, 371.0f, 23.0f, 70.0f);
        putKnob (size, smallX (0, 0), 457.0f, 10.0f, 50.0f);
        putKnob (reso, smallX (0, 1), 457.0f, 10.0f, 50.0f);
        putKnob (fb, smallX (1, 0), 457.0f, 10.0f, 50.0f);
        putKnob (clean, smallX (2, 0), 457.0f, 10.0f, 50.0f);
        putKnob (drive, smallX (2, 1), 457.0f, 10.0f, 50.0f);
    }
private:
    void paintBody (juce::Graphics& g) override
    {
        const auto& t = themeOf (*this);
        const int md = (int) proc.getPlain ("talk_mode");
        const bool vOn = md != 1, cOn = md != 0;
        text (g, 30.0f, 394.0f, "MODE", col::muted, 7.5f, W::bold, -1, 0.8f);
        card (g, cardRect (0), "1", "VOWEL", vOn);
        card (g, cardRect (1), "2", "COMB", cOn);
        card (g, cardRect (2), "3", "BLEND");
        // vowel letters, the one in use lit
        {
            const float v = proc.getEngine().vowelNow.load();
            static const char* vw[] = { "A", "E", "I", "O", "U" };
            for (int i = 0; i < 5; ++i)
            {
                const float x = cardX (0) + 16.0f + (cardW() - 32.0f) * (float) i / 4.0f;
                const bool near = std::abs (v - (float) i * 0.25f) < 0.125f;
                text (g, x, 349.0f, vw[i], near && vOn ? t.hi : rgb (90, 90, 104), 11.0f, W::displayBlack, 0);
            }
        }
        // the three formants
        {
            const auto r = graphBox (0); graphFrame (g, r);
            float hz[3], lv[3];
            Talk::formants (proc.getPlain ("talk_vowel") / 100.0f, proc.getPlain ("talk_size"), hz, lv);
            const float q = 2.5f + proc.getPlain ("talk_reso") / 100.0f * 14.0f;
            juce::Path p;
            for (int i = 0; i <= 60; ++i)
            {
                const float f = 100.0f * std::pow (60.0f, (float) i / 60.0f);
                float y = 0.0f;
                for (int k = 0; k < 3; ++k)
                {
                    const float d = std::log2 (f / hz[k]) * q * 0.7f;
                    y = std::max (y, lv[k] / (1.0f + d * d));
                }
                const float x = r.getX() + 3.0f + (r.getWidth() - 6.0f) * (float) i / 60.0f, yy = r.getBottom() - 4.0f - y * (r.getHeight() - 10.0f);
                if (i == 0) p.startNewSubPath (x, yy); else p.lineTo (x, yy);
            }
            strokeGlow (g, p, vOn ? t.hi : col::muted, 1.1f, vOn ? 0.8f : 0.0f);
        }
        // the comb's teeth
        {
            const auto r = graphBox (1); graphFrame (g, r);
            const float fbk = proc.getPlain ("comb_fb") / 100.0f;
            // the teeth sit at the comb's pitch and its harmonics: tune it up and they spread apart, FEEDBACK sharpens them
            const float teeth = juce::jlimit (2.0f, 24.0f, 10.0f * std::pow (2.0f, -proc.getPlain ("comb_tune") / 12.0f));
            const float fb2 = juce::jlimit (0.0f, 0.97f, fbk);
            juce::Path p;
            for (int i = 0; i <= 160; ++i)
            {
                const float u = (float) i / 160.0f;
                const float c = std::cos (juce::MathConstants<float>::twoPi * u * teeth);
                const float y = (1.0f - fb2) / std::sqrt (1.0f + fb2 * fb2 - 2.0f * fb2 * c);
                const float x = r.getX() + 3.0f + (r.getWidth() - 6.0f) * u;
                const float yy = r.getBottom() - 4.0f - juce::jlimit (0.0f, 1.0f, y * 0.95f) * (r.getHeight() - 10.0f);
                if (i == 0) p.startNewSubPath (x, yy); else p.lineTo (x, yy);
            }
            strokeGlow (g, p, cOn ? t.hi : col::muted, 1.0f, cOn ? 0.8f : 0.0f);
        }
        para (g, "Rings at the note, so it follows your melody.", cardX (1) + 8.0f, 349.0f, cardW() - 16.0f, 7.8f, col::label);
        para (g, "How much TALK you hear over the dry growl. DRIVE thickens it again.", cardX (2) + 8.0f, 349.0f, cardW() - 16.0f, 7.8f, col::label);
        // TALK's level, live
        {
            const auto r = graphBox (2); graphFrame (g, r);
            const float lv = juce::jlimit (0.0f, 1.0f, talkMeter);
            segMeter (g, { r.getX() + 22.0f, r.getY() + 6.0f, 14.0f, r.getHeight() - 12.0f }, lv, 12, t.lo, t.acc, t.hi);
        }
    }
public:
    void update() override
    {
        const float v = proc.getEngine().envNow.load() * (moduleOn() ? proc.getPlain ("talk_mix") / 100.0f : 0.0f);
        talkMeter = v > talkMeter ? v : std::max (v, talkMeter - 0.04f);
        repaint();
    }
private:
    ChoiceChips mode;
    BigKnob vowel, comb, mix;
    SmallKnob size, reso, fb, clean, drive;
    float talkMeter = 0.0f;
};

//============================================================================== MOVE
namespace
{
/** One cell of the mod matrix: drag up or down to send a source to a destination. Double-click resets it. */
class ModCell final : public juce::Slider
{
public:
    ModCell (APVTS& s, const std::string& pid) : def (findDef (pid))
    {
        setSliderStyle (juce::Slider::RotaryVerticalDrag);
        setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        setMouseDragSensitivity (160);
        setVelocityBasedMode (false);
        setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
        attach = std::make_unique<APVTS::SliderAttachment> (s, pid, *this);
        setDoubleClickReturnValue (true, def->def);
        setTooltip (juce::String (def->tip) + " Drag up or down, double-click to reset.");
        onValueChange = [this] { repaint(); };
    }
    void paint (juce::Graphics& g) override
    {
        const auto& t = themeOf (*this);
        const auto r = getLocalBounds().toFloat().reduced (0.5f);
        const float v = (float) getValue();
        const bool bipolar = def->min < 0.0f;
        const float amt = bipolar ? v / def->max : v / def->max;   // -1..1 or 0..1
        const bool live = std::abs (v) > (def->unit == "st" ? 0.05f : 0.5f);
        drawPanel (g, r, live ? col::well.interpolatedWith (t.deep, 0.5f) : col::well, live ? t.acc.withAlpha (0.55f) : rgb (40, 40, 50), 3.0f);
        const auto in = r.reduced (2.5f);
        g.setColour (t.acc.withAlpha (0.55f));
        if (bipolar)
        {
            const float cy = in.getCentreY(), h = in.getHeight() * 0.5f * std::abs (amt);
            g.fillRoundedRectangle (in.getX(), amt >= 0.0f ? cy - h : cy, in.getWidth(), std::max (0.0f, h), 1.5f);
            g.setColour (rgb (60, 60, 72)); g.fillRect (in.getX(), cy, in.getWidth(), 0.8f);
        }
        else
        {
            const float h = in.getHeight() * amt;
            g.fillRoundedRectangle (in.getX(), in.getBottom() - h, in.getWidth(), h, 1.5f);
        }
        juce::String s;
        if (! live) s = "-";
        else if (def->unit == "st") s = (v > 0.0f ? "+" : "") + juce::String (v, std::abs (v) < 10.0f && std::abs (v - std::round (v)) > 0.05f ? 1 : 0);
        else s = (bipolar && v > 0.0f ? "+" : "") + juce::String (juce::roundToInt (v));
        text (g, r.getCentreX(), r.getCentreY() - 5.0f, s, live ? juce::Colours::white : rgb (90, 90, 104), 8.0f, W::bold, 0);
    }
private:
    const ParamDef* def;
    std::unique_ptr<APVTS::SliderAttachment> attach;
};
} // namespace

class MoveEditor final : public ModuleEditor
{
public:
    explicit MoveEditor (ToxnAudioProcessor& p)
        : ModuleEditor (p, kMove), start (p.apvts, "move_retrig", { "SONG", "EACH NOTE" }, true),
          lines (p.apvts, "move_shape", { "SMOOTH", "LINE", "STEP" }), rate (p.apvts, "move_rate"),
          atk (p.apvts, "menv_attack", "ENV ATK"), dec (p.apvts, "menv_decay", "ENV DEC"),
          wheelEnv (p.apvts, "wheel_to_env", "WHEEL>ENV"),
          rate2 (p.apvts, "move2_rate"), wave2 (p.apvts, "move2_wave")
    {
        blurb = "Draw a wobble in the lane below, then route it in the matrix.";
        start.gap = 4; start.setFontSize (8.0f);
        lines.gap = 3; lines.setFontSize (7.0f);
        static const char* names[] = { "WOBBLE", "TRILL", "SAW DOWN", "SAW UP", "SQUARE", "CHOP" };
        for (int i = 0; i < 6; ++i)
        {
            auto* b = shapes.add (new juce::TextButton (names[i]));
            styleChip (*b, 7.5f);
            b->setTooltip ("Fills the MOVE lane with a " + juce::String (names[i]).toLowerCase() + " shape. You can draw over it afterwards.");
            b->onClick = [this, i] { applyShape (i); };
        }
        for (int s = 0; s < kModSources; ++s)
            for (int d = 0; d < kModDests; ++d)
            {
                const auto id = modId (s, d);
                cells[(size_t) s][(size_t) d] = id.empty() ? nullptr : std::make_unique<ModCell> (p.apvts, id);
            }
        auto ms = [] (float v) { return v >= 1000.0f ? juce::String (v / 1000.0f, 1) + " s" : juce::String (juce::roundToInt (v)) + " ms"; };
        atk.format = ms; dec.format = ms;
        wheelEnv.titleSize = 6.3f;
    }
    void resized() override
    {
        put (start, 30.0f, 406.0f, 110.0f, 48.0f);
        put (lines, 30.0f, 476.0f, 110.0f, 18.0f);
        put (rate, 164.0f, 348.0f, 176.0f, 18.0f);
        for (int i = 0; i < shapes.size(); ++i)
            put (*shapes[i], 164.0f + (float) (i % 3) * 60.0f, 380.0f + (float) (i / 3) * 26.0f, 56.0f, 21.0f);
        for (int s = 0; s < kModSources; ++s)
            for (int d = 0; d < kModDests; ++d)
                if (auto& c = cells[(size_t) s][(size_t) d])
                    put (*c, cellX (d), rowY (s), cellW() - 3.0f, cellH);
        putKnob (atk, 388.0f, 459.0f, 9.0f, 38.0f);
        putKnob (dec, 426.0f, 459.0f, 9.0f, 38.0f);
        putKnob (wheelEnv, 463.0f, 459.0f, 9.0f, 48.0f);
        put (rate2, 164.0f, 452.0f, 86.0f, 18.0f);
        put (wave2, 254.0f, 452.0f, 86.0f, 18.0f);
    }
    void update() override
    {
        auto& e = proc.getEngine();
        const bool on = moduleOn();
        const float now[kModSources] = { on ? e.moveValue.load() : 0.0f, on ? e.modEnvNow.load() : 0.0f, on ? e.velNow.load() : 0.0f,
                                         on ? e.move2Value.load() : 0.0f, e.wheelNow.load() };
        bool changed = false;
        for (int s = 0; s < kModSources; ++s)
            if (std::abs (now[s] - srcNow[(size_t) s]) > 0.01f) { srcNow[(size_t) s] = now[s]; changed = true; }
        if (changed) repaint();
    }
private:
    static constexpr float matX = 362.0f, matW = 328.0f, labelW = 58.0f;
    static float cellW() { return (matW - 20.0f - labelW) / (float) kModDests; }
    static float cellX (int d) { return matX + 10.0f + labelW + (float) d * cellW(); }
    static constexpr float cellH = 18.0f;
    static float rowY (int s) { return 355.0f + (float) s * 20.0f; }

    void applyShape (int s)
    {
        proc.beginBulkEdit();
        for (int i = 0; i < kMovePoints; ++i)
        {
            const float u = (float) i / kMovePoints;
            float v = 0.0f;
            switch (s)
            {
                case 0: v = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * u * 2.0f); break;
                case 1: v = (i % 2) == 0 ? 0.0f : 1.0f; break;
                case 2: v = 1.0f - std::fmod (u * 2.0f, 1.0f) * 1.07f; break;
                case 3: v = std::fmod (u * 2.0f, 1.0f) * 1.07f; break;
                case 4: v = i < 8 ? 1.0f : 0.0f; break;
                default: { static const float c[] = { 1, 1, 0, 1, 1, 0, 1, 0, 1, 1, 0, 1, 0, 1, 1, 0 }; v = c[i]; break; }
            }
            proc.setParamPlain (pointId (i), juce::jlimit (0.0f, 100.0f, v * 100.0f));
        }
        const float lineMode[] = { 0, 2, 1, 1, 2, 2 };
        proc.setParamPlain ("move_shape", lineMode[s]);
        proc.endBulkEdit();
    }
    void paintBody (juce::Graphics& g) override
    {
        const auto& t = themeOf (*this);
        const bool on = moduleOn();
        text (g, 30.0f, 394.0f, "START", col::muted, 7.5f, W::bold, -1, 0.8f);
        text (g, 30.0f, 464.0f, "LINES", col::muted, 7.5f, W::bold, -1, 0.8f);
        const juce::Rectangle<float> c1 (152.0f, cardY, 200.0f, cardH), c2 (matX, cardY, matW, cardH);
        card (g, c1, "1", "SHAPE");
        card (g, c2, "2", "MOD MATRIX", on);
        text (g, 164.0f, 438.0f, "MOVE 2", on ? col::text : col::muted, 7.5f, W::extraBold, -1, 0.6f);
        para (g, "A second wobble with its own rate and wave. Route it in the MOVE 2 row.", 164.0f, 476.0f, 176.0f, 7.3f, col::muted);

        // column titles
        static const char* head[] = { "PITCH", "SHAPE", "FILTER", "GROWL", "GRIT", "VOWEL", "COMB", "CHOP" };
        for (int d = 0; d < kModDests; ++d)
            text (g, cellX (d) + (cellW() - 3.0f) * 0.5f, 345.0f, head[d], col::muted, 6.0f, W::bold, 0, 0.2f);
        // rows: the source's name and what it is doing right now
        static const char* src[] = { "MOVE", "ENV", "VELOCITY", "MOVE 2", "WHEEL" };
        for (int s = 0; s < kModSources; ++s)
        {
            const float y = rowY (s);
            const bool live = on || s == kSrcWheel;   // the mod wheel works with MOVE off too
            text (g, matX + 10.0f, y + 1.0f, src[s], live ? col::text : col::muted, 7.5f, W::extraBold, -1, 0.4f);
            const juce::Rectangle<float> bar (matX + 10.0f, y + 12.5f, labelW - 12.0f, 3.0f);
            g.setColour (rgb (36, 36, 44)); g.fillRoundedRectangle (bar, 1.5f);
            g.setColour (t.acc); g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * juce::jlimit (0.0f, 1.0f, srcNow[(size_t) s])), 1.5f);
        }
        // CHOP is MOVE's alone
        for (int s = 1; s < kModSources; ++s)
        {
            const juce::Rectangle<float> r (cellX (kDestChop), rowY (s), cellW() - 3.0f, cellH);
            g.setColour (rgb (30, 30, 37)); g.fillRoundedRectangle (r, 3.0f);
        }
        // the MOD ENV's shape
        {
            const juce::Rectangle<float> r (492.0f, 468.0f, 40.0f, 32.0f);
            graphFrame (g, r);
            const float a = proc.getPlain ("menv_attack"), d = proc.getPlain ("menv_decay");
            const float total = a + d * 1.2f + 1.0f;
            juce::Path p;
            p.startNewSubPath (r.getX() + 3.0f, r.getBottom() - 3.0f);
            for (int i = 0; i <= 40; ++i)
            {
                const float tm = total * (float) i / 40.0f;
                const float v = tm < a ? tm / std::max (1.0f, a) : std::exp (-4.6f * (tm - a) / std::max (10.0f, d));
                p.lineTo (r.getX() + 3.0f + (r.getWidth() - 6.0f) * (float) i / 40.0f, r.getBottom() - 3.0f - v * (r.getHeight() - 6.0f));
            }
            strokeGlow (g, p, on ? t.hi : col::muted, 1.0f, on ? 0.7f : 0.0f);
        }
        text (g, 512.0f, 459.0f, "MOD ENV", col::muted, 6.0f, W::bold, 0, 0.6f);
        para (g, "Drag a cell to route a source, double-click to clear. ENV rises on each hit, VELOCITY follows how hard "
                 "you play, WHEEL is your mod wheel.", 542.0f, 460.0f, 140.0f, 6.8f, col::muted);
    }
    ChoiceChips start, lines;
    ChoiceBox rate;
    juce::OwnedArray<juce::TextButton> shapes;
    std::array<std::array<std::unique_ptr<ModCell>, kModDests>, kModSources> cells;
    SmallKnob atk, dec, wheelEnv;
    ChoiceBox rate2, wave2;
    std::array<float, kModSources> srcNow {};
};

//============================================================================== SQUASH
class SquashEditor final : public ModuleEditor
{
public:
    explicit SquashEditor (ToxnAudioProcessor& p)
        : ModuleEditor (p, kSquash), amt (p.apvts, "squash_amt", "SQUASH"), up (p.apvts, "squash_up", "UP"), time (p.apvts, "squash_time", "TIME"),
          low (p.apvts, "squash_low", "LOW"), mid (p.apvts, "squash_mid", "MID"), high (p.apvts, "squash_high", "HIGH")
    {
        blurb = "Heavy three-band squash that drags the grit and detail right up in your face.";
    }
    void resized() override
    {
        putKnob (amt, cardX (0) + 44.0f, 371.0f, 23.0f, 70.0f);
        putKnob (up, smallX (0, 0), 457.0f, 10.0f, 50.0f);
        putKnob (time, smallX (0, 1), 457.0f, 10.0f, 50.0f);
        SmallKnob* b[] = { &low, &mid, &high };
        for (int i = 0; i < 3; ++i) putKnob (*b[i], bandX (i), 457.0f, 10.0f, 56.0f);
    }
    void update() override
    {
        for (int b = 0; b < 3; ++b)
        {
            const float v = proc.getEngine().squashGr[(size_t) b].load();
            gr[(size_t) b] += (v - gr[(size_t) b]) * 0.35f;
        }
        repaint();
    }
private:
    static float bandX (int i) { return 335.0f + 30.0f + (float) i * (690.0f - 335.0f - 60.0f) * 0.5f; }
    void paintBody (juce::Graphics& g) override
    {
        const auto& t = themeOf (*this);
        card (g, cardRect (0), "1", "SQUASH");
        card (g, { 335.0f, cardY, 690.0f - 335.0f, cardH }, "2", "BANDS");
        para (g, "Squash pushes the loud parts down. UP lifts the quiet detail.", cardX (0) + 8.0f, 346.0f, cardW() - 16.0f, 7.5f, col::label);
        // a little curve: how a level going in comes out
        {
            const auto r = graphBox (0); graphFrame (g, r);
            const float a = proc.getPlain ("squash_amt") / 100.0f, u = proc.getPlain ("squash_up") / 100.0f;
            juce::Path p;
            for (int i = 0; i <= 50; ++i)
            {
                const float in = (float) i / 50.0f;   // 0 = -60 dB, 1 = 0 dB
                const float thr = 0.65f, ratio = 1.0f + 9.0f * a;
                float out = in > thr ? thr + (in - thr) / ratio : in;
                out += (thr - out) * u * a * 0.6f * (1.0f - in);
                out = juce::jlimit (0.0f, 1.0f, out + 0.2f * a);
                const float x = r.getX() + 3.0f + (r.getWidth() - 6.0f) * in, y = r.getBottom() - 3.0f - out * (r.getHeight() - 6.0f);
                if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
            }
            strokeGlow (g, p, t.hi, 1.1f, 0.8f);
        }
        static const char* name[] = { "below 120 Hz", "120 Hz to 2.5k", "above 2.5k" };
        for (int b = 0; b < 3; ++b)
        {
            const float cx = bandX (b);
            const juce::Rectangle<float> r (cx - 9.0f, 350.0f, 18.0f, 82.0f);
            drawPanel (g, r, col::well, rgb (36, 36, 44), 3.0f);
            const float v = juce::jlimit (-12.0f, 12.0f, gr[(size_t) b]) / 12.0f;
            const float my = r.getCentreY(), hgt = (r.getHeight() - 6.0f) * 0.5f;
            g.setColour (rgb (50, 50, 60)); g.fillRect (r.getX() + 2.0f, my, r.getWidth() - 4.0f, 1.0f);
            if (moduleOn())
            {
                const auto c = v >= 0.0f ? t.hi : t.acc;
                g.setColour (c.withAlpha (0.9f));
                if (v >= 0.0f) g.fillRect (r.getX() + 4.0f, my - hgt * v, r.getWidth() - 8.0f, hgt * v);
                else g.fillRect (r.getX() + 4.0f, my, r.getWidth() - 8.0f, -hgt * v);
            }
            text (g, cx, 437.0f, name[b], col::muted, 7.0f, W::medium, 0);
        }
        text (g, 690.0f - 12.0f, 322.0f, "up = lifted, down = squashed", col::muted, 7.0f, W::medium, 1);
    }
    BigKnob amt;
    SmallKnob up, time, low, mid, high;
    std::array<float, 3> gr {};
};

//============================================================================== PRINT
class PrintEditor final : public ModuleEditor, public juce::TooltipClient
{
public:
    explicit PrintEditor (ToxnAudioProcessor& p)
        : ModuleEditor (p, kPrint), play (p.apvts, "print_on", "PLAY PRINT"), loop (p.apvts, "print_loop", "LOOP"),
          length (p.apvts, "print_len", { "1 BEAT", "2 BEATS", "1 BAR", "2 BARS" })
    {
        blurb = "Prints the sound into a new layer, so the whole chain can mangle it again.";
        printButton.setButtonText ("PRINT");
        printButton.setToggleState (true, juce::dontSendNotification);
        printButton.setClickingTogglesState (false);
        styleChip (printButton, 11.0f);
        printButton.getProperties().set ("glow", true);
        printButton.setTooltip ("PRINT: records one note at C1 (MIDI note 36) through the whole chain, then plays that recording instead of the 808. "
                                "Press it again while PLAY PRINT is on to print over it and stack another layer.");
        printButton.onClick = [this] { proc.printSound(); repaint(); };
        clear.setButtonText ("CLEAR");
        styleChip (clear, 9.0f);
        clear.setTooltip ("Throws the print away and goes back to the 808.");
        clear.onClick = [this] { proc.clearPrint(); repaint(); };
        play.getProperties().set ("fontSize", 9.0f);
        loop.getProperties().set ("fontSize", 9.0f);
        length.setFontSize (7.5f); length.gap = 3;
    }
    void resized() override
    {
        put (printButton, 164.0f, 328.0f, 104.0f, 30.0f);
        put (play, 276.0f, 328.0f, 96.0f, 30.0f);
        put (loop, 380.0f, 328.0f, 64.0f, 30.0f);
        put (clear, 452.0f, 328.0f, 64.0f, 30.0f);
        put (length, 212.0f, 368.0f, 236.0f, 18.0f);
    }
    juce::String getTooltip() override
    {
        return "The print: what PLAY PRINT plays. It follows your notes, so play it like the 808.";
    }
    void update() override
    {
        auto pd = proc.getPrint();
        if (pd.get() != shown)
        {
            shown = pd.get();
            peaks.clear();
            if (pd != nullptr && ! pd->samples.empty())
            {
                const int cols = 500;
                peaks.resize (cols);
                const size_t n = pd->samples.size();
                for (int c = 0; c < cols; ++c)
                {
                    const size_t a = n * (size_t) c / cols, b = std::max (a + 1, n * (size_t) (c + 1) / cols);
                    float mn = 0.0f, mx = 0.0f;
                    for (size_t i = a; i < b && i < n; ++i) { mn = std::min (mn, pd->samples[i]); mx = std::max (mx, pd->samples[i]); }
                    peaks[(size_t) c] = { mn, mx };
                }
                layers = pd->layers;
                seconds = (float) ((double) n / pd->sampleRate);
            }
            else { layers = 0; seconds = 0.0f; }
        }
        playhead = proc.getEngine().printPlayhead.load();
        repaint();
    }
private:
    void paintBody (juce::Graphics& g) override
    {
        const auto& t = themeOf (*this);
        drawPanel (g, { 152.0f, cardY, 538.0f, cardH }, cardFill, cardEdge, 6.0f);
        text (g, 164.0f, 372.0f, "LENGTH", col::muted, 7.5f, W::bold, -1, 0.8f);
        const juce::String info = layers == 0 ? juce::String ("NOTHING PRINTED YET")
                                              : juce::String (layers) + (layers == 1 ? " LAYER" : " LAYERS") + "  /  " + juce::String (seconds, 2) + " s";
        text (g, 678.0f, 372.0f, info, layers > 0 ? t.hi : col::muted, 8.0f, W::bold, 1, 0.6f);
        text (g, 678.0f, 334.0f, "records at C1,", col::muted, 7.5f, W::medium, 1);
        text (g, 678.0f, 345.0f, "plays at your note", col::muted, 7.5f, W::medium, 1);

        const juce::Rectangle<float> r (164.0f, 396.0f, 514.0f, 104.0f);
        drawPanel (g, r, col::well, rgb (36, 36, 44), 4.0f);
        g.setColour (rgb (32, 32, 40)); g.fillRect (r.getX(), r.getCentreY(), r.getWidth(), 1.0f);
        if (peaks.empty())
        {
            text (g, r.getCentreX(), r.getCentreY() - 14.0f, "PRESS PRINT", col::label, 9.0f, W::bold, 0, 1.6f);
            text (g, r.getCentreX(), r.getCentreY() + 2.0f, "it records one note through the chain, ready to mangle again", col::muted, 8.0f, W::medium, 0);
            return;
        }
        const float dx = (r.getWidth() - 8.0f) / (float) peaks.size(), half = (r.getHeight() - 12.0f) * 0.5f;
        juce::Path band;
        band.startNewSubPath (r.getX() + 4.0f, r.getCentreY() - peaks[0].second * half);
        for (size_t i = 1; i < peaks.size(); ++i) band.lineTo (r.getX() + 4.0f + dx * (float) i, r.getCentreY() - juce::jlimit (-1.0f, 1.0f, peaks[i].second) * half);
        for (size_t i = peaks.size(); i-- > 0;) band.lineTo (r.getX() + 4.0f + dx * (float) i, r.getCentreY() - juce::jlimit (-1.0f, 1.0f, peaks[i].first) * half);
        band.closeSubPath();
        const bool on = proc.getPlain ("print_on") > 0.5f;
        g.setColour ((on ? t.acc : col::muted).withAlpha (0.35f)); g.fillPath (band);
        g.setColour (on ? t.hi : col::label); g.strokePath (band, juce::PathStrokeType (0.8f));
        if (playhead >= 0.0f && on)
        {
            const float x = r.getX() + 4.0f + (r.getWidth() - 8.0f) * juce::jlimit (0.0f, 1.0f, playhead);
            g.setColour (juce::Colours::white); g.fillRect (x, r.getY() + 2.0f, 1.0f, r.getHeight() - 4.0f);
        }
    }
    juce::TextButton printButton, clear;
    ParamToggle play, loop;
    ChoiceChips length;
    const PrintData* shown = nullptr;
    std::vector<std::pair<float, float>> peaks;
    int layers = 0;
    float seconds = 0.0f, playhead = -1.0f;
};

//============================================================================== SAMPLE
class SampleEditor final : public ModuleEditor, public juce::FileDragAndDropTarget, public juce::TooltipClient
{
public:
    explicit SampleEditor (ToxnAudioProcessor& p)
        : ModuleEditor (p, kSample),
          route (p.apvts, "smp_route", { "CLEAN", "MANGLE" }), keys (p.apvts, "smp_keys", { "FOLLOW", "FIXED" }),
          mode (p.apvts, "smp_mode", { "ONE-SHOT", "HOLD" }),
          level (p.apvts, "smp_level", "LEVEL"), root (p.apvts, "smp_root", "ROOT"), tune (p.apvts, "smp_tune", "TUNE"),
          start (p.apvts, "smp_start", "START"), lowCut (p.apvts, "smp_lowcut", "LOW CUT")
    {
        blurb = "Your own sound, played with each note beside the 808. Load a file or drop one here.";
        load.setButtonText ("LOAD");
        load.setToggleState (true, juce::dontSendNotification);
        load.setClickingTogglesState (false);
        styleChip (load, 11.0f);
        load.getProperties().set ("glow", true);
        load.setTooltip ("Pick a WAV, AIFF, FLAC, OGG or MP3 to play with your notes. Up to 10 seconds, mixed to mono. You can also drop a file on this panel.");
        load.onClick = [this] { choose(); };
        clear.setButtonText ("CLEAR");
        styleChip (clear, 9.0f);
        clear.setTooltip ("Takes your sound out and switches SAMPLE off.");
        clear.onClick = [this] { proc.clearSample(); message = {}; repaint(); };
        for (auto* c : { &route, &keys, &mode }) { c->setFontSize (7.5f); c->gap = 3; }
    }
    void resized() override
    {
        put (load, 164.0f, 328.0f, 92.0f, 28.0f);
        put (clear, 264.0f, 328.0f, 64.0f, 28.0f);
        put (route, 212.0f, 446.0f, 124.0f, 17.0f);
        put (keys, 212.0f, 468.0f, 124.0f, 17.0f);
        put (mode, 212.0f, 490.0f, 124.0f, 17.0f);
        const float x0 = 380.0f, step = 74.0f;
        putKnob (level, x0, 445.0f, 11.0f, 56.0f);
        putKnob (root, x0 + step, 445.0f, 11.0f, 56.0f);
        putKnob (tune, x0 + step * 2.0f, 445.0f, 11.0f, 56.0f);
        putKnob (start, x0 + step * 3.0f, 445.0f, 11.0f, 56.0f);
        putKnob (lowCut, x0 + step * 4.0f, 445.0f, 11.0f, 56.0f);
    }
    juce::String getTooltip() override
    {
        return "Your sound. Drop an audio file here to load it. The light line is where START begins it, the white line is where it's playing.";
    }
    bool isInterestedInFileDrag (const juce::StringArray& files) override
    {
        for (auto& f : files) if (readable (juce::File (f))) return true;
        return false;
    }
    void fileDragEnter (const juce::StringArray&, int, int) override { dropping = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { dropping = false; repaint(); }
    void filesDropped (const juce::StringArray& files, int, int) override
    {
        dropping = false;
        for (auto& f : files) if (readable (juce::File (f))) { loadFile (juce::File (f)); break; }
        repaint();
    }
    void update() override
    {
        auto sd = proc.getSample();
        if (sd.get() != shown)
        {
            shown = sd.get();
            peaks.clear();
            name = {}; seconds = 0.0f;
            if (sd != nullptr && ! sd->samples.empty())
            {
                const int cols = 500;
                peaks.resize (cols);
                const size_t n = sd->samples.size();
                for (int c = 0; c < cols; ++c)
                {
                    const size_t a = n * (size_t) c / cols, b = std::max (a + 1, n * (size_t) (c + 1) / cols);
                    float mn = 0.0f, mx = 0.0f;
                    for (size_t i = a; i < b && i < n; ++i) { mn = std::min (mn, sd->samples[i]); mx = std::max (mx, sd->samples[i]); }
                    peaks[(size_t) c] = { mn, mx };
                }
                name = sd->name;
                seconds = (float) ((double) n / sd->sampleRate);
            }
        }
        playhead = proc.getEngine().samplePlayhead.load();
        repaint();
    }
private:
    static bool readable (const juce::File& f)
    {
        return f.existsAsFile() && f.hasFileExtension ("wav;aif;aiff;flac;ogg;mp3");
    }
    void loadFile (const juce::File& f)
    {
        message = proc.loadSampleFile (f);
        if (message.isEmpty()) lastFolder = f.getParentDirectory();
        update();
    }
    void choose()
    {
        auto dir = lastFolder;
        if (! dir.isDirectory())
            if (auto sd = proc.getSample(); sd != nullptr && sd->path.isNotEmpty()) dir = juce::File (sd->path).getParentDirectory();
        if (! dir.isDirectory()) dir = juce::File::getSpecialLocation (juce::File::userMusicDirectory);
        chooser = std::make_unique<juce::FileChooser> ("Load a sound into TOXN", dir, "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
        juce::Component::SafePointer<SampleEditor> safe (this);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [safe] (const juce::FileChooser& fc)
                              {
                                  if (safe == nullptr) return;
                                  const auto f = fc.getResult();
                                  if (f.existsAsFile()) safe->loadFile (f);
                              });
    }
    void paintBody (juce::Graphics& g) override
    {
        const auto& t = themeOf (*this);
        const bool on = moduleOn();
        drawPanel (g, { 152.0f, cardY, 538.0f, cardH }, cardFill, cardEdge, 6.0f);

        // what's loaded, or why it didn't load
        if (message.isNotEmpty())
        {
            g.setColour (rgb (255, 120, 110));
            g.setFont (LnF::inter (W::bold, 8.0f));
            g.drawFittedText (message, juce::Rectangle<int> (340, 326, 338, 32), juce::Justification::centredRight, 2);
        }
        else if (peaks.empty())
            text (g, 678.0f, 337.0f, "NO SOUND LOADED", col::muted, 8.0f, W::bold, 1, 0.6f);
        else
        {
            g.setColour (on ? t.hi : col::label);
            g.setFont (LnF::inter (W::bold, 9.0f));
            g.drawText (name.toUpperCase(), juce::Rectangle<float> (340.0f, 327.0f, 338.0f, 14.0f), juce::Justification::centredRight, true);
            text (g, 678.0f, 344.0f, juce::String (seconds, 2) + " s  /  mono  /  saved with your song", col::muted, 7.5f, W::medium, 1);
        }

        // the waveform
        const juce::Rectangle<float> r (164.0f, 366.0f, 514.0f, 70.0f);
        drawPanel (g, r, col::well, dropping ? t.acc : rgb (36, 36, 44), 4.0f);
        g.setColour (rgb (32, 32, 40)); g.fillRect (r.getX(), r.getCentreY(), r.getWidth(), 1.0f);
        if (peaks.empty())
        {
            text (g, r.getCentreX(), r.getCentreY() - 13.0f, dropping ? "DROP IT" : "DROP A SOUND HERE", dropping ? t.acc : col::label, 9.0f, W::bold, 0, 1.6f);
            text (g, r.getCentreX(), r.getCentreY() + 3.0f, "a one-shot, a texture, a vocal: it plays with every note", col::muted, 8.0f, W::medium, 0);
        }
        else
        {
            const float x0 = r.getX() + 4.0f, w = r.getWidth() - 8.0f;
            const float dx = w / (float) peaks.size(), half = (r.getHeight() - 10.0f) * 0.5f;
            juce::Path band;
            band.startNewSubPath (x0, r.getCentreY() - peaks[0].second * half);
            for (size_t i = 1; i < peaks.size(); ++i) band.lineTo (x0 + dx * (float) i, r.getCentreY() - juce::jlimit (-1.0f, 1.0f, peaks[i].second) * half);
            for (size_t i = peaks.size(); i-- > 0;) band.lineTo (x0 + dx * (float) i, r.getCentreY() - juce::jlimit (-1.0f, 1.0f, peaks[i].first) * half);
            band.closeSubPath();
            g.setColour ((on ? t.acc : col::muted).withAlpha (0.35f)); g.fillPath (band);
            g.setColour (on ? t.hi : col::label); g.strokePath (band, juce::PathStrokeType (0.8f));
            // START: the part before it is skipped
            const float st = juce::jlimit (0.0f, 0.9f, proc.getPlain ("smp_start") / 100.0f);
            if (st > 0.0f)
            {
                g.setColour (col::well.withAlpha (0.7f));
                g.fillRect (x0, r.getY() + 1.0f, w * st, r.getHeight() - 2.0f);
                g.setColour (t.acc.withAlpha (0.8f));
                g.fillRect (x0 + w * st, r.getY() + 2.0f, 1.0f, r.getHeight() - 4.0f);
            }
            if (playhead >= 0.0f && on)
            {
                const float x = x0 + w * juce::jlimit (0.0f, 1.0f, playhead);
                g.setColour (juce::Colours::white); g.fillRect (x, r.getY() + 2.0f, 1.0f, r.getHeight() - 4.0f);
            }
            if (dropping) text (g, r.getCentreX(), r.getCentreY() - 6.0f, "DROP TO SWAP IT", t.acc, 9.0f, W::bold, 0, 1.6f);
        }

        text (g, 164.0f, 449.0f, "GOES TO", col::muted, 7.0f, W::bold, -1, 0.6f);
        text (g, 164.0f, 471.0f, "PITCH", col::muted, 7.0f, W::bold, -1, 0.6f);
        text (g, 164.0f, 493.0f, "PLAYS", col::muted, 7.0f, W::bold, -1, 0.6f);
    }
    juce::TextButton load, clear;
    ChoiceChips route, keys, mode;
    SmallKnob level, root, tune, start, lowCut;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::File lastFolder;
    const SampleData* shown = nullptr;
    std::vector<std::pair<float, float>> peaks;
    juce::String name, message;
    float seconds = 0.0f, playhead = -1.0f;
    bool dropping = false;
};

//============================================================================== MACROS
MacroPanel::MacroPanel (ToxnAudioProcessor& p) : proc (p)
{
    for (int k = 0; k < kNumMacros; ++k)
    {
        auto* kn = knobs.add (new Knob (p.apvts, "macro" + std::to_string (k + 1), "MACRO " + juce::String (k + 1)));
        kn->titleSize = 8.0f; kn->valueSize = 10.0f; kn->brightValue = true; kn->titleH = 14; kn->valueH = 16;
    }
    update();
}

float MacroPanel::cardW4() { return (690.0f - 152.0f - 3.0f * 8.0f) / 4.0f; }
float MacroPanel::cardX4 (int k) { return 152.0f + (float) k * (cardW4() + 8.0f); }
float MacroPanel::rowY (int r) { return 414.0f + (float) r * 11.5f; }
juce::Rectangle<float> MacroPanel::depthBar (int k, int r) const { return { cardX4 (k) + cardW4() - 54.0f, rowY (r) + 2.5f, 36.0f, 5.0f }; }
juce::Rectangle<float> MacroPanel::removeBox (int k, int r) const { return { cardX4 (k) + cardW4() - 15.0f, rowY (r), 10.0f, 10.0f }; }

void MacroPanel::resized()
{
    for (int k = 0; k < knobs.size(); ++k)
        putKnob (*knobs[k], cardX4 (k) + cardW4() * 0.5f, 340.0f, 20.0f, 70.0f);
}

void MacroPanel::update()
{
    bool changed = false;
    if (proc.macroSerial() != seenSerial)
    {
        seenSerial = proc.macroSerial();
        for (int k = 0; k < kNumMacros; ++k)
        {
            rows[(size_t) k].clear();
            for (const auto& t : proc.macroTargets (k)) rows[(size_t) k].push_back ({ t.id, t.depth, t.slot });
        }
        changed = true;
    }
    for (int k = 0; k < kNumMacros; ++k)
    {
        const float v = proc.getPlain ("macro" + std::to_string (k + 1));
        if (std::abs (v - shownVal[(size_t) k]) > 0.05f) { shownVal[(size_t) k] = v; changed = true; }
    }
    if (changed) repaint();
}

void MacroPanel::paintBoard (juce::Graphics& g)
{
    const auto& t = themeOf (*this);
    drawPanel (g, box(), rgb (22, 22, 27), col::edge, 6.0f);
    text (g, 30.0f, 314.0f, "MACROS", t.acc, 20.0f, W::displayBlack, -1, 0.5f);
    para (g, "One knob, many moves. Right-click any knob and pick Assign to Macro, then set how far it goes here. "
             "MIDI learn a macro to play it from your controller.", 30.0f, 342.0f, 112.0f, 8.8f, col::label);
    for (int k = 0; k < kNumMacros; ++k)
    {
        const juce::Rectangle<float> r (cardX4 (k), cardY, cardW4(), cardH);
        drawPanel (g, r, rgb (27, 27, 33), rgb (44, 44, 54), 6.0f);
        const auto& list = rows[(size_t) k];
        const float amt = shownVal[(size_t) k] / 100.0f;
        text (g, r.getX() + 8.0f, 402.0f, list.empty() ? "NOTHING ON IT" : juce::String ((int) list.size()) + " OF " + juce::String (kMacroSlots),
              col::muted, 6.3f, W::bold, -1, 0.6f);
        if (list.empty())
            para (g, "Right-click a knob anywhere and pick Assign to Macro " + juce::String (k + 1) + ".", r.getX() + 8.0f, 418.0f, r.getWidth() - 16.0f, 7.2f, col::muted);
        for (int i = 0; i < (int) list.size(); ++i)
        {
            const auto& row = list[(size_t) i];
            const float y = rowY (i);
            const auto* d = findDef (row.id);
            juce::String nm = d != nullptr ? juce::String (d->name).toUpperCase() : juce::String (row.id);
            if (nm.length() > 13) nm = nm.substring (0, 12) + ".";
            text (g, r.getX() + 8.0f, y, nm, col::text, 6.6f, W::bold, -1, 0.2f);
            const auto bar = depthBar (k, i);
            g.setColour (rgb (36, 36, 44)); g.fillRoundedRectangle (bar, 2.0f);
            const float mid = bar.getCentreX(), half = bar.getWidth() * 0.5f;
            const float x0 = std::min (mid, mid + half * row.depth), w = std::abs (half * row.depth);
            g.setColour (t.acc.withAlpha (0.55f)); g.fillRoundedRectangle (x0, bar.getY(), std::max (1.0f, w), bar.getHeight(), 2.0f);
            g.setColour (t.hi); g.fillRoundedRectangle (std::min (mid, mid + half * row.depth * amt), bar.getY(), std::max (1.0f, w * amt), bar.getHeight(), 2.0f);
            g.setColour (col::muted.withAlpha (0.6f)); g.fillRect (mid - 0.5f, bar.getY() - 1.0f, 1.0f, bar.getHeight() + 2.0f);
            const auto xb = removeBox (k, i);
            g.setColour (col::muted);
            g.drawLine (xb.getX() + 2.5f, xb.getY() + 2.5f, xb.getRight() - 2.5f, xb.getBottom() - 2.5f, 1.0f);
            g.drawLine (xb.getRight() - 2.5f, xb.getY() + 2.5f, xb.getX() + 2.5f, xb.getBottom() - 2.5f, 1.0f);
        }
    }
}

void MacroPanel::mouseDown (const juce::MouseEvent& e)
{
    const auto pos = e.position + getPosition().toFloat();
    dragMacro = dragRow = -1;
    for (int k = 0; k < kNumMacros; ++k)
        for (int i = 0; i < (int) rows[(size_t) k].size(); ++i)
        {
            if (removeBox (k, i).expanded (2.0f).contains (pos)) { proc.unassignMacro (rows[(size_t) k][(size_t) i].id); update(); return; }
            if (depthBar (k, i).expanded (3.0f, 4.0f).contains (pos))
            {
                dragMacro = k; dragRow = i; dragStart = rows[(size_t) k][(size_t) i].depth;
                return;
            }
        }
}

void MacroPanel::mouseDrag (const juce::MouseEvent& e)
{
    if (dragMacro < 0) return;
    auto& row = rows[(size_t) dragMacro][(size_t) dragRow];
    const float d = juce::jlimit (-1.0f, 1.0f, dragStart + (float) e.getDistanceFromDragStartX() / 60.0f - (float) e.getDistanceFromDragStartY() / 120.0f);
    row.depth = d;
    proc.setMacroDepth (dragMacro, row.slot, d);
    repaint();
}

void MacroPanel::mouseUp (const juce::MouseEvent&) { dragMacro = dragRow = -1; }

void MacroPanel::mouseDoubleClick (const juce::MouseEvent& e)
{
    const auto pos = e.position + getPosition().toFloat();
    for (int k = 0; k < kNumMacros; ++k)
        for (int i = 0; i < (int) rows[(size_t) k].size(); ++i)
            if (depthBar (k, i).expanded (3.0f, 4.0f).contains (pos))
            {
                auto& row = rows[(size_t) k][(size_t) i];
                row.depth = 0.5f;
                proc.setMacroDepth (k, row.slot, 0.5f);
                repaint();
                return;
            }
}


std::unique_ptr<ModuleEditor> makeModuleEditor (ToxnAudioProcessor& p, int m)
{
    switch (m)
    {
        case kLayer:  return std::make_unique<LayerEditor> (p);
        case kGrit:   return std::make_unique<GritEditor> (p);
        case kFilter: return std::make_unique<FilterEditor> (p);
        case kTalk:   return std::make_unique<TalkEditor> (p);
        case kMove:   return std::make_unique<MoveEditor> (p);
        case kSquash: return std::make_unique<SquashEditor> (p);
        case kPrint:  return std::make_unique<PrintEditor> (p);
        case kSample: return std::make_unique<SampleEditor> (p);
        default:      return std::make_unique<CoreEditor> (p);
    }
}

//============================================================================== MASTER
GrowlFader::GrowlFader (APVTS& s)
{
    learnId = "growl";
    setSliderStyle (juce::Slider::LinearVertical);
    setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    setSliderSnapsToMousePosition (false);
    setVelocityBasedMode (false);
    setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
    attach = std::make_unique<APVTS::SliderAttachment> (s, "growl", *this);
    setDoubleClickReturnValue (true, 0.0);
    setTooltip (def ("growl").tip);
    onValueChange = [this] { repaint(); };
}

juce::Rectangle<float> GrowlFader::trackArea() const
{
    auto r = getLocalBounds().toFloat();
    return { r.getX() + 6.0f, r.getY() + 7.0f, 12.0f, r.getHeight() - 14.0f };
}

void GrowlFader::paint (juce::Graphics& g)
{
    const auto& t = themeOf (*this);
    const auto tr = trackArea();
    const float v = (float) (getValue() / 100.0);
    drawPanel (g, tr, col::well, rgb (40, 40, 50), 4.0f);
    auto yAt = [&] (float u) { return tr.getBottom() - 2.0f - (tr.getHeight() - 4.0f) * u; };
    // where the mouth is: U at the bottom, O halfway, A at the top
    const juce::Rectangle<float> in = tr.reduced (2.0f);
    if (v > 0.0f)
    {
        juce::ColourGradient grad (t.lo, 0.0f, in.getBottom(), t.hi, 0.0f, in.getY(), false);
        grad.addColour (0.55, t.acc);
        g.setGradientFill (grad);
        g.fillRoundedRectangle (in.withTop (yAt (v)), 2.5f);
    }
    struct Z { float at; const char* name; };
    const Z zones[] = { { 0.0f, "U" }, { 0.5f, "O" }, { 0.85f, "A" } };
    for (auto& z : zones)
    {
        const float y = yAt (z.at);
        if (z.at > 0.0f) { g.setColour (rgb (90, 90, 104)); g.fillRect (tr.getRight() + 2.0f, y, 4.0f, 1.0f); }
        const float ty = z.at > 0.0f ? y - 9.0f : yAt (0.27f) - 4.0f;
        text (g, tr.getRight() + 8.0f, ty, z.name, v >= z.at && v > 0.0f ? col::text : rgb (100, 100, 112), 6.0f, W::bold, -1, 0.5f);
    }
    // the cap
    const float cy = yAt (v);
    const juce::Rectangle<float> cap (tr.getX() - 5.0f, cy - 4.0f, tr.getWidth() + 10.0f, 8.0f);
    drawGlow (g, cap, t.acc, 3.0f, 4.0f, 0.6f + v);
    g.setColour (juce::Colours::white); g.fillRoundedRectangle (cap, 2.5f);
    g.setColour (t.acc); g.fillRect (cap.getX() + 3.0f, cy - 0.5f, cap.getWidth() - 6.0f, 1.0f);
    // where the modulation has it right now
    if (live >= 0.0f && std::abs (live - v) > 0.01f)
    {
        const float ly = yAt (live);
        drawGlow (g, { tr.getCentreX() - 2.5f, ly - 2.5f, 5.0f, 5.0f }, t.hi, 3.0f, 4.0f, 1.0f);
        g.setColour (t.hi); g.fillEllipse (tr.getCentreX() - 2.5f, ly - 2.5f, 5.0f, 5.0f);
    }
}

MasterPanel::MasterPanel (ToxnAudioProcessor& p)
    : proc (p), mangle (p.apvts, "mangle"), mono (p.apvts, "mono_below", "SUB MONO"), width (p.apvts, "width"), clip (p.apvts, "clip"),
      growl (p.apvts)
{
    mangle.showTitle = false; mangle.showValue = false;
    mangle.track (2.0f);
    for (auto* k : { &mono, &width, &clip }) { k->titleSize = 7.0f; k->valueSize = 8.0f; k->titleColour = col::muted; k->noGlow(); }
}

void MasterPanel::update()
{
    auto& e = proc.getEngine();
    for (int c = 0; c < 2; ++c)
    {
        const float v = juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (e.outPeakCh[(size_t) c].exchange (0.0f), -60.0f) + 48.0f) / 48.0f);
        auto& l = lvl[(size_t) c];
        l = v > l ? v : std::max (v, l - 0.025f);
        if (v >= pk[(size_t) c]) { pk[(size_t) c] = v; hold[(size_t) c] = 40; }
        else if (hold[(size_t) c] > 0) --hold[(size_t) c];
        else pk[(size_t) c] = std::max (l, pk[(size_t) c] - 0.015f);
    }
    growl.live = e.envNow.load() > 0.001f ? e.growlNow.load() : -1.0f;
    repaint();
}

void MasterPanel::resized()
{
    put (mangle, 762.0f, 348.0f, 72.0f, 72.0f);
    put (growl, 904.0f, 346.0f, 60.0f, 94.0f);
    putKnob (mono, 748.0f, 465.0f, 10.0f, 56.0f);
    putKnob (width, 812.0f, 465.0f, 10.0f, 56.0f);
    putKnob (clip, 876.0f, 465.0f, 10.0f, 56.0f);
}

void MasterPanel::paintBoard (juce::Graphics& g)
{
    const auto& t = themeOf (*this);
    drawPanel (g, box(), col::panel.interpolatedWith (t.deep, 0.35f), col::edge.interpolatedWith (t.acc, 0.35f), 6.0f);
    text (g, 722.0f, 316.0f, "MASTER", col::text, 9.5f, W::extraBold, -1, 2.4f);
    text (g, 970.0f, 317.0f, "after the chain", col::muted, 7.5f, W::medium, 1);
    text (g, 798.0f, 332.0f, "MANGLE", col::text, 10.0f, W::extraBold, 0, 1.4f);
    text (g, 798.0f, 424.0f, juce::String (juce::roundToInt (proc.getPlain ("mangle"))) + "%", col::text, 15.0f, W::bold, 0);
    text (g, 798.0f, 445.0f, "pushes every module at once", col::muted, 8.0f, W::medium, 0);
    g.setColour (col::edge.interpolatedWith (t.acc, 0.25f));
    g.fillRect (878.0f, 330.0f, 1.0f, 122.0f);
    text (g, 932.0f, 332.0f, "GROWL", col::text, 10.0f, W::extraBold, 0, 1.4f);
    text (g, 922.0f, 442.0f, juce::String (juce::roundToInt (proc.getPlain ("growl"))) + "%", proc.getPlain ("growl") > 0.5f ? t.hi : col::text, 11.0f, W::bold, 0);
    g.setColour (col::edge.interpolatedWith (t.acc, 0.25f));
    g.fillRect (722.0f, 460.0f, 248.0f, 1.0f);
    for (int c = 0; c < 2; ++c)
        segMeter (g, { 944.0f + (float) c * 10.0f, 466.0f, 7.0f, 38.0f }, lvl[(size_t) c], 14, t.lo, t.acc, juce::Colours::white, 1.2f,
                  pk[(size_t) c] > 0.02f ? pk[(size_t) c] : -1.0f);
    text (g, 954.0f, 507.0f, "OUT", col::muted, 6.5f, W::bold, 0);
}

//============================================================================== 808 CORE
CorePanel::CorePanel (ToxnAudioProcessor& p)
    : proc (p), wave (p.apvts, "osc_wave", { "SINE", "TRI", "SQR", "SAW", "FM" }),
      decay (p.apvts, "amp_decay", "DECAY"), drop (p.apvts, "drop_amt", "DROP"), time (p.apvts, "drop_time", "TIME"),
      click (p.apvts, "click", "CLICK"), sub (p.apvts, "sub_level", "SUB"), body (p.apvts, "body", "BODY")
{
    wave.gap = 4; wave.setFontSize (8.0f);
    body.noGlow();
    for (auto* k : { &decay, &drop, &time, &click, &sub, &body }) { k->titleSize = 7.0f; k->valueSize = 8.5f; k->brightValue = true; k->titleH = 12; k->valueH = 14; }
    time.noGlow(); click.noGlow(); sub.noGlow();
    drop.format = [] (float v) { return "+" + juce::String (juce::roundToInt (v)); };
    time.format = [] (float v) { return v >= 1000.0f ? juce::String (v / 1000.0f, 1) + "s" : juce::String (juce::roundToInt (v)) + "ms"; };
    decay.format = [this] (float v)
    {
        if (proc.getPlain ("amp_mode") > 0.5f) return juce::String ("HOLD");
        return v >= 1000.0f ? juce::String (v / 1000.0f, 1) + " s" : juce::String (juce::roundToInt (v)) + " ms";
    };
}

void CorePanel::paintBoard (juce::Graphics& g)
{
    const auto& t = themeOf (*this);
    drawPanel (g, box(), editorFill, col::edge, 6.0f);
    const float r = text (g, 30.0f, 538.0f, "808 CORE", t.acc, 9.5f, W::extraBold, -1, 1.6f);
    text (g, r + 10.0f, 539.0f, "the bass before any mangling", col::muted, 7.5f, W::medium);
    text (g, 30.0f, 582.0f, "PLAY IT FROM A MIDI CLIP.", col::muted, 7.0f, W::bold, -1, 0.6f);
    text (g, 30.0f, 594.0f, "Overlap notes and it glides.", col::label, 8.0f, W::medium);   // GLIDE ALWAYS lives in the 808 module
    text (g, 30.0f, 606.0f, "Click and sub layers built in.", col::label, 8.0f, W::medium);
}

void CorePanel::resized()
{
    put (wave, 30.0f, 556.0f, 176.0f, 16.0f);
    Knob* ks[] = { &decay, &drop, &time, &click, &sub, &body };
    for (int j = 0; j < 6; ++j) putKnob (*ks[j], 236.0f + (float) j * 38.0f, 562.0f, 13.0f, 40.0f);
}

//============================================================================== MOVE lane
MoveLane::MoveLane (ToxnAudioProcessor& p) : proc (p) {}

MoveLane::~MoveLane()
{
    if (dragging) proc.endBulkEdit();
}

namespace
{
const int laneRates[] = { 2, 3, 6, 4 };
const char* laneRateNames[] = { "1/4", "1/8", "1/8T", "1/16" };
juce::Rectangle<float> rateRect (int i) { return { 680.0f + (float) i * 38.0f, 535.0f, 34.0f, 14.0f }; }
}

int MoveLane::rateHit (juce::Point<float> pos) const
{
    for (int i = 0; i < 4; ++i) if (rateRect (i).expanded (1.0f, 2.0f).contains (pos)) return i;
    return -1;
}

juce::String MoveLane::getTooltip()
{
    return "MOVE lane: click and drag to draw the wobble, 16 points across one pass. The chips pick how long a pass takes. "
           "Pick ready-made shapes and where the wobble goes when MOVE is open above.";
}

void MoveLane::update()
{
    const float ph = proc.getPlain ("move_on") > 0.5f ? proc.getEngine().movePhase.load() : -1.0f;
    if (std::abs (ph - phase) > 1.0e-4f) { phase = ph; repaint(); }
}

void MoveLane::drawTo (juce::Point<float> pos)
{
    const auto L = lane();
    const float u = juce::jlimit (0.0f, 1.0f, (pos.x - L.getX() - 4.0f) / (L.getWidth() - 8.0f));
    const int idx = juce::jlimit (0, kMovePoints - 1, (int) std::floor (u * kMovePoints + 0.5f));
    const float v = juce::jlimit (0.0f, 1.0f, 1.0f - (pos.y - L.getY() - 6.0f) / (L.getHeight() - 12.0f));
    const int from = lastPoint < 0 ? idx : lastPoint;
    const float fromV = lastPoint < 0 ? v : lastValue;
    const int step = idx >= from ? 1 : -1;
    for (int i = from;; i += step)
    {
        const float k = idx == from ? 1.0f : (float) (i - from) / (float) (idx - from);
        const float val = fromV + (v - fromV) * k;
        if (std::abs (proc.getPlain (pointId (i)) - val * 100.0f) > 0.05f) proc.setParamPlain (pointId (i), val * 100.0f);
        if (i == idx) break;
    }
    lastPoint = idx; lastValue = v;
    repaint();
}

void MoveLane::mouseDown (const juce::MouseEvent& e)
{
    const auto pos = e.position + getPosition().toFloat();
    if (const int r = rateHit (pos); r >= 0) { proc.setParamPlain ("move_rate", (float) laneRates[r]); repaint(); return; }
    if (! lane().contains (pos)) return;
    dragging = true;
    lastPoint = -1;
    proc.beginBulkEdit();
    drawTo (pos);
}

void MoveLane::mouseDrag (const juce::MouseEvent& e) { if (dragging) drawTo (e.position + getPosition().toFloat()); }

void MoveLane::mouseUp (const juce::MouseEvent&)
{
    if (! dragging) return;
    dragging = false;
    proc.endBulkEdit();
}

void MoveLane::mouseMove (const juce::MouseEvent& e)
{
    const auto pos = e.position + getPosition().toFloat();
    setMouseCursor (rateHit (pos) >= 0 ? juce::MouseCursor::PointingHandCursor
                                       : (lane().contains (pos) ? juce::MouseCursor::CrosshairCursor : juce::MouseCursor::NormalCursor));
}

void MoveLane::paintBoard (juce::Graphics& g)
{
    const auto& t = themeOf (*this);
    const bool on = proc.getPlain ("move_on") > 0.5f;
    drawPanel (g, box(), editorFill, col::edge, 6.0f);
    const float r = text (g, 470.0f, 538.0f, "MOVE", on ? t.acc : col::muted, 9.5f, W::extraBold, -1, 1.6f);
    text (g, r + 10.0f, 539.0f, on ? "draw the wobble" : "draw the wobble (MOVE is off)", col::muted, 7.5f, W::medium);

    const int rate = (int) proc.getPlain ("move_rate");
    g.setFont (LnF::inter (W::bold, 8.0f));
    for (int i = 0; i < 4; ++i)
    {
        const auto rr = rateRect (i);
        if (rate == laneRates[i])
        {
            g.setGradientFill (juce::ColourGradient (t.hi, rr.getX(), rr.getY(), t.lo, rr.getX(), rr.getBottom(), false));
            g.fillRoundedRectangle (rr, 3.0f);
            g.setColour (rgb (18, 12, 14));
        }
        else
        {
            drawPanel (g, rr, col::panel2, col::edge2, 3.0f);
            g.setColour (rgb (170, 170, 182));
        }
        g.drawText (laneRateNames[i], rr, juce::Justification::centred, false);
    }

    juce::StringArray to;
    {
        static const char* nm[] = { "PITCH", "SHAPE", "FILTER", "GROWL", "GRIT", "TALK", "COMB", "CHOP" };
        for (int d = 0; d < kModDests; ++d)
        {
            const auto id = modId (0, d);
            const bool st = d == kDestPitch || d == kDestFilter || d == kDestComb;
            if (std::abs (proc.getPlain (id)) > (st ? 0.05f : 0.5f)) to.add (nm[d]);
        }
        if (to.size() > 4) { to.removeRange (4, to.size()); to.add ("..."); }
    }
    text (g, 970.0f, 538.5f, to.isEmpty() ? juce::String ("TO: NOTHING YET") : "TO: " + to.joinIntoString (", "), col::label, 7.5f, W::bold, 1, 0.4f);

    const auto L = lane();
    drawPanel (g, L, col::well, rgb (36, 36, 44), 4.0f);
    for (int b = 1; b < kMovePoints; ++b)
    {
        g.setColour (b % 4 == 0 ? rgb (40, 40, 50) : rgb (26, 26, 32));
        g.fillRect (L.getX() + L.getWidth() * (float) b / kMovePoints, L.getY() + 2.0f, 1.0f, L.getHeight() - 4.0f);
    }
    std::array<float, kMovePoints> pts {};
    for (int i = 0; i < kMovePoints; ++i) pts[(size_t) i] = proc.getPlain (pointId (i)) / 100.0f;
    const int lines = (int) proc.getPlain ("move_shape");
    const float x0 = L.getX() + 4.0f, w = L.getWidth() - 8.0f, y0 = L.getBottom() - 6.0f, h = L.getHeight() - 12.0f;
    juce::Path curve;
    const int steps = 400;
    for (int i = 0; i <= steps; ++i)
    {
        const double u = std::min (0.99999, (double) i / steps);
        const float x = x0 + w * (float) i / steps, y = y0 - h * moveCurve (pts, lines, u);
        if (i == 0) curve.startNewSubPath (x, y); else curve.lineTo (x, y);
    }
    auto fill = curve;
    fill.lineTo (x0 + w, y0); fill.lineTo (x0, y0); fill.closeSubPath();
    const auto c = on ? t.acc : col::muted;
    g.setColour (c.withAlpha (0.14f)); g.fillPath (fill);
    strokeGlow (g, curve, on ? t.hi : col::label, 1.2f, on ? 0.9f : 0.0f);
    for (int i = 0; i < kMovePoints; ++i)
    {
        const float x = x0 + w * (float) i / kMovePoints, y = y0 - h * pts[(size_t) i];
        g.setColour (rgb (250, 250, 255, on ? 1.0f : 0.5f));
        g.fillEllipse (x - 2.6f, y - 2.6f, 5.2f, 5.2f);
    }
    if (phase >= 0.0f)
    {
        const float px = x0 + w * phase;
        g.setColour (juce::Colours::white.withAlpha (0.9f));
        g.fillRect (px, L.getY() + 2.0f, 1.0f, L.getHeight() - 4.0f);
    }
}
} // namespace toxn::ui
