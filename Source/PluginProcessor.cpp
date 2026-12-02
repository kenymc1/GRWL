#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Presets.h"

using namespace toxn;

static juce::String formatValue (const ParamDef& d, float v)
{
    if ((d.id == "grit_clean" || d.id == "mono_below") && v < 0.5f) return "Off";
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
}

EngineParams ToxnAudioProcessor::readParams() const
{
    auto v = [this] (const std::string& id) { return p (id)->load(); };
    auto b = [&v] (const std::string& id) { return v (id) > 0.5f; };
    auto i = [&v] (const std::string& id) { return (int) std::lround (v (id)); };
    EngineParams e;
    e.poly = i ("voice_mode") == 1;
    e.glideMs = v ("glide");
    e.bendRange = i ("bend");
    e.wave = i ("osc_wave"); e.shape = v ("osc_shape") * 0.01f;
    e.tuneSt = (float) i ("osc_tune") + v ("osc_fine") * 0.01f;
    e.dropSt = v ("drop_amt"); e.dropMs = v ("drop_time");
    e.holdNote = i ("amp_mode") == 1;
    e.attackMs = v ("amp_attack"); e.decayMs = v ("amp_decay"); e.releaseMs = v ("amp_release");
    e.click = v ("click") * 0.01f; e.sub = v ("sub_level") * 0.01f; e.subDown = i ("sub_oct") == 1;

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
    e.postDrive = v ("post_drive") * 0.01f;
    e.uniVoices = i ("uni_voices"); e.uniDetune = v ("uni_detune") * 0.01f; e.uniSpread = v ("uni_spread") * 0.01f;
    e.noiseLevel = v ("noise_level") * 0.01f; e.noiseColor = v ("noise_color") * 0.01f;
    e.mangle = v ("mangle") * 0.01f; e.monoBelow = v ("mono_below"); e.width = v ("width") * 0.01f;
    e.clip = i ("clip"); e.outDb = v ("out_gain");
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
    engine.process (buffer, midi, readParams(), t);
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
    return getPresetName().startsWith ("ROLL") ? "ROLLED" : "EDITED";
}

void ToxnAudioProcessor::loadPreset (int index)
{
    if (index < 0 || index >= (int) presets.size()) return;
    const auto& pr = presets[(size_t) index];
    const auto before = captureValues();
    const auto beforeName = getPresetName();
    if (pr.factoryIndex >= 0)
        applyPresetValues (factoryPresets()[(size_t) pr.factoryIndex].values);
    else if (auto xml = juce::XmlDocument::parse (pr.file))
    {
        std::vector<std::pair<std::string, float>> vals;
        for (auto* e : xml->getChildWithTagNameIterator ("PARAM"))
            vals.emplace_back (e->getStringAttribute ("id").toStdString(), (float) e->getDoubleAttribute ("value"));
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
    auto pd = Engine::renderPrint (readParams(), rate, (double) engine.bpm.load(), engine.getPrint());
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
            const auto map = tree.getChildWithName ("MIDIMAP");
            loadMidiMap (map);
            if (map.isValid()) tree.removeChild (map, nullptr);
            apvts.replaceState (tree);
            setPrint (pd);
            undoStack.clear(); redoStack.clear();
        }
}

juce::AudioProcessorEditor* ToxnAudioProcessor::createEditor() { return new ToxnAudioProcessorEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ToxnAudioProcessor(); }
