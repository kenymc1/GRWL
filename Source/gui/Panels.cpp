#include "Panels.h"
#include "PluginProcessor.h"
#include "dsp/Modules.h"

namespace grwl::ui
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
ChainTiles::ChainTiles (GrwlAudioProcessor& p, std::function<void (int)> cb) : proc (p), onSelect (std::move (cb))
{
    for (int m = 1; m < kNumModules; ++m) power.add (new PowerButton (p.apvts, moduleOnId (m)));
    selected = p.getSelectedModule();
}

juce::Rectangle<float> ChainTiles::tile (int i) const
{
    const float tw = (968.0f - 5.0f * 12.0f) / 6.0f;
    return { 16.0f + (float) i * (tw + 12.0f), 240.0f, tw, 56.0f };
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
        "GRIT: three distortions in a row. Click to open it, use the power button to switch it on or off.",
        "TALK: formant and comb filters that make the bass speak. Click to open it.",
        "MOVE: a wobble you draw, in time with your track. Click to open it, draw the shape in the lane at the bottom.",
        "SQUASH: heavy three-band compression. Click to open it.",
        "PRINT: records the sound so you can mangle it again. Click to open it." };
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
        case kGrit:
        {
            juce::StringArray names;
            for (int k = 0; k < kNumStages; ++k)
            {
                const int t = (int) proc.getPlain (stageId (k, "type"));
                if (t > 0) names.add (juce::String (shortType (t)).substring (0, 1) + juce::String (shortType (t)).substring (1).toLowerCase());
            }
            if (names.isEmpty()) return "No stages";
            return names.joinIntoString (proc.getPlain ("grit_order") > 0.5f ? " + " : " > ");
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
    now[kGrit] = e.gritLevel.exchange (0.0f);
    now[kTalk] = e.talkLevel.exchange (0.0f);
    now[kMove] = proc.getPlain ("move_on") > 0.5f && env > 0.01f ? e.moveValue.load() : 0.0f;
    float gr = 0.0f;
    for (auto& b : e.squashGr) gr = std::max (gr, std::abs (b.load()));
    now[kSquash] = proc.getPlain ("squash_on") > 0.5f ? juce::jlimit (0.0f, 1.0f, gr / 12.0f) * std::min (1.0f, env * 3.0f) : 0.0f;
    now[kPrint] = e.printPlayhead.load() >= 0.0f ? env : 0.0f;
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
        text (g, r.getX() + 10.0f, r.getY() + 27.0f, subtitle (i), on ? col::label : rgb (100, 100, 112), 8.0f, W::medium);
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
        if (i < kNumModules - 1)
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
    explicit CoreEditor (GrwlAudioProcessor& p)
        : ModuleEditor (p, kCore), wave (p.apvts, "osc_wave"), lengthMode (p.apvts, "amp_mode", { "808 DECAY", "HOLD" }),
          subOct (p.apvts, "sub_oct", { "SAME", "-1 OCT" }),
          shape (p.apvts, "osc_shape"), decay (p.apvts, "amp_decay"), drop (p.apvts, "drop_amt"),
          tune (p.apvts, "osc_tune"), fine (p.apvts, "osc_fine"), attack (p.apvts, "amp_attack"), release (p.apvts, "amp_release"),
          time (p.apvts, "drop_time", "TIME"), click (p.apvts, "click"), sub (p.apvts, "sub_level")
    {
        blurb = "The bass itself, before any mangling. Shape its tone, how long it rings and how hard it punches.";
        for (auto* c : { &lengthMode, &subOct }) { c->setFontSize (7.5f); c->gap = 3; }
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
        // the wave, drawn
        {
            const auto r = graphBox (0); graphFrame (g, r);
            const int w = (int) proc.getPlain ("osc_wave");
            const float sh = proc.getPlain ("osc_shape") / 100.0f;
            juce::Path p;
            for (int i = 0; i <= 56; ++i)
            {
                const float ph = (float) i / 56.0f;
                float v = 0.0f;
                switch (w)
                {
                    case 1: v = 1.0f - 4.0f * std::abs (ph - 0.5f); v = std::tanh (v * (1.0f + sh * 3.0f)) / std::tanh (1.0f + sh * 3.0f); break;
                    case 2: v = ph < 0.5f + 0.4f * sh * 0.5f ? 1.0f : -1.0f; break;
                    case 3: v = 1.0f - 2.0f * ph; break;
                    case 4: v = std::sin (juce::MathConstants<float>::twoPi * ph + sh * 3.0f * std::sin (juce::MathConstants<float>::twoPi * ph * 2.0f)); break;
                    default: v = std::tanh (std::sin (juce::MathConstants<float>::twoPi * ph) * (1.0f + sh * 4.0f)) / std::tanh (1.0f + sh * 4.0f); break;
                }
                const float x = r.getX() + 3.0f + (r.getWidth() - 6.0f) * ph, y = r.getCentreY() - v * (r.getHeight() - 10.0f) * 0.5f;
                if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
            }
            strokeGlow (g, p, t.hi, 1.1f, 0.7f);
        }
        // the envelope, drawn
        {
            const auto r = graphBox (1); graphFrame (g, r);
            const bool hold = proc.getPlain ("amp_mode") > 0.5f;
            const float dec = proc.getPlain ("amp_decay") / 1000.0f;
            juce::Path p;
            for (int i = 0; i <= 56; ++i)
            {
                const float tt = 3.0f * (float) i / 56.0f;
                const float v = hold ? (tt < 2.2f ? 1.0f : std::exp (-(tt - 2.2f) * 8.0f)) : std::exp (-tt * 6.9f / std::max (0.05f, dec));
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
                const float tt = 0.4f * (float) i / 56.0f;
                const float v = amt * std::exp (-tt / tau);
                const float x = r.getX() + 3.0f + (r.getWidth() - 6.0f) * (float) i / 56.0f, y = r.getBottom() - 6.0f - v * (r.getHeight() - 12.0f);
                if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
            }
            strokeGlow (g, p, t.hi, 1.1f, 0.7f);
        }
    }
    ChoiceBox wave;
    ChoiceChips lengthMode, subOct;
    BigKnob shape, decay, drop;
    SmallKnob tune, fine, attack, release, time, click, sub;
};

//============================================================================== GRIT
class GritEditor final : public ModuleEditor
{
public:
    explicit GritEditor (GrwlAudioProcessor& p)
        : ModuleEditor (p, kGrit), order (p.apvts, "grit_order", { "1 > 2 > 3", "PARALLEL" }, true), clean (p.apvts, "grit_clean", "LOW END")
    {
        blurb = "Three distortions in a row. Stack them for screech, or keep one for warm growl.";
        order.gap = 4; order.setFontSize (8.5f);
        clean.titleSize = 7.0f; clean.valueSize = 8.0f; clean.titleColour = col::muted; clean.noGlow();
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
        put (order, 30.0f, 406.0f, 110.0f, 48.0f);
        putKnob (clean, 50.0f, 462.0f, 11.0f, 46.0f);
        for (int k = 0; k < kNumStages; ++k)
        {
            auto& s = stages[(size_t) k];
            put (*s.type, cardX (k) + 8.0f, 348.0f, cardW() - 16.0f, 18.0f);
            putKnob (*s.drive, cardX (k) + 44.0f, 371.0f, 23.0f, 70.0f);
            putKnob (*s.tone, smallX (k, 0), 457.0f, 10.0f, 50.0f);
            putKnob (*s.bias, smallX (k, 1), 457.0f, 10.0f, 50.0f);
            putKnob (*s.mix, smallX (k, 2), 457.0f, 10.0f, 50.0f);
        }
    }
private:
    void paintBody (juce::Graphics& g) override
    {
        const auto& t = themeOf (*this);
        text (g, 30.0f, 394.0f, "ORDER", col::muted, 7.5f, W::bold, -1, 0.8f);
        para (g, "keeps the sub clean under it", 76.0f, 476.0f, 66.0f, 7.5f, col::label);
        for (int k = 0; k < kNumStages; ++k)
        {
            const int type = (int) proc.getPlain (stageId (k, "type"));
            card (g, cardRect (k), juce::String (k + 1), shortType (type), type > 0);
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
    struct Stage { std::unique_ptr<ChoiceBox> type; std::unique_ptr<Knob> drive, tone, bias, mix; };
    ChoiceChips order;
    Knob clean;
    std::array<Stage, kNumStages> stages;
};

//============================================================================== TALK
class TalkEditor final : public ModuleEditor
{
public:
    explicit TalkEditor (GrwlAudioProcessor& p)
        : ModuleEditor (p, kTalk), mode (p.apvts, "talk_mode", { "VOWEL", "COMB", "VOWEL + COMB" }, true),
          vowel (p.apvts, "talk_vowel", "VOWEL"), comb (p.apvts, "comb_tune", "TUNE"), mix (p.apvts, "talk_mix", "MIX"),
          size (p.apvts, "talk_size", "MOUTH"), reso (p.apvts, "talk_reso", "RESO"), fb (p.apvts, "comb_fb", "FEEDBACK"),
          clean (p.apvts, "grit_clean", "LOW END")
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
            const float teeth = 5.0f * std::pow (2.0f, proc.getPlain ("comb_tune") / 24.0f);
            juce::Path p;
            for (int i = 0; i <= 80; ++i)
            {
                const float u = (float) i / 80.0f;
                const float c = std::cos (juce::MathConstants<float>::twoPi * u * teeth);
                const float y = (1.0f - fbk) / std::sqrt (1.0f + fbk * fbk - 2.0f * fbk * c) * (1.0f - fbk * 0.3f);
                const float x = r.getX() + 3.0f + (r.getWidth() - 6.0f) * u;
                const float yy = r.getBottom() - 4.0f - juce::jlimit (0.0f, 1.0f, y * (1.0f - fbk) * 0.9f + y * 0.1f) * (r.getHeight() - 10.0f);
                if (i == 0) p.startNewSubPath (x, yy); else p.lineTo (x, yy);
            }
            strokeGlow (g, p, cOn ? t.hi : col::muted, 1.0f, cOn ? 0.8f : 0.0f);
        }
        para (g, "Rings at the note, so it follows your melody.", cardX (1) + 8.0f, 349.0f, cardW() - 16.0f, 7.8f, col::label);
        para (g, "How much TALK you hear over the dry growl.", cardX (2) + 8.0f, 349.0f, cardW() - 16.0f, 7.8f, col::label);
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
    SmallKnob size, reso, fb, clean;
    float talkMeter = 0.0f;
};

//============================================================================== MOVE
class MoveEditor final : public ModuleEditor
{
public:
    explicit MoveEditor (GrwlAudioProcessor& p)
        : ModuleEditor (p, kMove), start (p.apvts, "move_retrig", { "SONG", "EACH NOTE" }, true),
          lines (p.apvts, "move_shape", { "SMOOTH", "LINE", "STEP" }), rate (p.apvts, "move_rate"),
          toVowel (p.apvts, "move_to_vowel", "VOWEL"), toGrit (p.apvts, "move_to_grit", "GRIT"), toPitch (p.apvts, "move_to_pitch", "PITCH"),
          toVol (p.apvts, "move_to_vol", "CHOP"), toComb (p.apvts, "move_to_comb", "COMB")
    {
        blurb = "A wobble you draw, in time with your track. Draw it in the lane below.";
        start.gap = 4; start.setFontSize (8.0f);
        lines.gap = 3; lines.setFontSize (7.0f);
        static const char* names[] = { "WOBBLE", "TRILL", "SAW DOWN", "SAW UP", "SQUARE", "CHOP" };
        for (int i = 0; i < 6; ++i)
        {
            auto* b = shapes.add (new juce::TextButton (names[i]));
            styleChip (*b, 8.0f);
            b->setTooltip ("Fills the MOVE lane with a " + juce::String (names[i]).toLowerCase() + " shape. You can draw over it afterwards.");
            b->onClick = [this, i] { applyShape (i); };
        }
        for (auto* k : { &toVowel, &toGrit, &toPitch, &toVol, &toComb })
        {
            k->titleSize = 7.5f; k->valueSize = 8.5f; k->titleH = 13; k->valueH = 15;
        }
    }
    void resized() override
    {
        put (start, 30.0f, 406.0f, 110.0f, 48.0f);
        put (lines, 30.0f, 476.0f, 110.0f, 18.0f);
        const float w1 = 250.0f;
        put (rate, 164.0f, 348.0f, w1 - 24.0f, 18.0f);
        for (int i = 0; i < shapes.size(); ++i)
            put (*shapes[i], 164.0f + (float) (i % 3) * 76.0f, 384.0f + (float) (i / 3) * 28.0f, 72.0f, 22.0f);
        Knob* ks[] = { &toVowel, &toGrit, &toPitch, &toVol, &toComb };
        const float x0 = 152.0f + w1 + 10.0f, w2 = 690.0f - x0;
        for (int i = 0; i < 5; ++i) putKnob (*ks[i], x0 + 14.0f + (w2 - 28.0f) * ((float) i + 0.5f) / 5.0f, 384.0f, 16.0f, 52.0f);
    }
private:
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
        text (g, 30.0f, 394.0f, "START", col::muted, 7.5f, W::bold, -1, 0.8f);
        text (g, 30.0f, 464.0f, "LINES", col::muted, 7.5f, W::bold, -1, 0.8f);
        const juce::Rectangle<float> c1 (152.0f, cardY, 250.0f, cardH), c2 (412.0f, cardY, 278.0f, cardH);
        card (g, c1, "1", "SHAPE");
        card (g, c2, "2", "MOVES");
        text (g, 164.0f, 445.0f, "Pick a start, then draw your own in the lane below.", col::label, 7.8f, W::medium);
        text (g, 164.0f, 462.0f, "RATE sets how long one pass takes, in time with your track.", col::muted, 7.5f, W::medium);
        para (g, "How far the wobble pushes each part of the sound. Plus or minus sets which way.", 424.0f, 349.0f, 254.0f, 7.8f, col::label);
        para (g, "VOWEL is the classic talking wobble. CHOP cuts the volume for riddim gaps. COMB sweeps the metal ring for laser sounds.",
              424.0f, 456.0f, 254.0f, 7.5f, col::muted);
    }
    ChoiceChips start, lines;
    ChoiceBox rate;
    juce::OwnedArray<juce::TextButton> shapes;
    Knob toVowel, toGrit, toPitch, toVol, toComb;
};

//============================================================================== SQUASH
class SquashEditor final : public ModuleEditor
{
public:
    explicit SquashEditor (GrwlAudioProcessor& p)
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
    explicit PrintEditor (GrwlAudioProcessor& p)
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

std::unique_ptr<ModuleEditor> makeModuleEditor (GrwlAudioProcessor& p, int m)
{
    switch (m)
    {
        case kGrit:   return std::make_unique<GritEditor> (p);
        case kTalk:   return std::make_unique<TalkEditor> (p);
        case kMove:   return std::make_unique<MoveEditor> (p);
        case kSquash: return std::make_unique<SquashEditor> (p);
        case kPrint:  return std::make_unique<PrintEditor> (p);
        default:      return std::make_unique<CoreEditor> (p);
    }
}

//============================================================================== MASTER
MasterPanel::MasterPanel (GrwlAudioProcessor& p)
    : proc (p), mangle (p.apvts, "mangle"), mono (p.apvts, "mono_below", "SUB MONO"), width (p.apvts, "width"), clip (p.apvts, "clip")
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
    repaint();
}

void MasterPanel::resized()
{
    put (mangle, 810.0f, 348.0f, 72.0f, 72.0f);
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
    text (g, 846.0f, 332.0f, "MANGLE", col::text, 10.0f, W::extraBold, 0, 1.4f);
    text (g, 846.0f, 424.0f, juce::String (juce::roundToInt (proc.getPlain ("mangle"))) + "%", col::text, 15.0f, W::bold, 0);
    text (g, 846.0f, 445.0f, "pushes every module at once", col::muted, 8.0f, W::medium, 0);
    g.setColour (col::edge.interpolatedWith (t.acc, 0.25f));
    g.fillRect (722.0f, 460.0f, 248.0f, 1.0f);
    for (int c = 0; c < 2; ++c)
        segMeter (g, { 944.0f + (float) c * 10.0f, 466.0f, 7.0f, 38.0f }, lvl[(size_t) c], 14, t.lo, t.acc, juce::Colours::white, 1.2f,
                  pk[(size_t) c] > 0.02f ? pk[(size_t) c] : -1.0f);
    text (g, 954.0f, 507.0f, "OUT", col::muted, 6.5f, W::bold, 0);
}

//============================================================================== 808 CORE
CorePanel::CorePanel (GrwlAudioProcessor& p)
    : proc (p), wave (p.apvts, "osc_wave", { "SINE", "TRI", "SQR", "SAW", "FM" }),
      decay (p.apvts, "amp_decay", "DECAY"), drop (p.apvts, "drop_amt", "DROP"), time (p.apvts, "drop_time", "TIME"),
      click (p.apvts, "click", "CLICK"), sub (p.apvts, "sub_level", "SUB")
{
    wave.gap = 4; wave.setFontSize (8.0f);
    for (auto* k : { &decay, &drop, &time, &click, &sub }) { k->titleSize = 7.0f; k->valueSize = 8.5f; k->brightValue = true; k->titleH = 12; k->valueH = 14; }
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
    text (g, 30.0f, 594.0f, "Overlap notes and it glides.", col::label, 8.0f, W::medium);
    text (g, 30.0f, 606.0f, "Click and sub layers built in.", col::label, 8.0f, W::medium);
}

void CorePanel::resized()
{
    put (wave, 30.0f, 556.0f, 176.0f, 16.0f);
    Knob* ks[] = { &decay, &drop, &time, &click, &sub };
    for (int j = 0; j < 5; ++j) putKnob (*ks[j], 246.0f + (float) j * 44.0f, 562.0f, 13.0f, 44.0f);
}

//============================================================================== MOVE lane
MoveLane::MoveLane (GrwlAudioProcessor& p) : proc (p) {}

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
    if (std::abs (proc.getPlain ("move_to_vowel")) > 0.5f) to.add ("TALK");
    if (std::abs (proc.getPlain ("move_to_grit")) > 0.5f) to.add ("GRIT");
    if (std::abs (proc.getPlain ("move_to_pitch")) > 0.05f) to.add ("PITCH");
    if (proc.getPlain ("move_to_vol") > 0.5f) to.add ("CHOP");
    if (std::abs (proc.getPlain ("move_to_comb")) > 0.05f) to.add ("COMB");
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
} // namespace grwl::ui
