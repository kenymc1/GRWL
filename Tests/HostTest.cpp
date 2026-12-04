// TOXN - loads the built TOXN.vst3 the way a DAW does and plays it from MIDI.
// Usage: ToxnHostTest /path/to/TOXN.vst3
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <cstdio>
#include <random>
#include "Presets.h"

static int failures = 0, checks = 0;
#define CHECK(cond, ...) do { ++checks; if (! (cond)) { ++failures; std::printf ("  FAIL: " __VA_ARGS__); std::printf ("\n"); } else { std::printf ("  ok: " __VA_ARGS__); std::printf ("\n"); } } while (0)

static bool finite (const juce::AudioBuffer<float>& b)
{
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (int i = 0; i < b.getNumSamples(); ++i) if (! std::isfinite (b.getSample (c, i))) return false;
    return true;
}

/** A hosted VST3's state wraps the plugin's own: pull TOXN's XML out of it, keeping the rest so it can be put back. */
struct WrappedState
{
    std::unique_ptr<juce::XmlElement> host, plugin;
    juce::MemoryBlock trailer;
};
static WrappedState unwrap (const juce::MemoryBlock& state)
{
    WrappedState w;
    w.host = juce::AudioProcessor::getXmlFromBinary (state.getData(), (int) state.getSize());
    if (w.host == nullptr) return w;
    juce::MemoryBlock comp;
    if (auto* c = w.host->getChildByName ("IComponent"); c != nullptr && comp.fromBase64Encoding (c->getAllSubText()) && comp.getSize() > 8)
    {
        w.plugin = juce::AudioProcessor::getXmlFromBinary (comp.getData(), (int) comp.getSize());
        const auto len = (size_t) 8 + (size_t) juce::ByteOrder::littleEndianInt (static_cast<const char*> (comp.getData()) + 4);
        if (len < comp.getSize()) w.trailer.append (static_cast<const char*> (comp.getData()) + len, comp.getSize() - len);
    }
    return w;
}
static juce::MemoryBlock rewrap (WrappedState& w)
{
    juce::MemoryBlock comp;
    juce::AudioProcessor::copyXmlToBinary (*w.plugin, comp);
    comp.append (w.trailer.getData(), w.trailer.getSize());
    if (auto* c = w.host->getChildByName ("IComponent")) { c->deleteAllChildElements(); c->addTextElement (comp.toBase64Encoding()); }
    juce::MemoryBlock out;
    juce::AudioProcessor::copyXmlToBinary (*w.host, out);
    return out;
}

static void pump (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

/** A bass line: a note every half second, held for 0.3 s, walking around MIDI 36 (C1 in Ableton). */
static void notesFor (juce::MidiBuffer& midi, double sr, int start, int len)
{
    const int every = (int) (sr * 0.5), hold = (int) (sr * 0.3);
    const int pattern[] = { 36, 36, 39, 34, 41, 36, 31, 43 };
    for (int i = 0; i < len; ++i)
    {
        const int s = start + i;
        const int k = s / every, inNote = s % every;
        const int note = pattern[k % 8];
        if (inNote == 0) midi.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) 110), i);
        if (inNote == hold) midi.addEvent (juce::MidiMessage::noteOff (1, note), i);
    }
}

static juce::AudioProcessorParameter* find (juce::AudioPluginInstance& inst, const char* name)
{
    for (auto* p : inst.getParameters()) if (p->getName (64) == name) return p;
    return nullptr;
}

/** Plays notes for a while and returns the loudest sample. */
static float play (juce::AudioPluginInstance& inst, double sr, int block, double seconds, bool withNotes, bool* ok = nullptr)
{
    juce::AudioBuffer<float> buf (2, block);
    float peak = 0.0f;
    for (int k = 0; k < (int) (sr * seconds) / block; ++k)
    {
        juce::MidiBuffer midi;
        if (withNotes) notesFor (midi, sr, k * block, block);
        buf.clear();
        inst.processBlock (buf, midi);
        if (ok != nullptr) *ok = *ok && finite (buf);
        peak = std::max (peak, buf.getMagnitude (0, block));
    }
    return peak;
}

int main (int argc, char** argv)
{
    std::setvbuf (stdout, nullptr, _IONBF, 0);   // every line shows in the log, even if a test crashes
    if (argc < 2) { std::printf ("usage: ToxnHostTest TOXN.vst3\n"); return 2; }
    juce::ScopedJuceInitialiser_GUI gui;
    juce::AudioPluginFormatManager fm;
    fm.addFormat (new juce::VST3PluginFormat());

    juce::OwnedArray<juce::PluginDescription> types;
    juce::VST3PluginFormat vst3;
    vst3.findAllTypesForFile (types, juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]).getFullPathName());
    CHECK (types.size() == 1, "VST3 bundle scanned (%d plugin found)", types.size());
    if (types.isEmpty()) return 1;
    std::printf ("  plugin: %s by %s, category %s\n", types[0]->name.toRawUTF8(), types[0]->manufacturerName.toRawUTF8(), types[0]->category.toRawUTF8());
    CHECK (types[0]->isInstrument, "shows up as an instrument");

    for (double sr : { 44100.0, 48000.0, 96000.0 })
    {
        juce::String err;
        auto inst = fm.createPluginInstance (*types[0], sr, 512, err);
        CHECK (inst != nullptr, "instantiated at %.0f Hz %s", sr, err.toRawUTF8());
        if (! inst) return 1;
        // JUCE adds hidden MIDI CC parameters to VST3 instruments (that is how the pitch wheel reaches it); leave those out
        juce::Array<juce::AudioProcessorParameter*> params;
        for (auto* p : inst->getParameters()) if (! p->getName (64).startsWith ("MIDI CC")) params.add (p);
        if (sr == 44100.0)
        {
            CHECK (params.size() >= 60 && params.size() < 200, "%d TOXN parameters exposed to the host (%d with the MIDI CC ones)", params.size(), inst->getParameters().size());
            CHECK (inst->getName() == "TOXN", "name is TOXN");
            {
                const char* want[] = { "Growl", "Mangle", "Vowel", "Cutoff", "Layer FM", "Grit 1 Drive", "Squash", "Drop" };
                bool inOrder = params.size() >= 8;
                juce::String got;
                for (int k = 0; k < 8 && k < params.size(); ++k) { inOrder = inOrder && params[k]->getName (64) == want[k]; got << params[k]->getName (64) << ", "; }
                CHECK (inOrder, "the first eight parameters are the ones for a controller's eight knobs (%s)", got.toRawUTF8());
            }
            CHECK (inst->acceptsMidi(), "takes MIDI");
            CHECK (inst->getTotalNumInputChannels() == 0 && inst->getTotalNumOutputChannels() == 2, "no audio input, stereo out (%d in, %d out)",
                   inst->getTotalNumInputChannels(), inst->getTotalNumOutputChannels());
        }

        inst->setPlayConfigDetails (0, 2, sr, 512);
        inst->prepareToPlay (sr, 512);
        {
            bool ok = true;
            const float silent = play (*inst, sr, 512, 0.5, false, &ok);
            CHECK (ok && silent < 1.0e-6f, "%.0f Hz: silent with no notes (peak %g)", sr, silent);
            const float peak = play (*inst, sr, 512, 2.0, true, &ok);
            CHECK (ok && peak > 0.05f && peak <= 1.0f, "%.0f Hz: MIDI notes make the 808 sound (peak %.3f)", sr, peak);
        }
        inst->releaseResources();

        for (int block : { 32, 441, 1024 })
        {
            inst->setPlayConfigDetails (0, 2, sr, block);
            inst->prepareToPlay (sr, block);
            juce::AudioBuffer<float> buf (2, block);
            float peak = 0.0f; bool ok = true;
            std::mt19937 rng ((unsigned) block);
            for (int k = 0; k < (int) (sr * 3) / block; ++k)
            {
                juce::MidiBuffer midi;
                notesFor (midi, sr, k * block, block);
                if (k % 7 == 0)   // host-style automation of a random parameter, levels left alone
                {
                    auto* p = params[(int) (rng() % (unsigned) params.size())];
                    const auto nm = p->getName (64);
                    if (p->isAutomatable() && nm != "Output" && nm != "Clip" && nm != "Bypass") p->setValue (std::uniform_real_distribution<float> (0, 1) (rng));
                }
                buf.clear();
                inst->processBlock (buf, midi);
                ok = ok && finite (buf);
                peak = std::max (peak, buf.getMagnitude (0, block));
            }
            if (std::getenv ("TOXN_DEBUG"))
                for (auto* q : params)
                    if (std::abs (q->getValue() - q->getDefaultValue()) > 0.001f)
                        std::printf ("    changed: %s = %s\n", q->getName (64).toRawUTF8(), q->getCurrentValueAsText().toRawUTF8());
            CHECK (ok && peak > 0.001f && peak < 4.0f, "%.0f Hz / %d-sample blocks with automation: finite, peak %.3f", sr, block, peak);
            inst->releaseResources();
        }

        if (sr == 48000.0)
        {
            for (auto* p : params) p->setValueNotifyingHost (p->getDefaultValue());
            inst->setPlayConfigDetails (0, 2, sr, 512);
            inst->prepareToPlay (sr, 512);

            // everything on: GRIT, TALK, MOVE and SQUASH at full MANGLE, through a playing host at 140 BPM
            {
                struct Head final : juce::AudioPlayHead
                {
                    double ppq = 0.0;
                    juce::Optional<PositionInfo> getPosition() const override
                    {
                        PositionInfo i; i.setIsPlaying (true); i.setBpm (140.0); i.setPpqPosition (ppq);
                        i.setTimeSignature (TimeSignature { 4, 4 }); return i;
                    }
                } head;
                inst->setPlayHead (&head);
                for (auto* n : { "Grit On", "Talk On", "Move On", "Squash On" }) if (auto* p = find (*inst, n)) p->setValueNotifyingHost (1.0f);
                if (auto* p = find (*inst, "Mangle")) p->setValueNotifyingHost (1.0f);
                juce::AudioBuffer<float> buf (2, 512);
                bool ok = true; float peak = 0.0f;
                for (int k = 0; k < (int) (sr * 3) / 512; ++k)
                {
                    juce::MidiBuffer midi; notesFor (midi, sr, k * 512, 512);
                    buf.clear(); inst->processBlock (buf, midi);
                    ok = ok && finite (buf); peak = std::max (peak, buf.getMagnitude (0, 512));
                    head.ppq += 512.0 / sr * (140.0 / 60.0);
                }
                CHECK (ok && peak > 0.05f && peak <= 1.0f, "every module on at full MANGLE in a playing host: finite, peak %.3f", peak);

                // and the newer parts on top: GRIT BANDS, FILTER, GROWL and the mod matrix
                if (auto* p = find (*inst, "Filter On")) p->setValueNotifyingHost (1.0f);
                if (auto* p = find (*inst, "Grit Order")) p->setValueNotifyingHost (1.0f);   // Bands
                if (auto* p = find (*inst, "Growl")) p->setValueNotifyingHost (0.8f);
                for (auto* n : { "Move > Filter", "Env > Growl", "Vel > Shape", "Env > Pitch", "Move > Shape" })
                    if (auto* p = find (*inst, n)) p->setValueNotifyingHost (0.85f);
                int found = 0;
                for (auto* n : { "Filter On", "Grit Order", "Growl", "Move > Filter", "Env > Growl", "Vel > Shape" }) if (find (*inst, n) != nullptr) ++found;
                ok = true; peak = 0.0f;
                for (int k = 0; k < (int) (sr * 3) / 512; ++k)
                {
                    juce::MidiBuffer midi; notesFor (midi, sr, k * 512, 512);
                    buf.clear(); inst->processBlock (buf, midi);
                    ok = ok && finite (buf); peak = std::max (peak, buf.getMagnitude (0, 512));
                    head.ppq += 512.0 / sr * (140.0 / 60.0);
                }
                CHECK (found == 6 && ok && peak > 0.05f && peak <= 1.0f,
                       "GRIT BANDS, FILTER, GROWL and the mod matrix on top of everything: finite, peak %.3f (%d of 6 controls found)", peak, found);
                inst->setPlayHead (nullptr);
            }

            // every factory preset plays: loaded the way a saved set would bring it back
            {
                int good = 0, total = 0; juce::String bad;
                for (const auto& fp : toxn::factoryPresets())
                {
                    ++total;
                    juce::MemoryBlock s0; inst->getStateInformation (s0);
                    auto ws = unwrap (s0);
                    if (ws.plugin == nullptr) break;
                    for (auto* e : ws.plugin->getChildIterator())
                        if (e->hasTagName ("PARAM"))
                            if (auto* d = toxn::findDef (e->getStringAttribute ("id").toStdString()))
                            {
                                float v = d->def;
                                for (auto& kv : fp.values) if (kv.first == d->id) v = kv.second;
                                e->setAttribute ("value", v);
                            }
                    auto s1 = rewrap (ws);
                    inst->setStateInformation (s1.getData(), (int) s1.getSize());
                    pump (20);
                    bool ok = true;
                    const float pk = play (*inst, sr, 512, 2.0, true, &ok);
                    if (ok && pk > 0.05f && pk <= 1.0f) ++good;
                    else bad << fp.name << " (" << juce::String (pk, 3) << ") ";
                }
                CHECK (total > 0 && good == total, "all %d factory presets play, finite and under 0 dB %s", total, bad.toRawUTF8());
                for (auto* p : params) p->setValueNotifyingHost (p->getDefaultValue());
                pump (50);
            }

            // state round trip (what Live saves in a set or preset)
            for (auto* p : params) if (p->isAutomatable()) p->setValueNotifyingHost ((p->isBoolean() || p->getNumSteps() == 2) ? 1.0f : 0.37f);
            pump (200);
            { juce::AudioBuffer<float> b (2, 512); b.clear(); juce::MidiBuffer m; inst->processBlock (b, m); }
            juce::MemoryBlock state; inst->getStateInformation (state);
            inst->setStateInformation (state.getData(), (int) state.getSize());
            pump (200);
            std::vector<float> saved; for (auto* p : params) saved.push_back (p->getValue());
            for (auto* p : params) if (p->isAutomatable()) p->setValueNotifyingHost ((p->isBoolean() || p->getNumSteps() == 2) ? 0.0f : 0.9f);
            pump (200);
            inst->setStateInformation (state.getData(), (int) state.getSize());
            pump (200);
            float maxDiff = 0; int checked = 0;
            for (int i = 0; i < params.size(); ++i)
            {
                const float d = std::abs (params[i]->getValue() - saved[(size_t) i]);
                if (d > 1.0e-3f) std::printf ("    differs: %s (%g vs %g)\n", params[i]->getName (64).toRawUTF8(), params[i]->getValue(), saved[(size_t) i]);
                maxDiff = std::max (maxDiff, d);
                if (std::abs (saved[(size_t) i] - 0.9f) > 1.0e-3f) ++checked;
            }
            CHECK (maxDiff < 1.0e-3f && checked > 60, "save and reload restores every parameter (max diff %g, %d checked, %zu bytes)", maxDiff, checked, state.getSize());

            // a set saved before UNISON, NOISE and MOVE 2 existed: those open at their defaults (off), and the filter type it saved stays put
            {
                const char* added[] = { "Unison", "Detune", "Spread", "Noise", "Noise Color", "Move 2 Rate", "Move 2 Wave", "Move 2 > Filter" };
                for (auto* nm : added) if (auto* q = find (*inst, nm)) q->setValueNotifyingHost (0.8f);
                pump (100);
                juce::MemoryBlock s0; inst->getStateInformation (s0);
                auto ws = unwrap (s0);
                int dropped = 0;
                if (auto* xml = ws.plugin.get())
                {
                    juce::Array<juce::XmlElement*> drop;
                    for (auto* e : xml->getChildIterator())
                        if (e->hasTagName ("PARAM"))
                        {
                            const auto id = e->getStringAttribute ("id");
                            if (id.startsWith ("uni_") || id.startsWith ("noise_") || id.startsWith ("move2")) drop.add (e);
                            if (id == "filt_type") e->setAttribute ("value", 1.0);
                        }
                    for (auto* e : drop) { xml->removeChildElement (e, true); ++dropped; }
                    auto s1 = rewrap (ws);
                    inst->setStateInformation (s1.getData(), (int) s1.getSize());
                    pump (100);
                }
                bool atDefault = true;
                for (auto* nm : added)
                    if (auto* q = find (*inst, nm)) atDefault = atDefault && std::abs (q->getValue() - q->getDefaultValue()) < 1.0e-4f;
                    else atDefault = false;
                auto* ft = find (*inst, "Filter Type");
                CHECK (dropped >= 13 && atDefault, "an older set without the new controls opens with them off (%d dropped)", dropped);
                CHECK (ft != nullptr && ft->getCurrentValueAsText() == "Band-pass", "an older set's filter type still loads as the same type (%s)",
                       ft != nullptr ? ft->getCurrentValueAsText().toRawUTF8() : "?");
            }

            // a set saved before 0.4: BODY, the mod wheel, glide modes, the wavetable layer and the macros open at their defaults
            {
                const char* added[] = { "Body", "Wheel > Growl", "Wheel > Pitch", "Wheel > Env", "Glide Mode", "Glide Curve",
                                        "Layer Type", "Wavetable", "Position", "Warp", "Macro 1", "Macro 4" };
                for (auto* nm : added) if (auto* q = find (*inst, nm)) q->setValueNotifyingHost (0.7f);
                pump (100);
                juce::MemoryBlock s0; inst->getStateInformation (s0);
                auto ws = unwrap (s0);
                int dropped = 0, found = 0;
                if (auto* xml = ws.plugin.get())
                {
                    juce::Array<juce::XmlElement*> drop;
                    for (auto* e : xml->getChildIterator())
                    {
                        const auto id = e->getStringAttribute ("id");
                        if ((e->hasTagName ("PARAM") && (id == "body" || id.startsWith ("wheel_") || id.startsWith ("glide_") || id == "mid_type"
                                                         || id.startsWith ("wt_") || id.startsWith ("macro")))
                            || e->hasTagName ("MACROS") || e->hasTagName ("WAVETABLE"))
                            drop.add (e);
                    }
                    for (auto* e : drop) { xml->removeChildElement (e, true); ++dropped; }
                    auto s1 = rewrap (ws);
                    inst->setStateInformation (s1.getData(), (int) s1.getSize());
                    pump (100);
                }
                bool atDefault = true;
                for (auto* nm : added)
                    if (auto* q = find (*inst, nm)) { ++found; atDefault = atDefault && std::abs (q->getValue() - q->getDefaultValue()) < 1.0e-4f; }
                    else atDefault = false;
                CHECK (dropped >= 20 && found == (int) std::size (added) && atDefault,
                       "a set from before 0.4 opens with BODY, the WHEEL row, glide, wavetable and macros at their defaults (%d dropped)", dropped);
                juce::MemoryBlock s2; inst->getStateInformation (s2);
                auto w2 = unwrap (s2);
                auto* mx = w2.plugin != nullptr ? w2.plugin->getChildByName ("MACROS") : nullptr;
                CHECK (mx != nullptr && mx->getNumChildElements() == 9, "an older set gets the ready-made macros (%d knobs on them)",
                       mx != nullptr ? mx->getNumChildElements() : -1);
            }

            // your macros and your own wavetable are saved with the set, and the table plays
            {
                for (auto* p : params) p->setValueNotifyingHost (p->getDefaultValue());
                pump (100);
                juce::MemoryBlock s0; inst->getStateInformation (s0);
                auto ws = unwrap (s0);
                if (auto* xml = ws.plugin.get())
                {
                    if (auto* old = xml->getChildByName ("MACROS")) xml->removeChildElement (old, true);
                    auto* mx = xml->createNewChildElement ("MACROS");
                    auto* a = mx->createNewChildElement ("ASSIGN");
                    a->setAttribute ("macro", 2); a->setAttribute ("id", "filt_reso"); a->setAttribute ("depth", -0.4);
                    // four waves, a sine slowly turning into a square
                    const int frames = 4, len = 2048;
                    juce::MemoryBlock mb ((size_t) frames * len * sizeof (juce::int16));
                    auto* d = static_cast<juce::int16*> (mb.getData());
                    for (int f = 0; f < frames; ++f)
                        for (int i = 0; i < len; ++i)
                        {
                            const double x = std::sin (2.0 * 3.14159265 * i / len);
                            const double y = std::tanh (x * (1.0 + 6.0 * f)) / std::tanh (1.0 + 6.0 * f);
                            d[f * len + i] = juce::ByteOrder::swapIfBigEndian ((juce::int16) (30000.0 * y));
                        }
                    auto* wt = xml->createNewChildElement ("WAVETABLE");
                    wt->setAttribute ("name", "My Table"); wt->setAttribute ("path", ""); wt->setAttribute ("frames", frames);
                    wt->setAttribute ("data", mb.toBase64Encoding());
                    for (auto* e : xml->getChildIterator())
                        if (e->hasTagName ("PARAM"))
                        {
                            const auto id = e->getStringAttribute ("id");
                            if (id == "mid_on" || id == "mid_type") e->setAttribute ("value", 1.0);
                            if (id == "wt_table") e->setAttribute ("value", 6.0);
                            if (id == "wt_pos") e->setAttribute ("value", 60.0);
                        }
                    auto s1 = rewrap (ws);
                    inst->setStateInformation (s1.getData(), (int) s1.getSize());
                    pump (100);
                }
                auto* tb = find (*inst, "Wavetable");
                CHECK (tb != nullptr && tb->getCurrentValueAsText() == "Yours", "a set with your own wavetable opens on it (%s)",
                       tb != nullptr ? tb->getCurrentValueAsText().toRawUTF8() : "?");
                bool ok = true;
                const float pk = play (*inst, sr, 512, 1.0, true, &ok);
                CHECK (ok && pk > 0.05f, "your wavetable plays after reload (peak %.3f)", pk);
                juce::MemoryBlock s2; inst->getStateInformation (s2);
                auto w2 = unwrap (s2);
                auto* mx = w2.plugin != nullptr ? w2.plugin->getChildByName ("MACROS") : nullptr;
                auto* a = mx != nullptr ? mx->getChildByName ("ASSIGN") : nullptr;
                CHECK (mx != nullptr && mx->getNumChildElements() == 1 && a != nullptr && a->getStringAttribute ("id") == "filt_reso"
                           && a->getIntAttribute ("macro") == 2 && std::abs (a->getDoubleAttribute ("depth") + 0.4) < 1.0e-4,
                       "your macro assignments are saved with the set again");
                auto* wt = w2.plugin != nullptr ? w2.plugin->getChildByName ("WAVETABLE") : nullptr;
                CHECK (wt != nullptr && wt->getStringAttribute ("name") == "My Table" && wt->getIntAttribute ("frames") == 4,
                       "your wavetable is saved with the set again");
                for (auto* p : params) p->setValueNotifyingHost (p->getDefaultValue());
                pump (100);
            }

            // the look (color and analyzer) and a print are kept with the session
            for (auto* p : params) p->setValueNotifyingHost (p->getDefaultValue());
            pump (100);
            {
                juce::MemoryBlock s0; inst->getStateInformation (s0);
                auto ws = unwrap (s0);
                auto* xml = ws.plugin.get();
                CHECK (xml != nullptr && xml->hasTagName ("TOXN"), "TOXN's own state is readable XML inside the VST3 state");
                if (xml != nullptr)
                {
                    xml->setAttribute ("uiTheme", 2);
                    xml->setAttribute ("uiAnalyzer", 3);
                    xml->setAttribute ("uiKeys", 1);
                    // a print: one second of a falling 110 Hz sine, recorded at MIDI 36
                    const int n = 48000;
                    juce::MemoryBlock mb ((size_t) n * sizeof (juce::int16));
                    auto* d = static_cast<juce::int16*> (mb.getData());
                    for (int i = 0; i < n; ++i)
                        d[i] = juce::ByteOrder::swapIfBigEndian ((juce::int16) (20000.0 * std::sin (2.0 * 3.14159265 * 65.4 * i / 48000.0) * std::exp (-i / 30000.0)));
                    auto* pt = xml->createNewChildElement ("PRINT");
                    pt->setAttribute ("rate", 48000.0);
                    pt->setAttribute ("layers", 2);
                    pt->setAttribute ("data", mb.toBase64Encoding());
                    for (auto* e : xml->getChildIterator())
                        if (e->hasTagName ("PARAM") && e->getStringAttribute ("id") == "print_on") e->setAttribute ("value", 1.0);
                    auto s1 = rewrap (ws);
                    inst->setStateInformation (s1.getData(), (int) s1.getSize());
                    pump (100);
                    auto* playPrint = find (*inst, "Play Print");
                    CHECK (playPrint != nullptr && playPrint->getValue() > 0.5f, "PLAY PRINT comes back on");
                    bool ok = true;
                    const float pk = play (*inst, sr, 512, 1.5, true, &ok);
                    CHECK (ok && pk > 0.05f, "a saved print plays from MIDI after reload (peak %.3f)", pk);

                    juce::MemoryBlock s2; inst->getStateInformation (s2);
                    auto wb = unwrap (s2);
                    auto* back = wb.plugin.get();
                    CHECK (back != nullptr && back->getIntAttribute ("uiTheme") == 2 && back->getIntAttribute ("uiAnalyzer") == 3
                               && back->getIntAttribute ("uiKeys") == 1,
                           "the color theme, analyzer style and keyboard are saved with the session");
                    auto* bp = back != nullptr ? back->getChildByName ("PRINT") : nullptr;
                    CHECK (bp != nullptr && bp->getIntAttribute ("layers") == 2 && bp->getStringAttribute ("data").length() > 1000,
                           "the print is saved with the session (%d layers)", bp != nullptr ? bp->getIntAttribute ("layers") : 0);

                    // MIDI learn: a map saved in the set comes back, and its CC moves the parameter
                    for (auto* e : back->getChildIterator())
                        if (e->hasTagName ("MIDIMAP")) { back->removeChildElement (e, true); break; }
                    auto* mm = back->createNewChildElement ("MIDIMAP");
                    auto* cc = mm->createNewChildElement ("CC");
                    cc->setAttribute ("channel", 1); cc->setAttribute ("cc", 21); cc->setAttribute ("param", "mangle");
                    auto s3 = rewrap (wb);
                    inst->setStateInformation (s3.getData(), (int) s3.getSize());
                    pump (50);
                    auto* mangle = find (*inst, "Mangle");
                    {
                        juce::AudioBuffer<float> buf (2, 512); buf.clear();
                        juce::MidiBuffer midi; midi.addEvent (juce::MidiMessage::controllerEvent (1, 21, 127), 0);
                        inst->processBlock (buf, midi);
                    }
                    pump (50);
                    CHECK (mangle != nullptr && mangle->getValue() > 0.99f, "a MIDI-learned CC saved with the set moves its knob after reload (Mangle at %.2f)",
                           mangle != nullptr ? mangle->getValue() : -1.0f);
                    juce::MemoryBlock s4; inst->getStateInformation (s4);
                    auto w4 = unwrap (s4);
                    auto* m4 = w4.plugin != nullptr ? w4.plugin->getChildByName ("MIDIMAP") : nullptr;
                    auto* c4 = m4 != nullptr ? m4->getChildByName ("CC") : nullptr;
                    CHECK (c4 != nullptr && c4->getIntAttribute ("cc") == 21 && c4->getStringAttribute ("param") == "mangle", "the MIDI learn map is saved with the set again");
                    {
                        juce::AudioBuffer<float> buf (2, 512); buf.clear();
                        juce::MidiBuffer midi; midi.addEvent (juce::MidiMessage::controllerEvent (1, 21, 0), 0);
                        inst->processBlock (buf, midi);
                    }
                    pump (50);
                }
            }

            // editor opens with the saved look, resizes and closes
            std::unique_ptr<juce::AudioProcessorEditor> ed (inst->createEditorIfNeeded());
            CHECK (ed != nullptr && ed->getWidth() == 1000 && ed->getHeight() == 792, "editor opens with the keyboard dropped down (%d x %d)",
                   ed ? ed->getWidth() : 0, ed ? ed->getHeight() : 0);
            if (ed)
            {
                juce::AudioBuffer<float> buf (2, 512);
                for (int k = 0; k < 40; ++k)
                {
                    juce::MidiBuffer midi; notesFor (midi, sr, k * 512, 512);
                    buf.clear(); inst->processBlock (buf, midi);
                    pump (10);
                }
                ed->setSize (800, 560); pump (200);
                ed->setSize (1500, 1050); pump (200);
                ed.reset();
            }
            inst->releaseResources();
        }
        inst.reset();
        pump (50);
    }
    std::printf ("\n%d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
