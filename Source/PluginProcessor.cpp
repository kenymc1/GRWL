#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Presets.h"

using namespace toxn;

static juce::String formatValue (const ParamDef& d, float v)
{
    if ((d.id == "grit_clean" || d.id == "mono_below") && v < 0.5f) return "Off";
    if (d.id == "smp_lowcut" && v < 0.5f) return "Off";
    if (d.unit == "note") return noteName (juce::roundToInt (v));
    if (d.id == "uni_voices") return v < 1.5f ? juce::String ("Off") : juce::String (juce::roundToInt (v)) + " voices";
    if (d.unit == "%")  return juce::String (juce::roundToInt (v)) + "%";
    if (d.unit == "dB") return (v > 0.05f ? "+" : "") + juce::String (v, 1) + " dB";
    if (d.unit == "Hz") return v >= 1000.0f ? juce::String (v / 1000.0f, 1) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz";
    if (d.unit == "ms") return v >= 1000.0f ? juce::String (v / 1000.0f, 2) + " s" : juce::String (juce::roundToInt (v)) + " ms";
    if (d.unit == "st") return (v > 0.05f ? "+" : "") + juce::String (v, std::abs (v - std::round (v)) < 0.05f ? 0 : 1) + " st";
    if (d.unit == "ct") return (v > 0.5f ? "+" : "") + juce::String (juce::roundToInt (v)) + " ct";
    return juce::String (v, 2);
}

juce::AudioProcessorValueTreeState::ParameterLayout ToxnAudioProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    for (const auto& d : paramDefs())
    {
        const juce::ParameterID id { d.id, 1 };
        switch (d.kind)
        {
            case ParamDef::Float:
            {
                juce::NormalisableRange<float> range (d.min, d.max);
                if (d.centre > 0.0f) range.setSkewForCentre (d.centre);
                auto def = d;
                layout.add (std::make_unique<juce::AudioParameterFloat> (id, d.name, range, d.def,
                    juce::AudioParameterFloatAttributes()
                        .withLabel (d.unit)
                        .withStringFromValueFunction ([def] (float v, int) { return formatValue (def, v); })));
                break;
            }
            case ParamDef::Bool:
                layout.add (std::make_unique<juce::AudioParameterBool> (id, d.name, d.def > 0.5f));
                break;
            case ParamDef::Choice:
            {
                juce::StringArray items;
                for (auto& c : d.choices) items.add (c);
                layout.add (std::make_unique<juce::AudioParameterChoice> (id, d.name, items, (int) d.def));
                break;
            }
            case ParamDef::Int:
            {
                auto def = d;
                layout.add (std::make_unique<juce::AudioParameterInt> (id, d.name, (int) d.min, (int) d.max, (int) d.def,
                    juce::AudioParameterIntAttributes().withStringFromValueFunction ([def] (int v, int) { return formatValue (def, (float) v); })));
                break;
            }
        }
    }
    return layout;
}

ToxnAudioProcessor::ToxnAudioProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "TOXN", createLayout())
{
    for (const auto& d : paramDefs())
    {
        paramMap[d.id] = apvts.getRawParameterValue (d.id);
        rangedParams.push_back (apvts.getParameter (d.id));
        apvts.getParameter (d.id)->addListener (this);
    }
    for (auto& a : ccMap) a.store (-1);
    paramIndexFast ("growl");   // builds its lookup table now, not on the audio thread
    factoryWavetables();
    resetMacros();
    formats.registerBasicFormats();
    refreshUserPresets();
}

ToxnAudioProcessor::~ToxnAudioProcessor()
{
    for (const auto& d : paramDefs()) apvts.getParameter (d.id)->removeListener (this);
}

bool ToxnAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void ToxnAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, std::max (32, samplesPerBlock));
    takes.prepare (sampleRate);
}

EngineParams ToxnAudioProcessor::readParams() const
{
    // MACROS: each assigned knob is pushed along its travel by the macro's value times its depth
    std::array<std::pair<int, float>, kNumMacros * kMacroSlots> offs {};
    int nOff = 0;
    for (int k = 0; k < kNumMacros; ++k)
    {
        static const char* const ids[kNumMacros] = { "macro1", "macro2", "macro3", "macro4" };
        const float mv = p (ids[k])->load() * 0.01f;
        if (mv <= 0.0f) continue;
        for (auto& slot : macros[(size_t) k])
        {
            const int idx = slot.param.load (std::memory_order_relaxed);
            if (idx < 0 || idx >= (int) rangedParams.size()) continue;
            const float o = slot.depth.load (std::memory_order_relaxed) * mv;
            int j = 0;
            while (j < nOff && offs[(size_t) j].first != idx) ++j;
            if (j == nOff) offs[(size_t) nOff++] = { idx, 0.0f };
            offs[(size_t) j].second += o;
        }
    }
    if (nOff == 0) return paramsFrom ([this] (const std::string& id) { return p (id)->load(); });
    return paramsFrom ([&] (const std::string& id)
    {
        const float v = p (id)->load();
        const int idx = paramIndexFast (id);
        for (int j = 0; j < nOff; ++j)
            if (offs[(size_t) j].first == idx)
            {
                auto* rp = rangedParams[(size_t) idx];
                const float n = juce::jlimit (0.0f, 1.0f, rp->convertTo0to1 (v) + offs[(size_t) j].second);
                return rp->convertFrom0to1 (n);
            }
        return v;
    });
}

EngineParams ToxnAudioProcessor::paramsFrom (const std::function<float (const std::string&)>& v)
{
    auto b = [&v] (const std::string& id) { return v (id) > 0.5f; };
    auto i = [&v] (const std::string& id) { return (int) std::lround (v (id)); };
    EngineParams e;
    e.poly = i ("voice_mode") == 1;
    e.glideMs = v ("glide");
    e.glideAlways = i ("glide_mode") == 1; e.glideCurve = i ("glide_curve");
    e.bendRange = i ("bend");
    e.wave = i ("osc_wave"); e.shape = v ("osc_shape") * 0.01f;
    e.tuneSt = (float) i ("osc_tune") + v ("osc_fine") * 0.01f;
    e.dropSt = v ("drop_amt"); e.dropMs = v ("drop_time");
    e.holdNote = i ("amp_mode") == 1;
    e.attackMs = v ("amp_attack"); e.decayMs = v ("amp_decay"); e.releaseMs = v ("amp_release");
    e.click = v ("click") * 0.01f; e.sub = v ("sub_level") * 0.01f; e.subDown = i ("sub_oct") == 1;
    e.body = v ("body") * 0.01f;

    e.gritOn = b ("grit_on"); e.gritMode = i ("grit_order"); e.cleanHz = v ("grit_clean");
    e.gritXlo = v ("grit_xlo"); e.gritXhi = v ("grit_xhi");
    for (int k = 0; k < kNumStages; ++k)
    {
        e.gritType[(size_t) k] = i (stageId (k, "type"));
        e.gritDrive[(size_t) k] = v (stageId (k, "drive")) * 0.01f;
        e.gritTone[(size_t) k] = v (stageId (k, "tone")) * 0.01f;
        e.gritBias[(size_t) k] = v (stageId (k, "bias")) * 0.01f;
        e.gritMix[(size_t) k] = v (stageId (k, "mix")) * 0.01f;
    }

    e.filtOn = b ("filt_on"); e.filtType = i ("filt_type"); e.filtHz = v ("filt_cutoff");
    e.filtReso = v ("filt_reso") * 0.01f; e.filtDrive = v ("filt_drive") * 0.01f; e.filtKey = v ("filt_key") * 0.01f;

    e.talkOn = b ("talk_on"); e.talkMode = i ("talk_mode");
    e.vowel = v ("talk_vowel") * 0.01f; e.sizeSt = v ("talk_size"); e.reso = v ("talk_reso") * 0.01f;
    e.combSt = v ("comb_tune"); e.combFb = v ("comb_fb") * 0.01f; e.talkMix = v ("talk_mix") * 0.01f;

    e.moveOn = b ("move_on"); e.moveRate = i ("move_rate"); e.moveShape = i ("move_shape"); e.moveEachNote = i ("move_retrig") == 1;
    for (int k = 0; k < kMovePoints; ++k) e.points[(size_t) k] = v (pointId (k)) * 0.01f;
    e.move2Rate = i ("move2_rate"); e.move2Wave = i ("move2_wave");
    e.envAttackMs = v ("menv_attack"); e.envDecayMs = v ("menv_decay");
    e.wheelEnv = v ("wheel_to_env") * 0.01f;
    for (int s = 0; s < kModSources; ++s)
        for (int d = 0; d < kModDests; ++d)
        {
            const auto id = modId (s, d);
            const bool inSemis = d == kDestPitch || d == kDestFilter || d == kDestComb;
            e.mod[(size_t) s][(size_t) d] = id.empty() ? 0.0f : v (id) * (inSemis ? 1.0f : 0.01f);
        }

    e.squashOn = b ("squash_on"); e.squashAmt = v ("squash_amt") * 0.01f; e.squashUp = v ("squash_up") * 0.01f;
    e.squashTime = v ("squash_time") * 0.01f;
    e.bandDb = { v ("squash_low"), v ("squash_mid"), v ("squash_high") };

    e.printOn = b ("print_on"); e.printLen = i ("print_len"); e.printLoop = b ("print_loop");

    e.growl = v ("growl") * 0.01f;
    e.midOn = b ("mid_on"); e.midLevel = v ("mid_level") * 0.01f; e.midRatio = i ("mid_ratio"); e.midFm = v ("mid_fm") * 0.01f; e.midFb = v ("mid_fb") * 0.01f;
    e.midType = i ("mid_type"); e.wtTable = i ("wt_table"); e.wtPos = v ("wt_pos") * 0.01f; e.wtWarp = v ("wt_warp") * 0.01f;
    e.postDrive = v ("post_drive") * 0.01f;
    e.uniVoices = i ("uni_voices"); e.uniDetune = v ("uni_detune") * 0.01f; e.uniSpread = v ("uni_spread") * 0.01f;
    e.noiseLevel = v ("noise_level") * 0.01f; e.noiseColor = v ("noise_color") * 0.01f;
    e.mangle = v ("mangle") * 0.01f; e.monoBelow = v ("mono_below"); e.width = v ("width") * 0.01f;
    e.clip = i ("clip"); e.outDb = v ("out_gain");
    e.smpOn = b ("smp_on"); e.smpLevelDb = v ("smp_level"); e.smpRoute = i ("smp_route");
    e.smpFollow = i ("smp_keys") == 0; e.smpRoot = i ("smp_root"); e.smpTune = v ("smp_tune");
    e.smpHold = i ("smp_mode") == 1; e.smpStart = v ("smp_start") * 0.01f; e.smpLowCut = v ("smp_lowcut");
    return e;
}

void ToxnAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();
    Transport t;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            t.hasHost = wrapperType != wrapperType_Standalone;
            t.playing = pos->getIsPlaying();
            if (auto bpm = pos->getBpm()) t.bpm = *bpm;
            if (auto q = pos->getPpqPosition()) t.ppq = *q; else t.playing = false;
            if (auto sig = pos->getTimeSignature()) { t.numerator = std::max (1, sig->numerator); t.denominator = std::max (1, sig->denominator); }
        }
    handleMidiLearn (midi);
    keyboardState.processNextMidiBuffer (midi, 0, buffer.getNumSamples(), true);
    int hitAt = -1, hitNote = 36;
    for (const auto meta : midi)
        if (meta.getMessage().isNoteOn()) { hitAt = meta.samplePosition; hitNote = meta.getMessage().getNoteNumber(); break; }
    engine.process (buffer, midi, readParams(), t);
    takes.process (buffer, hitAt, hitNote, engine.soundingNow.load());   // for DRAG OUT
}

//==============================================================================
// MIDI learn. A learned CC moves its parameter like the host's own automation would. The notes still play.
void ToxnAudioProcessor::handleMidiLearn (const juce::MidiBuffer& midi)
{
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        if (! m.isController()) continue;
        const int slot = (m.getChannel() - 1) * 128 + m.getControllerNumber();
        if (slot < 0 || slot >= numCcSlots) continue;
        const int learning = learnParam.exchange (-1);
        if (learning >= 0 && learning < (int) rangedParams.size())
        {
            for (auto& a : ccMap) { int expected = learning; a.compare_exchange_strong (expected, -1); }
            ccMap[(size_t) slot].store (learning);
            lastLearnedParam.store (learning);
            ++learnSerial;
        }
        const int idx = ccMap[(size_t) slot].load();
        if (idx >= 0 && idx < (int) rangedParams.size())
        {
            auto* prm = rangedParams[(size_t) idx];
            const float v = (float) m.getControllerValue() / 127.0f;
            if (std::abs (prm->getValue() - v) > 1.0e-4f) prm->setValueNotifyingHost (v);
        }
    }
}

void ToxnAudioProcessor::forgetMidi (const std::string& id)
{
    const int idx = paramIndex (id);
    if (idx < 0) return;
    for (auto& a : ccMap) { int expected = idx; a.compare_exchange_strong (expected, -1); }
    if (learnParam.load() == idx) learnParam.store (-1);
}

juce::String ToxnAudioProcessor::midiLabel (const std::string& id) const
{
    const int idx = paramIndex (id);
    if (idx < 0) return {};
    for (int s = 0; s < numCcSlots; ++s)
        if (ccMap[(size_t) s].load() == idx)
            return "CC " + juce::String (s % 128) + ", channel " + juce::String (s / 128 + 1);
    return {};
}

std::string ToxnAudioProcessor::learningParam() const
{
    const int idx = learnParam.load();
    return idx >= 0 && idx < (int) paramDefs().size() ? paramDefs()[(size_t) idx].id : std::string();
}

std::string ToxnAudioProcessor::lastLearned() const
{
    const int idx = lastLearnedParam.load();
    return idx >= 0 && idx < (int) paramDefs().size() ? paramDefs()[(size_t) idx].id : std::string();
}

juce::ValueTree ToxnAudioProcessor::midiMapTree() const
{
    juce::ValueTree t ("MIDIMAP");
    for (int s = 0; s < numCcSlots; ++s)
    {
        const int idx = ccMap[(size_t) s].load();
        if (idx < 0 || idx >= (int) paramDefs().size()) continue;
        juce::ValueTree c ("CC");
        c.setProperty ("channel", s / 128 + 1, nullptr);
        c.setProperty ("cc", s % 128, nullptr);
        c.setProperty ("param", juce::String (paramDefs()[(size_t) idx].id), nullptr);
        t.appendChild (c, nullptr);
    }
    return t;
}

void ToxnAudioProcessor::loadMidiMap (const juce::ValueTree& t)
{
    for (auto& a : ccMap) a.store (-1);
    learnParam.store (-1);
    if (! t.isValid()) return;
    for (const auto& c : t)
    {
        const int ch = (int) c.getProperty ("channel", 0), cc = (int) c.getProperty ("cc", -1);
        const int idx = paramIndex (c.getProperty ("param").toString().toStdString());
        if (ch >= 1 && ch <= 16 && cc >= 0 && cc < 128 && idx >= 0)
            ccMap[(size_t) ((ch - 1) * 128 + cc)].store (idx);
    }
}

//==============================================================================
void ToxnAudioProcessor::setParamPlain (const juce::String& id, float plain)
{
    if (auto* param = apvts.getParameter (id))
    {
        param->beginChangeGesture();
        param->setValueNotifyingHost (param->convertTo0to1 (plain));
        param->endChangeGesture();
    }
}

void ToxnAudioProcessor::beginBulkEdit()
{
    if (gestureDepth++ == 0) gestureStart = captureValues();
}

void ToxnAudioProcessor::endBulkEdit()
{
    if (gestureDepth > 0 && --gestureDepth == 0) pushUndo (std::move (gestureStart));
}

//==============================================================================
// Undo and redo keep whole settings, so one step puts back a knob move, a preset, ROLL or a snapshot.
ToxnAudioProcessor::Values ToxnAudioProcessor::captureValues() const
{
    Values v;
    v.reserve (paramDefs().size());
    for (const auto& d : paramDefs()) v.push_back (p (d.id)->load());
    return v;
}

void ToxnAudioProcessor::applyValues (const Values& v, bool keepLevels)
{
    const auto& defs = paramDefs();
    if (v.size() != defs.size()) return;
    applyingBulk = true;
    for (size_t i = 0; i < defs.size(); ++i)
    {
        const auto& d = defs[i];
        if (keepLevels && d.id == "out_gain") continue;
        if (std::abs (p (d.id)->load() - v[i]) > 1.0e-6f) setParamPlain (d.id, v[i]);
    }
    applyingBulk = false;
}

void ToxnAudioProcessor::applyPresetValues (const std::vector<std::pair<std::string, float>>& values)
{
    Values v;
    for (const auto& d : paramDefs())
    {
        float x = d.def;
        for (const auto& [id, val] : values) if (id == d.id) x = val;
        v.push_back (x);
    }
    applyValues (v, true);
}

void ToxnAudioProcessor::pushUndo (Values before, juce::String beforeName)
{
    if (before == captureValues()) return;
    undoStack.push_back ({ std::move (before), beforeName.isNotEmpty() ? beforeName : getPresetName() });
    if (undoStack.size() > 64) undoStack.erase (undoStack.begin());
    redoStack.clear();
}

void ToxnAudioProcessor::parameterGestureChanged (int, bool starting)
{
    if (applyingBulk || ! juce::MessageManager::existsAndIsCurrentThread()) return;
    if (starting)
    {
        if (gestureDepth++ == 0) gestureStart = captureValues();
    }
    else if (gestureDepth > 0 && --gestureDepth == 0)
        pushUndo (std::move (gestureStart));
}

void ToxnAudioProcessor::undo()
{
    if (undoStack.empty()) return;
    redoStack.push_back ({ captureValues(), getPresetName() });
    auto e = std::move (undoStack.back());
    undoStack.pop_back();
    applyValues (e.values, false);
    apvts.state.setProperty ("presetName", e.name, nullptr);
}

void ToxnAudioProcessor::redo()
{
    if (redoStack.empty()) return;
    undoStack.push_back ({ captureValues(), getPresetName() });
    auto e = std::move (redoStack.back());
    redoStack.pop_back();
    applyValues (e.values, false);
    apvts.state.setProperty ("presetName", e.name, nullptr);
}

//==============================================================================
juce::File ToxnAudioProcessor::presetFolder()
{
   #if JUCE_MAC
    const auto root = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Library/Audio/Presets");
    const auto dir = root.getChildFile ("McEastlandAudio/TOXN"), old = root.getChildFile ("McEastland Media Group/TOXN");
   #else
    const auto root = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
    const auto dir = root.getChildFile ("McEastlandAudio/TOXN/Presets"), old = root.getChildFile ("McEastland Media Group/TOXN/Presets");
   #endif
    // The company is now McEastlandAudio: bring presets saved under the old name across, once
    if (! dir.isDirectory() && old.isDirectory())
        old.copyDirectoryTo (dir);
    return dir;
}

void ToxnAudioProcessor::refreshUserPresets()
{
    presets.clear();
    const auto& f = factoryPresets();
    for (int i = 0; i < (int) f.size(); ++i)
        presets.push_back ({ f[(size_t) i].name, f[(size_t) i].category, f[(size_t) i].tag, i, {} });
    auto files = presetFolder().findChildFiles (juce::File::findFiles, false, "*.toxnpreset");
    files.sort();
    for (const auto& file : files)
        if (auto xml = juce::XmlDocument::parse (file))
            presets.push_back ({ xml->getStringAttribute ("name", file.getFileNameWithoutExtension()), "YOURS",
                                 xml->getStringAttribute ("tag", "YOUR PRESET"), -1, file });
}

int ToxnAudioProcessor::getPresetIndex() const
{
    const auto name = getPresetName();
    for (int i = 0; i < (int) presets.size(); ++i) if (presets[(size_t) i].name == name) return i;
    return -1;
}

juce::String ToxnAudioProcessor::getPresetTag() const
{
    const int i = getPresetIndex();
    if (i >= 0) return presets[(size_t) i].tag;
    if (getPresetName().startsWith ("RANDOM")) return "RANDOM";
    return getPresetName().startsWith ("ROLL") ? "ROLLED" : "EDITED";
}

void ToxnAudioProcessor::loadPreset (int index)
{
    if (index < 0 || index >= (int) presets.size()) return;
    const auto& pr = presets[(size_t) index];
    const auto before = captureValues();
    const auto beforeName = getPresetName();
    if (pr.factoryIndex >= 0)
    {
        const auto& fp = factoryPresets()[(size_t) pr.factoryIndex];
        if (fp.macros.empty()) resetMacros();
        else
        {
            for (auto& mm : macros) for (auto& sl : mm) { sl.param = -1; sl.depth = 0.0f; }
            for (const auto& m : fp.macros) assignMacro (m.macro - 1, m.id, m.depth);
            ++macroChanges;
        }
        applyPresetValues (fp.values);
    }
    else if (auto xml = juce::XmlDocument::parse (pr.file))
    {
        // your macros, and your wavetable (kept inside the preset, so it travels with it)
        if (auto* me = xml->getChildByName ("MACROS")) loadMacroTree (juce::ValueTree::fromXml (*me));
        else resetMacros();
        if (auto* we = xml->getChildByName ("WAVETABLE"))
            if (auto wt = wavetableFromTree (juce::ValueTree::fromXml (*we))) setUserWavetable (wt);
        std::vector<std::pair<std::string, float>> vals;
        for (auto* e : xml->getChildWithTagNameIterator ("PARAM"))
            vals.emplace_back (e->getStringAttribute ("id").toStdString(), (float) e->getDoubleAttribute ("value"));
        // your preset remembers which file its SAMPLE was: load it again if it isn't the one loaded now
        if (auto* se = xml->getChildByName ("SAMPLE"))
        {
            const juce::File f (se->getStringAttribute ("path"));
            const auto cur = getSample();
            if (f.existsAsFile() && (cur == nullptr || cur->path != f.getFullPathName())) loadSampleFile (f);
        }
        applyPresetValues (vals);
    }
    apvts.state.setProperty ("presetName", pr.name, nullptr);
    pushUndo (before, beforeName);
}

void ToxnAudioProcessor::stepPreset (int delta)
{
    if (presets.empty()) return;
    const int n = (int) presets.size();
    int i = getPresetIndex();
    i = i < 0 ? (delta > 0 ? 0 : n - 1) : ((i + delta) % n + n) % n;
    loadPreset (i);
}

juce::String ToxnAudioProcessor::saveUserPreset (const juce::String& rawName)
{
    const auto name = rawName.trim();
    if (name.isEmpty()) return "Give the preset a name first.";
    const auto folder = presetFolder();
    if (! folder.createDirectory()) return "Couldn't create the preset folder " + folder.getFullPathName();
    juce::XmlElement xml ("ToxnPreset");
    xml.setAttribute ("name", name);
    const bool tearout = p ("talk_on")->load() > 0.5f || p ("move_on")->load() > 0.5f;
    xml.setAttribute ("tag", tearout ? "YOUR TEAROUT" : "YOUR 808");
    xml.setAttribute ("version", JucePlugin_VersionString);
    for (const auto& d : paramDefs())
    {
        if (d.id == "out_gain") continue;
        auto* e = xml.createNewChildElement ("PARAM");
        e->setAttribute ("id", juce::String (d.id));
        e->setAttribute ("value", (double) p (d.id)->load());
    }
    if (auto sd = getSample(); sd != nullptr && sd->path.isNotEmpty())
    {
        auto* se = xml.createNewChildElement ("SAMPLE");
        se->setAttribute ("path", sd->path);
        se->setAttribute ("name", sd->name);
    }
    if (auto mx = macroTree().createXml()) xml.addChildElement (mx.release());
    if (auto wt = engine.getUserWavetable(); wt != nullptr && (int) std::lround (p ("wt_table")->load()) == kUserTable)
        if (auto wx = wavetableTree (*wt).createXml()) xml.addChildElement (wx.release());
    const auto file = folder.getChildFile (juce::File::createLegalFileName (name) + ".toxnpreset");
    if (! xml.writeTo (file)) return "Couldn't write " + file.getFullPathName();
    refreshUserPresets();
    apvts.state.setProperty ("presetName", name, nullptr);
    return {};
}

void ToxnAudioProcessor::rollPreset()
{
    // a random factory preset as a starting point, then its mangling knobs nudged and now and then a GRIT type swapped
    const auto before = captureValues();
    const auto beforeName = getPresetName();
    const auto& f = factoryPresets();
    std::vector<int> pool;
    for (int i = 1; i < (int) f.size(); ++i)
        if (juce::String (f[(size_t) i].name) != getPresetName()) pool.push_back (i);
    if (pool.empty()) return;
    const int pick = pool[(size_t) random.nextInt ((int) pool.size())];
    applyPresetValues (f[(size_t) pick].values);
    applyingBulk = true;
    for (const auto& d : paramDefs())
    {
        if (d.kind != ParamDef::Float) continue;
        const bool knob = d.id.rfind ("grit", 0) == 0 || d.id.rfind ("talk_", 0) == 0 || d.id.rfind ("comb_", 0) == 0
                       || d.id.rfind ("move_to", 0) == 0 || d.id == "osc_shape" || d.id == "squash_amt" || d.id == "squash_up";
        if (! knob) continue;
        const float range = d.max - d.min;
        setParamPlain (d.id, juce::jlimit (d.min, d.max, p (d.id)->load() + range * 0.15f * (random.nextFloat() * 2.0f - 1.0f)));
    }
    if (random.nextFloat() < 0.5f)
    {
        const int k = random.nextInt (kNumStages);
        setParamPlain (stageId (k, "type"), (float) (1 + random.nextInt ((int) gritTypes().size() - 1)));
    }
    applyingBulk = false;
    apvts.state.setProperty ("presetName", juce::String ("ROLL from ") + f[(size_t) pick].name, nullptr);
    pushUndo (before, beforeName);
}

//==============================================================================
// Snapshots: four complete settings you can flip between. The active one follows your edits.
juce::ValueTree ToxnAudioProcessor::snapshotTree (int i, bool create)
{
    auto snaps = apvts.state.getChildWithName ("SNAPSHOTS");
    if (! snaps.isValid())
    {
        if (! create) return {};
        snaps = juce::ValueTree ("SNAPSHOTS");
        apvts.state.appendChild (snaps, nullptr);
    }
    for (auto c : snaps) if ((int) c.getProperty ("slot", -1) == i) return c;
    if (! create) return {};
    juce::ValueTree c ("SNAP");
    c.setProperty ("slot", i, nullptr);
    snaps.appendChild (c, nullptr);
    return c;
}

bool ToxnAudioProcessor::snapshotHasData (int i) const
{
    return const_cast<ToxnAudioProcessor*> (this)->snapshotTree (i, false).isValid();
}

static void storeSnapshot (juce::ValueTree t, int slot, const std::vector<float>& v, const juce::String& presetName)
{
    t.removeAllProperties (nullptr);
    t.setProperty ("slot", slot, nullptr);
    const auto& defs = paramDefs();
    for (size_t i = 0; i < defs.size(); ++i) t.setProperty (juce::Identifier (defs[i].id), v[i], nullptr);
    t.setProperty ("presetName", presetName, nullptr);
}

void ToxnAudioProcessor::selectSnapshot (int i)
{
    i = juce::jlimit (0, 3, i);
    const int cur = getActiveSnapshot();
    if (i == cur) return;
    const auto now = captureValues();
    const auto nowName = getPresetName();
    storeSnapshot (snapshotTree (cur, true), cur, now, nowName);
    auto t = snapshotTree (i, false);
    apvts.state.setProperty ("snapshot", i, nullptr);
    if (! t.isValid()) return;   // an empty snapshot starts as a copy of what you have now
    Values v = now;
    const auto& defs = paramDefs();
    for (size_t k = 0; k < defs.size(); ++k)
        if (t.hasProperty (juce::Identifier (defs[k].id))) v[k] = (float) t.getProperty (juce::Identifier (defs[k].id));
    applyValues (v, false);
    apvts.state.setProperty ("presetName", t.getProperty ("presetName", nowName), nullptr);
    pushUndo (now, nowName);
}

void ToxnAudioProcessor::copySnapshotTo (int i)
{
    i = juce::jlimit (0, 3, i);
    storeSnapshot (snapshotTree (i, true), i, captureValues(), getPresetName());
}

//==============================================================================
void ToxnAudioProcessor::setPrint (std::shared_ptr<const PrintData> pd)
{
    keepAlive[1] = keepAlive[0];
    keepAlive[0] = engine.getPrint();
    engine.setPrint (std::move (pd));
}

void ToxnAudioProcessor::printSound()
{
    const double rate = getSampleRate() > 0.0 ? getSampleRate() : 48000.0;
    auto pd = Engine::renderPrint (readParams(), rate, (double) engine.bpm.load(), engine.getPrint(), engine.getSample(), engine.getUserWavetable());
    setPrint (pd);
    if (p ("print_on")->load() < 0.5f) setParamPlain ("print_on", 1.0f);
}

void ToxnAudioProcessor::clearPrint()
{
    setPrint (nullptr);
    if (p ("print_on")->load() > 0.5f) setParamPlain ("print_on", 0.0f);
}

void ToxnAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("pluginVersion", JucePlugin_VersionString, nullptr);
    state.removeChild (state.getChildWithName ("PRINT"), nullptr);
    if (auto pd = engine.getPrint(); pd != nullptr && ! pd->samples.empty())
    {
        // the print is kept with the session, as 16-bit samples
        juce::MemoryBlock mb (pd->samples.size() * sizeof (juce::int16));
        auto* d = static_cast<juce::int16*> (mb.getData());
        for (size_t i = 0; i < pd->samples.size(); ++i)
            d[i] = juce::ByteOrder::swapIfBigEndian ((juce::int16) juce::jlimit (-32767, 32767, juce::roundToInt (pd->samples[i] * 32767.0f)));
        juce::ValueTree pt ("PRINT");
        pt.setProperty ("rate", pd->sampleRate, nullptr);
        pt.setProperty ("layers", pd->layers, nullptr);
        pt.setProperty ("data", mb.toBase64Encoding(), nullptr);
        state.appendChild (pt, nullptr);
    }
    state.removeChild (state.getChildWithName ("SAMPLE"), nullptr);
    if (auto sd = engine.getSample(); sd != nullptr && ! sd->samples.empty())
    {
        // your SAMPLE is kept inside the session too (16-bit), so the Live set still has it on another computer
        juce::MemoryBlock mb (sd->samples.size() * sizeof (juce::int16));
        auto* d = static_cast<juce::int16*> (mb.getData());
        for (size_t i = 0; i < sd->samples.size(); ++i)
            d[i] = juce::ByteOrder::swapIfBigEndian ((juce::int16) juce::jlimit (-32767, 32767, juce::roundToInt (sd->samples[i] * 32767.0f)));
        juce::ValueTree st ("SAMPLE");
        st.setProperty ("rate", sd->sampleRate, nullptr);
        st.setProperty ("name", sd->name, nullptr);
        st.setProperty ("path", sd->path, nullptr);
        st.setProperty ("data", mb.toBase64Encoding(), nullptr);
        state.appendChild (st, nullptr);
    }
    state.removeChild (state.getChildWithName ("WAVETABLE"), nullptr);
    if (auto wt = engine.getUserWavetable(); wt != nullptr) state.appendChild (wavetableTree (*wt), nullptr);
    state.removeChild (state.getChildWithName ("MACROS"), nullptr);
    state.appendChild (macroTree(), nullptr);
    state.removeChild (state.getChildWithName ("MIDIMAP"), nullptr);
    state.appendChild (midiMapTree(), nullptr);   // your MIDI learn travels with the Live set
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, destData);
}

void ToxnAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            auto pt = tree.getChildWithName ("PRINT");
            std::shared_ptr<PrintData> pd;
            if (pt.isValid())
            {
                juce::MemoryBlock mb;
                if (mb.fromBase64Encoding (pt.getProperty ("data").toString()) && mb.getSize() >= 2)
                {
                    pd = std::make_shared<PrintData>();
                    pd->sampleRate = (double) pt.getProperty ("rate", 48000.0);
                    pd->layers = (int) pt.getProperty ("layers", 1);
                    const auto* d = static_cast<const juce::int16*> (mb.getData());
                    pd->samples.resize (mb.getSize() / sizeof (juce::int16));
                    for (size_t i = 0; i < pd->samples.size(); ++i)
                        pd->samples[i] = (float) juce::ByteOrder::swapIfBigEndian (d[i]) / 32767.0f;
                }
                tree.removeChild (pt, nullptr);
            }
            auto st = tree.getChildWithName ("SAMPLE");
            std::shared_ptr<SampleData> sd;
            if (st.isValid())
            {
                juce::MemoryBlock mb;
                if (mb.fromBase64Encoding (st.getProperty ("data").toString()) && mb.getSize() >= 2)
                {
                    sd = std::make_shared<SampleData>();
                    sd->sampleRate = (double) st.getProperty ("rate", 44100.0);
                    sd->name = st.getProperty ("name").toString();
                    sd->path = st.getProperty ("path").toString();
                    const auto* d = static_cast<const juce::int16*> (mb.getData());
                    sd->samples.resize (mb.getSize() / sizeof (juce::int16));
                    for (size_t i = 0; i < sd->samples.size(); ++i)
                        sd->samples[i] = (float) juce::ByteOrder::swapIfBigEndian (d[i]) / 32767.0f;
                }
                tree.removeChild (st, nullptr);
            }
            const auto map = tree.getChildWithName ("MIDIMAP");
            loadMidiMap (map);
            if (map.isValid()) tree.removeChild (map, nullptr);
            const auto wtt = tree.getChildWithName ("WAVETABLE");
            auto wt = wavetableFromTree (wtt);
            if (wtt.isValid()) tree.removeChild (wtt, nullptr);
            const auto mt = tree.getChildWithName ("MACROS");
            if (mt.isValid()) { loadMacroTree (mt); tree.removeChild (mt, nullptr); }
            else resetMacros();   // a set saved before 0.4: the standard assignments (the macros sit at 0, so nothing changes)
            apvts.replaceState (tree);
            setPrint (pd);
            setSampleData (sd);
            setUserWavetable (wt);
            undoStack.clear(); redoStack.clear();
        }
}

//==============================================================================
// SAMPLE: your own sound, played with each note
void ToxnAudioProcessor::setSampleData (std::shared_ptr<const SampleData> sd)
{
    sampleKeep[1] = sampleKeep[0];
    sampleKeep[0] = engine.getSample();
    engine.setSample (std::move (sd));
}

juce::String ToxnAudioProcessor::loadSampleFile (const juce::File& f)
{
    if (! f.existsAsFile()) return "Couldn't find " + f.getFullPathName();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (f));
    if (reader == nullptr) return f.getFileName() + " isn't a sound file TOXN can read. Try WAV, AIFF, FLAC, OGG or MP3.";
    if (reader->sampleRate < 8000.0 || reader->lengthInSamples < 64) return f.getFileName() + " is too short to play.";
    const auto len = (int) std::min<juce::int64> (reader->lengthInSamples, (juce::int64) (reader->sampleRate * maxSampleSeconds));
    const int ch = (int) juce::jlimit (1u, 2u, reader->numChannels);
    juce::AudioBuffer<float> buf (ch, len);
    if (! reader->read (&buf, 0, len, 0, true, ch > 1)) return "Couldn't read " + f.getFileName();
    auto sd = std::make_shared<SampleData>();
    sd->sampleRate = reader->sampleRate;
    sd->name = f.getFileNameWithoutExtension();
    sd->path = f.getFullPathName();
    sd->samples.resize ((size_t) len);
    for (int i = 0; i < len; ++i)
    {
        float x = buf.getSample (0, i);
        if (ch > 1) x = 0.5f * (x + buf.getSample (1, i));   // the layer is mono, like the 808
        sd->samples[(size_t) i] = std::isfinite (x) ? juce::jlimit (-1.0f, 1.0f, x) : 0.0f;
    }
    setSampleData (sd);
    if (p ("smp_on")->load() < 0.5f) setParamPlain ("smp_on", 1.0f);
    return {};
}

void ToxnAudioProcessor::clearSample()
{
    setSampleData (nullptr);
    if (p ("smp_on")->load() > 0.5f) setParamPlain ("smp_on", 0.0f);
}

//==============================================================================
// DRAG OUT: what you last played, written as a WAV for the DAW
juce::File ToxnAudioProcessor::bounceFolder()
{
    auto music = juce::File::getSpecialLocation (juce::File::userMusicDirectory);
    if (! music.isDirectory()) music = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);
    return music.getChildFile ("McEastlandAudio").getChildFile ("TOXN Bounces");
}

juce::File ToxnAudioProcessor::writeTake (juce::String& error)
{
    auto take = takes.copyTake();
    if (take.audio.getNumSamples() < 16 || take.sampleRate <= 0.0) { error = "Play a note first, then drag."; return {}; }
    const auto folder = bounceFolder();
    if (! folder.createDirectory()) { error = "Couldn't make the folder " + folder.getFullPathName(); return {}; }
    auto name = getPresetName().trim();
    if (name.isEmpty()) name = "Init";
    const juce::String base = juce::File::createLegalFileName ("TOXN " + name + " " + juce::String (noteName (take.note)));
    auto file = folder.getNonexistentChildFile (base, ".wav", false);
    std::unique_ptr<juce::OutputStream> out (file.createOutputStream().release());
    if (out == nullptr) { error = "Couldn't write " + file.getFullPathName(); return {}; }
    juce::WavAudioFormat wav;
    auto w = wav.createWriterFor (out, juce::AudioFormatWriterOptions{}.withSampleRate (take.sampleRate)
                                                                      .withNumChannels (2).withBitsPerSample (24));
    if (w == nullptr) { file.deleteFile(); error = "Couldn't write a WAV at this sample rate."; return {}; }
    if (! w->writeFromAudioSampleBuffer (take.audio, 0, take.audio.getNumSamples())) { error = "Couldn't write " + file.getFullPathName(); return {}; }
    w.reset();
    return file;
}

//==============================================================================
// RANDOM: a fresh patch from scratch. Everything is picked inside ranges that keep it musical, then a short note
// is rendered off-screen: near silence or plain noise is thrown away and another is rolled.
namespace
{
/** How noise-like a sound is, 0 (pure tone) to 1 (white noise), over 100 Hz to 10 kHz. */
float flatness (const std::vector<float>& x, double sr)
{
    constexpr int order = 11, n = 1 << order;
    if ((int) x.size() < n + (int) (sr * 0.02)) return 1.0f;
    juce::dsp::FFT fft (order);
    std::vector<float> buf ((size_t) n * 2);
    double sumLog = 0.0, sum = 0.0; int bins = 0;
    const int lo = (int) (100.0 * n / sr), hi = std::min (n / 2 - 1, (int) (10000.0 * n / sr));
    for (int start = (int) (sr * 0.02); start + n <= (int) x.size(); start += n)
    {
        for (int i = 0; i < n; ++i) buf[(size_t) i] = x[(size_t) (start + i)] * (0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) n));
        std::fill (buf.begin() + n, buf.end(), 0.0f);
        fft.performFrequencyOnlyForwardTransform (buf.data());
        for (int k = lo; k <= hi; ++k)
        {
            const double pw = (double) buf[(size_t) k] * buf[(size_t) k] + 1.0e-12;
            sumLog += std::log (pw); sum += pw; ++bins;
        }
    }
    if (bins == 0) return 1.0f;
    return (float) (std::exp (sumLog / bins) / (sum / bins));
}
} // namespace

void ToxnAudioProcessor::randomPatch (int kind)
{
    const auto before = captureValues();
    const auto beforeName = getPresetName();
    const auto& defs = paramDefs();

    auto build = [&] (Values& v)
    {
        auto at = [&] (const std::string& id) -> float& { return v[(size_t) paramIndex (id)]; };
        auto set = [&] (const std::string& id, float x) { const auto* d = findDef (id); if (d != nullptr) at (id) = juce::jlimit (d->min, d->max, x); };
        auto rnd = [&] (float a, float b) { return a + (b - a) * random.nextFloat(); };
        auto chance = [&] (float pr) { return random.nextFloat() < pr; };
        auto pick = [&] (std::initializer_list<std::pair<int, float>> w)
        {
            float total = 0.0f; for (auto& x : w) total += x.second;
            float r = random.nextFloat() * total;
            for (auto& x : w) { if ((r -= x.second) <= 0.0f) return x.first; }
            return w.begin()->first;
        };
        // everything that shapes the sound starts from its default, then gets rolled. What you play with stays yours:
        // MONO/POLY, glide, bend, tune, output, PRINT and your SAMPLE.
        static const char* const keep[] = { "voice_mode", "glide", "bend", "osc_tune", "osc_fine", "out_gain", "print_on", "print_len",
                                            "print_loop", "mono_below", "clip" };
        for (size_t k = 0; k < defs.size(); ++k)
        {
            const auto& id = defs[k].id;
            bool kept = id.rfind ("smp_", 0) == 0;
            for (auto* x : keep) kept = kept || id == x;
            if (! kept) v[k] = defs[k].def;
        }
        for (int s = 0; s < kModSources; ++s)
            for (int dd = 0; dd < kModDests; ++dd)
                if (auto id = modId (s, dd); ! id.empty()) set (id, 0.0f);

        // ---- 808 core
        set ("osc_wave", (float) pick ({ { 0, 4.0f }, { 1, 2.0f }, { 2, 1.0f }, { 3, 2.0f }, { 4, 2.0f } }));
        set ("osc_shape", rnd (0, kind == 0 ? 60 : 35));
        set ("drop_amt", chance (0.25f) ? 0.0f : rnd (5, 24));
        set ("drop_time", rnd (35, 160));
        set ("click", rnd (0, 45));
        set ("sub_level", kind == 0 ? rnd (10, 45) : (chance (0.4f) ? rnd (5, 30) : 0.0f));
        set ("sub_oct", chance (0.2f) ? 1.0f : 0.0f);
        set ("amp_attack", rnd (0, 4));
        set ("amp_release", rnd (60, 300));
        if (kind == 0 && chance (0.55f)) { set ("amp_mode", 1.0f); set ("amp_decay", rnd (1500, 4000)); }
        else { set ("amp_mode", 0.0f); set ("amp_decay", rnd (kind == 0 ? 900.0f : 500.0f, 3200)); }

        if (kind == 1)
        {
            // a clean 808: now and then a little tube warmth, nothing else
            if (chance (0.35f))
            {
                set ("grit_on", 1.0f); set ("grit_order", 0.0f);
                set (stageId (0, "type"), 1.0f); set (stageId (0, "drive"), rnd (15, 45)); set (stageId (0, "mix"), rnd (50, 100));
                set (stageId (1, "type"), 0.0f); set (stageId (2, "type"), 0.0f);
                set ("grit_clean", rnd (60, 120));
            }
            set ("mangle", 50.0f); set ("growl", 0.0f); set ("width", rnd (0, 20));
            return;
        }

        // ---- LAYER: the FM growl the mangler chews on
        if (chance (0.85f))
        {
            set ("mid_on", 1.0f);
            set ("mid_level", rnd (60, 95)); set ("mid_ratio", (float) pick ({ { 0, 4.0f }, { 1, 2.0f }, { 2, 1.5f }, { 3, 2.0f } }));
            set ("mid_fm", rnd (15, 55)); set ("mid_fb", rnd (5, 45));
            if (chance (0.4f)) { set ("uni_voices", (float) (3 + random.nextInt (3))); set ("uni_detune", rnd (8, 35)); set ("uni_spread", rnd (30, 75)); }
            if (chance (0.2f)) { set ("noise_level", rnd (5, 22)); set ("noise_color", rnd (25, 80)); }
        }

        // ---- GRIT
        set ("grit_on", 1.0f);
        set ("grit_clean", rnd (70, 150));
        const int order = pick ({ { 0, 5.0f }, { 2, 3.0f }, { 1, 2.0f } });
        set ("grit_order", (float) order);
        // types: 1 tube, 2 hard clip, 3 wavefolder, 4 bitcrush, 5 rectify, 6 asym, 7 fuzz
        for (int k = 0; k < kNumStages; ++k)
        {
            int type;
            if (order == 2)
                type = k == 0 ? pick ({ { 1, 3.0f }, { 6, 2.0f }, { 0, 1.0f } })
                     : k == 1 ? pick ({ { 3, 3.0f }, { 7, 3.0f }, { 2, 2.0f }, { 6, 1.0f } })
                              : pick ({ { 2, 2.0f }, { 4, 1.0f }, { 5, 1.0f }, { 0, 2.0f } });
            else
                type = k == 0 ? pick ({ { 3, 3.0f }, { 7, 2.0f }, { 1, 2.0f }, { 6, 1.0f } })
                     : pick ({ { 0, 3.0f }, { 1, 2.0f }, { 2, 2.0f }, { 3, 1.0f }, { 7, 1.0f }, { 5, 1.0f }, { 4, 0.6f } });
            set (stageId (k, "type"), (float) type);
            set (stageId (k, "drive"), type == 4 ? rnd (15, 40) : rnd (25, 70));
            set (stageId (k, "tone"), rnd (-30, 35));
            set (stageId (k, "bias"), chance (0.4f) ? rnd (-35, 35) : 0.0f);
            set (stageId (k, "mix"), rnd (60, 100));
        }

        // ---- FILTER
        const bool filt = chance (0.55f);
        if (filt)
        {
            set ("filt_on", 1.0f);
            set ("filt_type", (float) pick ({ { 0, 4.0f }, { 1, 3.0f }, { 3, 1.0f }, { 2, 0.5f } }));
            set ("filt_cutoff", std::exp2 (rnd (std::log2 (500.0f), std::log2 (3500.0f))));
            set ("filt_reso", rnd (20, 65)); set ("filt_drive", rnd (10, 50)); set ("filt_key", rnd (30, 80));
        }

        // ---- TALK
        const bool talk = chance (0.75f);
        if (talk)
        {
            set ("talk_on", 1.0f);
            set ("talk_mode", (float) pick ({ { 0, 3.0f }, { 2, 2.0f }, { 1, 1.0f } }));
            set ("talk_vowel", rnd (0, 100)); set ("talk_size", rnd (-4, 4)); set ("talk_reso", rnd (40, 80));
            set ("comb_tune", (float) pick ({ { 12, 3.0f }, { 7, 1.0f }, { 19, 1.0f }, { 24, 1.0f }, { -12, 0.5f } }));
            set ("comb_fb", rnd (35, 80)); set ("talk_mix", rnd (60, 100));
            set ("post_drive", rnd (15, 50));
        }

        // ---- MOVE: a drawn wobble in time with the track, and where it goes
        set ("move_on", 1.0f);
        set ("move_rate", (float) pick ({ { 2, 3.0f }, { 3, 3.0f }, { 6, 2.0f }, { 1, 1.0f }, { 5, 1.0f }, { 4, 1.0f } }));
        const int lines = pick ({ { 0, 5.0f }, { 1, 2.0f }, { 2, 2.0f } });
        set ("move_shape", (float) lines);
        set ("move_retrig", chance (0.3f) ? 1.0f : 0.0f);
        auto shape = [&] (int which, int i) -> float
        {
            const float x = (float) i / (float) kMovePoints;
            switch (which)
            {
                case 0: return 50.0f - 50.0f * std::cos (juce::MathConstants<float>::twoPi * x);          // one wub
                case 1: return 50.0f - 50.0f * std::cos (juce::MathConstants<float>::twoPi * x * 2.0f);   // two
                case 2: return 50.0f - 50.0f * std::cos (juce::MathConstants<float>::twoPi * x * 4.0f);   // a trill
                case 3: return 100.0f * (1.0f - std::fmod (x * 2.0f, 1.0f));                               // falling saws
                case 4: return 100.0f * std::fmod (x * 2.0f, 1.0f);                                        // rising saws
                case 5: return x < 0.2f ? x * 500.0f : 100.0f * std::exp (-(x - 0.2f) * 4.0f);             // a yoi: up fast, fall slow
                default: return (float) (random.nextInt (5) * 25);                                          // steps
            }
        };
        const int a = random.nextInt (7);
        const int b = chance (0.3f) ? random.nextInt (7) : a;   // sometimes the second half does something else
        for (int i = 0; i < kMovePoints; ++i)
            set (pointId (i), shape (i < kMovePoints / 2 ? a : b, i));
        if (a == 6 || b == 6) set ("move_shape", 2.0f);

        // where MOVE goes: two or three places that suit what is switched on
        std::vector<std::pair<int, float>> dests;
        if (talk) dests.push_back ({ kDestVowel, 4.0f });
        if (filt) dests.push_back ({ kDestFilter, 4.0f });
        dests.push_back ({ kDestGrowl, 2.5f });
        dests.push_back ({ kDestGrit, 2.0f });
        if (v[(size_t) paramIndex ("mid_on")] > 0.5f) dests.push_back ({ kDestShape, 2.0f });
        if (talk && v[(size_t) paramIndex ("talk_mode")] > 0.5f) dests.push_back ({ kDestComb, 1.0f });
        const int nDest = 2 + (chance (0.4f) ? 1 : 0);
        for (int k = 0; k < nDest && ! dests.empty(); ++k)
        {
            float total = 0.0f; for (auto& x : dests) total += x.second;
            float r = random.nextFloat() * total; size_t idx = 0;
            for (; idx < dests.size() - 1; ++idx) if ((r -= dests[idx].second) <= 0.0f) break;
            const int dd = dests[idx].first;
            dests.erase (dests.begin() + (long) idx);
            switch (dd)
            {
                case kDestVowel:  set (modId (0, dd), (chance (0.8f) ? 1.0f : -1.0f) * rnd (40, 90)); break;
                case kDestFilter: set (modId (0, dd), rnd (12, 42)); break;
                case kDestGrowl:  set (modId (0, dd), rnd (30, 75)); break;
                case kDestGrit:   set (modId (0, dd), rnd (20, 55)); break;
                case kDestShape:  set (modId (0, dd), rnd (20, 55)); break;
                case kDestComb:   set (modId (0, dd), rnd (-12, 12)); break;
                default: break;
            }
        }
        if (chance (0.25f)) set (modId (0, kDestChop), rnd (30, 80));
        if (chance (0.35f))   // MOVE 2 adds a second, faster movement on top
        {
            set ("move2_rate", (float) pick ({ { 4, 2.0f }, { 3, 2.0f }, { 7, 1.0f } }));
            set ("move2_wave", (float) random.nextInt (6));
            set (modId (3, talk ? kDestVowel : kDestGrowl), rnd (15, 40));
        }
        if (chance (0.3f)) { set ("menv_decay", rnd (150, 900)); set (modId (1, filt ? kDestFilter : kDestGrowl), filt ? rnd (12, 36) : rnd (25, 60)); }

        // ---- SQUASH and MASTER
        if (chance (0.8f))
        {
            set ("squash_on", 1.0f);
            set ("squash_amt", rnd (40, 80)); set ("squash_up", rnd (30, 70)); set ("squash_time", rnd (20, 60));
            set ("squash_low", rnd (-2, 2)); set ("squash_mid", rnd (-2, 3)); set ("squash_high", rnd (-4, 2));
        }
        set ("growl", chance (0.5f) ? rnd (0, 45) : 0.0f);
        set ("mangle", rnd (40, 60));
        set ("width", rnd (20, 60));
    };

    // roll, render a short note, keep the first one that sounds like something (or the best of the tries)
    const double rate = 48000.0;
    Values best;
    float bestScore = -1.0e9f;
    for (int tryNo = 0; tryNo < 10; ++tryNo)
    {
        Values v = captureValues();
        build (v);
        auto prm = paramsFrom ([&] (const std::string& id) { return v[(size_t) paramIndex (id)]; });
        prm.printOn = false; prm.smpOn = false; prm.printLen = 0;
        auto pd = Engine::renderPrint (prm, rate, (double) engine.bpm.load(), nullptr, nullptr);
        double sq = 0.0; float pk = 0.0f; bool finite = true;
        for (auto x : pd->samples) { if (! std::isfinite (x)) { finite = false; break; } sq += (double) x * x; pk = std::max (pk, std::abs (x)); }
        if (! finite || pd->samples.empty()) continue;
        const float rmsDb = juce::Decibels::gainToDecibels ((float) std::sqrt (sq / (double) pd->samples.size()), -120.0f);
        const float flat = kind == 0 ? flatness (pd->samples, rate) : 0.0f;
        // loud enough to hear, not plain noise
        const float score = -std::max (0.0f, -30.0f - rmsDb) - 60.0f * std::max (0.0f, flat - 0.25f);
        if (score > bestScore) { bestScore = score; best = v; }
        if (score >= 0.0f) break;
    }
    if (best.empty()) return;
    applyValues (best, true);
    apvts.state.setProperty ("presetName", juce::String (kind == 0 ? "RANDOM Tearout " : "RANDOM 808 ") + juce::String (++randomCount), nullptr);
    pushUndo (before, beforeName);
}

juce::AudioProcessorEditor* ToxnAudioProcessor::createEditor() { return new ToxnAudioProcessorEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ToxnAudioProcessor(); }

//==============================================================================
// WAVETABLE: your own WAV as the LAYER's table
juce::ValueTree wavetableTree (const Wavetable& wt)
{
    juce::MemoryBlock mb (wt.raw.size() * sizeof (juce::int16));
    auto* d = static_cast<juce::int16*> (mb.getData());
    for (size_t i = 0; i < wt.raw.size(); ++i)
        d[i] = juce::ByteOrder::swapIfBigEndian ((juce::int16) juce::jlimit (-32767, 32767, juce::roundToInt (wt.raw[i] * 32767.0f)));
    juce::ValueTree t ("WAVETABLE");
    t.setProperty ("name", wt.name, nullptr);
    t.setProperty ("path", wt.path, nullptr);
    t.setProperty ("frames", wt.numFrames, nullptr);
    t.setProperty ("data", mb.toBase64Encoding(), nullptr);
    return t;
}

std::shared_ptr<const Wavetable> wavetableFromTree (const juce::ValueTree& t)
{
    if (! t.isValid()) return nullptr;
    juce::MemoryBlock mb;
    const int frames = (int) t.getProperty ("frames", 0);
    if (frames <= 0 || ! mb.fromBase64Encoding (t.getProperty ("data").toString())
        || mb.getSize() < (size_t) frames * Wavetable::frameLen * sizeof (juce::int16)) return nullptr;
    std::vector<float> raw ((size_t) frames * Wavetable::frameLen);
    const auto* d = static_cast<const juce::int16*> (mb.getData());
    for (size_t i = 0; i < raw.size(); ++i) raw[i] = (float) juce::ByteOrder::swapIfBigEndian (d[i]) / 32767.0f;
    return makeWavetable (std::move (raw), frames, t.getProperty ("name").toString(), t.getProperty ("path").toString());
}

void ToxnAudioProcessor::setUserWavetable (std::shared_ptr<const Wavetable> wt)
{
    tableKeep[1] = tableKeep[0];
    tableKeep[0] = engine.getUserWavetable();
    engine.setUserWavetable (std::move (wt));
}

juce::String ToxnAudioProcessor::loadWavetableFile (const juce::File& f)
{
    if (! f.existsAsFile()) return "Couldn't find " + f.getFullPathName();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (f));
    if (reader == nullptr) return f.getFileName() + " isn't a sound file TOXN can read. Try a WAV.";
    const auto len = (int) std::min<juce::int64> (reader->lengthInSamples, (juce::int64) 256 * Wavetable::frameLen);
    if (len < 16) return f.getFileName() + " is too short to use as a wave.";
    const int ch = (int) juce::jlimit (1u, 2u, reader->numChannels);
    juce::AudioBuffer<float> buf (ch, len);
    if (! reader->read (&buf, 0, len, 0, true, ch > 1)) return "Couldn't read " + f.getFileName();
    std::vector<float> mono ((size_t) len);
    for (int i = 0; i < len; ++i)
    {
        float x = buf.getSample (0, i);
        if (ch > 1) x = 0.5f * (x + buf.getSample (1, i));
        mono[(size_t) i] = std::isfinite (x) ? x : 0.0f;
    }
    std::vector<float> raw;
    const int frames = wavesFromAudio (mono.data(), len, raw);
    auto wt = makeWavetable (std::move (raw), frames, f.getFileNameWithoutExtension(), f.getFullPathName());
    if (wt == nullptr) return "Couldn't make a wavetable from " + f.getFileName();
    setUserWavetable (wt);
    if ((int) std::lround (p ("wt_table")->load()) != kUserTable) setParamPlain ("wt_table", (float) kUserTable);
    if (p ("mid_type")->load() < 0.5f) setParamPlain ("mid_type", 1.0f);
    if (p ("mid_on")->load() < 0.5f) setParamPlain ("mid_on", 1.0f);
    return {};
}

std::shared_ptr<const Wavetable> ToxnAudioProcessor::currentWavetable() const
{
    const int t = (int) std::lround (p ("wt_table")->load());
    if (t >= kUserTable)
        if (auto u = engine.getUserWavetable()) return u;
    return factoryWavetables()[(size_t) juce::jlimit (0, kNumFactoryTables - 1, t)];
}

//==============================================================================
// MACROS
bool ToxnAudioProcessor::canAssignToMacro (const std::string& id)
{
    const auto* d = findDef (id);
    return d != nullptr && (d->kind == ParamDef::Float || d->kind == ParamDef::Int) && ! isMacroId (id) && id != "out_gain";
}

std::vector<ToxnAudioProcessor::MacroTarget> ToxnAudioProcessor::macroTargets (int m) const
{
    std::vector<MacroTarget> r;
    if (m < 0 || m >= kNumMacros) return r;
    const auto& defs = paramDefs();
    for (int k = 0; k < kMacroSlots; ++k)
    {
        const int idx = macros[(size_t) m][(size_t) k].param.load();
        if (idx >= 0 && idx < (int) defs.size()) r.push_back ({ defs[(size_t) idx].id, macros[(size_t) m][(size_t) k].depth.load(), k });
    }
    return r;
}

int ToxnAudioProcessor::macroOf (const std::string& id) const
{
    const int idx = paramIndexFast (id);
    if (idx < 0) return -1;
    for (int m = 0; m < kNumMacros; ++m)
        for (auto& s : macros[(size_t) m]) if (s.param.load() == idx) return m;
    return -1;
}

bool ToxnAudioProcessor::assignMacro (int m, const std::string& id, float depth)
{
    if (m < 0 || m >= kNumMacros || ! canAssignToMacro (id)) return false;
    const int idx = paramIndexFast (id);
    for (auto& s : macros[(size_t) m]) if (s.param.load() == idx) { s.depth = depth; ++macroChanges; return true; }
    for (auto& s : macros[(size_t) m])
        if (s.param.load() < 0)
        {
            unassignMacro (id);
            s.depth = juce::jlimit (-1.0f, 1.0f, depth);
            s.param = idx;
            ++macroChanges;
            return true;
        }
    return false;
}

void ToxnAudioProcessor::unassignMacro (const std::string& id)
{
    const int idx = paramIndexFast (id);
    for (auto& mm : macros) for (auto& s : mm) if (idx >= 0 && s.param.load() == idx) { s.param = -1; s.depth = 0.0f; ++macroChanges; }
}

void ToxnAudioProcessor::setMacroDepth (int m, int slot, float depth)
{
    if (m < 0 || m >= kNumMacros || slot < 0 || slot >= kMacroSlots) return;
    macros[(size_t) m][(size_t) slot].depth = juce::jlimit (-1.0f, 1.0f, depth);
    ++macroChanges;
}

juce::ValueTree ToxnAudioProcessor::macroTree() const
{
    juce::ValueTree t ("MACROS");
    for (int m = 0; m < kNumMacros; ++m)
        for (const auto& mt : macroTargets (m))
        {
            juce::ValueTree a ("ASSIGN");
            a.setProperty ("macro", m + 1, nullptr);
            a.setProperty ("id", juce::String (mt.id), nullptr);
            a.setProperty ("depth", mt.depth, nullptr);
            t.appendChild (a, nullptr);
        }
    return t;
}

void ToxnAudioProcessor::loadMacroTree (const juce::ValueTree& t)
{
    for (auto& mm : macros) for (auto& s : mm) { s.param = -1; s.depth = 0.0f; }
    for (auto a : t)
        if (a.hasType ("ASSIGN"))
            assignMacro ((int) a.getProperty ("macro", 0) - 1, a.getProperty ("id").toString().toStdString(), (float) a.getProperty ("depth", 0.5));
    ++macroChanges;
}

void ToxnAudioProcessor::resetMacros()
{
    for (auto& mm : macros) for (auto& s : mm) { s.param = -1; s.depth = 0.0f; }
    // 1 GROWL, 2 MANGLE, 3 TALK, 4 TONE
    assignMacro (0, "growl", 0.7f);      assignMacro (0, "body", 0.25f);
    assignMacro (1, "mangle", 0.4f);     assignMacro (1, "grit1_drive", 0.35f);
    assignMacro (2, "talk_vowel", 0.8f); assignMacro (2, "comb_tune", 0.25f);
    assignMacro (3, "filt_cutoff", 0.45f); assignMacro (3, "wt_pos", 0.7f); assignMacro (3, "mid_fm", 0.4f);
    ++macroChanges;
}
