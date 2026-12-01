// TOXN - opens the built TOXN.vst3 in a window and plays a bass line into it in real time, at 140 BPM,
// so the scope, analyzers, talk pad, tiles and meters can be checked (and screenshotted) without a DAW.
// Usage: ToxnUiPreview /path/to/TOXN.vst3 [seconds] [width] [Param Name=0..1 ...] [theme=0..2] [analyzer=0..3] [module=0..5] [print=1]
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <cstdio>

struct Head final : juce::AudioPlayHead
{
    std::atomic<double> ppq { 0.0 };
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo i; i.setIsPlaying (true); i.setBpm (140.0); i.setPpqPosition (ppq.load());
        i.setTimeSignature (TimeSignature { 4, 4 }); return i;
    }
};

/** One bar of bass at 140 BPM, in 16ths: note, start, length (in 16ths). Two notes overlap so MONO glides. */
struct Note { int note, start, len; };
static const Note bassLine[] = { { 36, 0, 5 }, { 36, 6, 2 }, { 39, 8, 3 }, { 43, 10, 3 }, { 34, 14, 2 } };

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

class Player final : public juce::Thread
{
public:
    Player (juce::AudioPluginInstance& p, double rate, Head& h) : juce::Thread ("player"), plug (p), sr (rate), head (h) {}
    void run() override
    {
        const int block = 512;
        juce::AudioBuffer<float> buf (2, block);
        const double sixteenth = sr * 60.0 / 140.0 / 4.0;
        const int bar = (int) (sixteenth * 16.0);
        long long pos = 0;
        auto next = juce::Time::getMillisecondCounterHiRes();
        while (! threadShouldExit())
        {
            juce::MidiBuffer midi;
            for (int i = 0; i < block; ++i)
            {
                const int inBar = (int) ((pos + i) % bar);
                for (auto& n : bassLine)
                {
                    if (inBar == (int) (n.start * sixteenth)) midi.addEvent (juce::MidiMessage::noteOn (1, n.note, (juce::uint8) 110), i);
                    if (inBar == (int) ((n.start + n.len) * sixteenth) % bar) midi.addEvent (juce::MidiMessage::noteOff (1, n.note), i);
                }
            }
            buf.clear();
            plug.processBlock (buf, midi);
            pos += block;
            head.ppq = (double) pos / sr * (140.0 / 60.0);
            next += block * 1000.0 / sr;
            const auto wait = next - juce::Time::getMillisecondCounterHiRes();
            if (wait > 0) juce::Thread::sleep ((int) wait);
        }
    }
private:
    juce::AudioPluginInstance& plug;
    double sr;
    Head& head;
};

/** Records one note of the plugin as it is set now, to load as a print (what PRINT does inside the plugin). */
static juce::String recordPrint (juce::AudioPluginInstance& inst, double sr)
{
    const int n = (int) (sr * 60.0 / 140.0 * 4.0);
    juce::AudioBuffer<float> buf (2, 512);
    juce::MemoryBlock mb ((size_t) n * sizeof (juce::int16));
    auto* d = static_cast<juce::int16*> (mb.getData());
    for (int s = 0; s < n; s += 512)
    {
        juce::MidiBuffer midi;
        if (s == 0) midi.addEvent (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 127), 0);
        buf.clear();
        inst.processBlock (buf, midi);
        for (int i = 0; i < 512 && s + i < n; ++i)
            d[s + i] = juce::ByteOrder::swapIfBigEndian ((juce::int16) juce::jlimit (-32767, 32767, juce::roundToInt (buf.getSample (0, i) * 32767.0f)));
    }
    juce::MidiBuffer off; off.addEvent (juce::MidiMessage::allNotesOff (1), 0);
    buf.clear(); inst.processBlock (buf, off);
    return mb.toBase64Encoding();
}

int main (int argc, char** argv)
{
    if (argc < 2) { std::printf ("usage: ToxnUiPreview TOXN.vst3 [seconds] [width] [Param=value ...]\n"); return 2; }
    const int seconds = argc > 2 ? std::atoi (argv[2]) : 6, width = argc > 3 ? std::atoi (argv[3]) : 1000;
    juce::ScopedJuceInitialiser_GUI gui;
    juce::AudioPluginFormatManager fm;
    fm.addFormat (new juce::VST3PluginFormat());
    juce::OwnedArray<juce::PluginDescription> types;
    juce::VST3PluginFormat().findAllTypesForFile (types, juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]).getFullPathName());
    if (types.isEmpty()) { std::printf ("could not load the plugin\n"); return 1; }
    const double sr = 48000.0;
    juce::String err;
    auto inst = fm.createPluginInstance (*types[0], sr, 512, err);
    if (! inst) { std::printf ("%s\n", err.toRawUTF8()); return 1; }
    inst->setPlayConfigDetails (0, 2, sr, 512);
    inst->prepareToPlay (sr, 512);

    juce::StringPairArray look;
    bool wantPrint = false;
    juce::String shotPath;
    for (int a = 4; a < argc; ++a)
    {
        const auto kv = juce::String (argv[a]);
        const auto name = kv.upToFirstOccurrenceOf ("=", false, false), value = kv.fromFirstOccurrenceOf ("=", false, false);
        if (name == "theme") { look.set ("uiTheme", value); continue; }
        if (name == "analyzer") { look.set ("uiAnalyzer", value); continue; }
        if (name == "module") { look.set ("uiModule", value); continue; }
        if (name == "keys") { look.set ("uiKeys", value); continue; }
        if (name == "shot") { shotPath = value; continue; }
        if (name == "print") { wantPrint = value.getIntValue() > 0; continue; }
        bool found = false;
        for (auto* p : inst->getParameters())
            if (p->getName (64) == name) { p->setValueNotifyingHost (value.getFloatValue()); found = true; }
        if (! found) std::printf ("no parameter called %s\n", name.toRawUTF8());
    }
    juce::MessageManager::getInstance()->runDispatchLoopUntil (100);

    {
        const auto printData = wantPrint ? recordPrint (*inst, sr) : juce::String();
        juce::MemoryBlock s0; inst->getStateInformation (s0);
        auto ws = unwrap (s0);
        if (auto* xml = ws.plugin.get())
        {
            for (auto& k : look.getAllKeys()) xml->setAttribute (k, look[k].getIntValue());
            if (wantPrint)
            {
                auto* pt = xml->createNewChildElement ("PRINT");
                pt->setAttribute ("rate", sr);
                pt->setAttribute ("layers", 2);
                pt->setAttribute ("data", printData);
                for (auto* e : xml->getChildIterator())
                    if (e->hasTagName ("PARAM") && e->getStringAttribute ("id") == "print_on") e->setAttribute ("value", 1.0);
            }
            auto s1 = rewrap (ws);
            inst->setStateInformation (s1.getData(), (int) s1.getSize());
        }
    }

    Head head;
    inst->setPlayHead (&head);
    Player player (*inst, sr, head);
    player.startThread();
    juce::DocumentWindow win ("TOXN", juce::Colours::black, 0, false);
    win.setUsingNativeTitleBar (false);
    auto* ed = inst->createEditorIfNeeded();
    if (width != ed->getWidth()) ed->setSize (width, width * ed->getHeight() / ed->getWidth());
    if (shotPath.isEmpty())
    {
        win.addToDesktop();
        win.setContentNonOwned (ed, true);
        win.setTopLeftPosition (0, 0);
        win.setVisible (true);
    }
    juce::MessageManager::getInstance()->runDispatchLoopUntil (seconds * 1000);
    if (shotPath.isNotEmpty())
    {
        ed->setVisible (true);
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        juce::File f (juce::File::getCurrentWorkingDirectory().getChildFile (shotPath));
        f.deleteFile();
        juce::FileOutputStream os (f);
        juce::PNGImageFormat().writeImageToStream (img, os);
    }
    std::printf ("READY\n"); std::fflush (stdout);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (1500);
    player.stopThread (2000);
    inst->setPlayHead (nullptr);
    win.clearContentComponent();
    delete ed;
    return 0;
}
