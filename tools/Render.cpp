// TOXN - renders a riff through the built TOXN.vst3 to a WAV, for listening and measuring.
// Usage: ToxnRender TOXN.vst3 out.wav "Preset Name" [param_id=value ...] [riff=0|1] [bpm=140]
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <cstdio>
#include "Presets.h"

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

struct Head final : juce::AudioPlayHead
{
    double bpm = 140.0, ppq = 0.0;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p; p.setBpm (bpm); p.setPpqPosition (ppq); p.setIsPlaying (true);
        p.setTimeSignature (juce::AudioPlayHead::TimeSignature { 4, 4 });
        return p;
    }
};

int main (int argc, char** argv)
{
    if (argc < 4) { std::printf ("usage: ToxnRender TOXN.vst3 out.wav preset [id=value ...]\n"); return 2; }
    juce::ScopedJuceInitialiser_GUI gui;
    juce::VST3PluginFormat vst3;
    juce::OwnedArray<juce::PluginDescription> types;
    vst3.findAllTypesForFile (types, juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]).getFullPathName());
    if (types.isEmpty()) { std::printf ("no plugin\n"); return 1; }
    juce::AudioPluginFormatManager fm; fm.addFormat (new juce::VST3PluginFormat());
    const double sr = 48000.0; const int block = 256;
    juce::String err;
    auto inst = fm.createPluginInstance (*types[0], sr, block, err);
    if (! inst) { std::printf ("%s\n", err.toRawUTF8()); return 1; }
    inst->setPlayConfigDetails (0, 2, sr, block);
    inst->prepareToPlay (sr, block);

    std::map<std::string, float> vals;
    const std::string preset = argv[3];
    bool found = preset == "-";
    for (const auto& fp : toxn::factoryPresets())
        if (preset == fp.name) { found = true; for (auto& kv : fp.values) vals[kv.first] = kv.second; }
    if (! found) { std::printf ("no preset %s\n", argv[3]); return 1; }
    int riff = 0; double bpm = 140.0, bars = 4.0;
    for (int a = 4; a < argc; ++a)
    {
        const juce::String s (argv[a]);
        const auto k = s.upToFirstOccurrenceOf ("=", false, false).toStdString();
        const float v = s.fromFirstOccurrenceOf ("=", false, false).getFloatValue();
        if (k == "riff") riff = (int) v; else if (k == "bpm") bpm = v; else if (k == "bars") bars = v; else vals[k] = v;
    }
    // set every parameter through the saved state: default, then the preset, then the overrides
    {
        juce::MemoryBlock s0; inst->getStateInformation (s0);
        auto ws = unwrap (s0);
        if (ws.plugin == nullptr) { std::printf ("no state\n"); return 1; }
        for (auto* e : ws.plugin->getChildIterator())
            if (e->hasTagName ("PARAM"))
                if (auto* d = toxn::findDef (e->getStringAttribute ("id").toStdString()))
                {
                    float v = d->def;
                    if (auto it = vals.find (d->id); it != vals.end()) v = it->second;
                    e->setAttribute ("value", v);
                }
        auto s1 = rewrap (ws);
        inst->setStateInformation (s1.getData(), (int) s1.getSize());
    }
    juce::MessageManager::getInstance()->runDispatchLoopUntil (50);

    Head head; head.bpm = bpm; inst->setPlayHead (&head);
    const double spq = sr * 60.0 / bpm;               // samples per quarter
    const int total = (int) (spq * 4.0 * bars + sr * 0.5);
    // riff 0: half-time dubstep, F1 held notes with gaps. riff 1: one long held note.
    struct N { double at, len; int note; };
    std::vector<N> notes;
    if (riff == 1) notes = { { 0.0, 4.0 * bars - 0.1, 41 } };
    else
    {
        const N bar[] = { { 0.0, 1.5, 41 }, { 1.5, 0.5, 41 }, { 2.0, 0.75, 44 }, { 3.0, 0.5, 39 }, { 3.5, 0.5, 41 } };
        for (int b = 0; b < (int) bars; ++b) for (auto n : bar) notes.push_back ({ n.at + 4.0 * b, n.len - 0.05, n.note });
    }
    juce::AudioBuffer<float> out (2, total), buf (2, block);
    for (int s = 0; s < total; s += block)
    {
        const int len = std::min (block, total - s);
        juce::MidiBuffer midi;
        for (auto& n : notes)
        {
            const int on = (int) (n.at * spq), off = (int) ((n.at + n.len) * spq);
            if (on >= s && on < s + len) midi.addEvent (juce::MidiMessage::noteOn (1, n.note, (juce::uint8) 112), on - s);
            if (off >= s && off < s + len) midi.addEvent (juce::MidiMessage::noteOff (1, n.note), off - s);
        }
        head.ppq = s / spq;
        buf.setSize (2, len, false, false, true); buf.clear();
        inst->processBlock (buf, midi);
        for (int c = 0; c < 2; ++c) out.copyFrom (c, s, buf, c, 0, len);
    }
    inst->setPlayHead (nullptr);
    juce::File f = juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]);
    f.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (f), sr, 2, 24, {}, 0));
    w->writeFromAudioSampleBuffer (out, 0, total);
    std::printf ("%s: peak %.3f\n", argv[2], out.getMagnitude (0, total));
    return 0;
}
