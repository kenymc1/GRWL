#pragma once
// TOXN - the whole sound engine: MIDI -> 808 voices (or the PRINT) -> GRIT -> FILTER -> TALK -> GROWL -> MOVE chop -> SQUASH -> master -> output.
// The mod matrix (MOVE, MOD ENV, VELOCITY) is worked out per sample alongside the voices.
#include <atomic>
#include <memory>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include "Modules.h"
#include "Wavetable.h"

namespace toxn
{
/** A printed sound: mono, recorded at the reference note, MIDI 36 (C1 in Ableton, C2 in some apps). */
struct PrintData
{
    std::vector<float> samples;
    double sampleRate = 44100.0;
    int layers = 0;                       // how many times it has been printed over itself
    static constexpr int refNote = 36;    // C1 in Ableton
};

/** Your own sound for the SAMPLE layer: mono, at the file's own sample rate. */
struct SampleData
{
    std::vector<float> samples;
    double sampleRate = 44100.0;
    juce::String name;            // the file's name, for the screen
    juce::String path;            // where it was loaded from (presets keep this)
};

/** One cycle of the 808's oscillator (with BODY), as the engine plays it once the pitch drop has settled. For the screen. */
void oscCycle (int wave, float shape, float body, float* out, int n);

class Engine
{
public:
    static constexpr int kMaxVoices = 8;

    void prepare (double sampleRate, int maxBlock);
    void reset();
    void process (juce::AudioBuffer<float>& buffer, const juce::MidiBuffer& midi, const EngineParams& p, const Transport& t);

    /** Swaps in a new print (message thread). The audio thread picks it up at the start of its next block. */
    void setPrint (std::shared_ptr<const PrintData> pd);
    std::shared_ptr<const PrintData> getPrint() const;

    /** Swaps in your SAMPLE (message thread). The audio thread picks it up at the start of its next block. */
    void setSample (std::shared_ptr<const SampleData> sd);
    std::shared_ptr<const SampleData> getSample() const;

    /** Swaps in your own WAVETABLE for the LAYER (message thread). The audio thread picks it up at the start of its next block. */
    void setUserWavetable (std::shared_ptr<const Wavetable> wt);
    std::shared_ptr<const Wavetable> getUserWavetable() const;

    /** Renders one note at MIDI 36 offline through the whole chain (up to SQUASH) and returns it. Message thread. */
    static std::shared_ptr<PrintData> renderPrint (const EngineParams& p, double sampleRate, double bpm,
                                                   std::shared_ptr<const PrintData> source,
                                                   std::shared_ptr<const SampleData> sample = nullptr,
                                                   std::shared_ptr<const Wavetable> userTable = nullptr);

    // ---- read by the screen
    static constexpr int scopeSize = 16384;
    std::array<std::atomic<float>, scopeSize> scopePost {}, scopePre {};
    std::atomic<int> scopePos { 0 };
    std::atomic<int> hitCount { 0 }, hitPos { 0 };   // a new note (not a slide) started at this scope position
    std::atomic<float> outPeakCh[2] {};
    std::atomic<float> moveValue { 0.0f }, movePhase { 0.0f }, move2Value { 0.0f }, move2Phase { 0.0f };
    std::atomic<float> layerLevel { 0.0f }, gritLevel { 0.0f }, filtLevel { 0.0f }, talkLevel { 0.0f }, squashGr[3] {};
    std::atomic<float> modEnvNow { 0.0f };      // the MOD ENV right now, 0..1
    std::atomic<float> velNow { 0.0f };         // velocity of the last hit, 0..1
    std::atomic<float> wheelNow { 0.0f };       // the mod wheel, 0..1
    std::atomic<float> shapeNow { 0.0f };       // the 808's SHAPE with its modulation, 0..1
    std::atomic<float> wtPosNow { 0.0f };       // the LAYER's WAVETABLE position (or its FM amount) with all modulation, 0..1
    std::atomic<float> wtWarpNow { 0.0f };
    std::atomic<float> growlNow { 0.0f };       // the GROWL fader with its modulation, 0..1
    std::atomic<float> cutoffNow { 1200.0f };   // the FILTER cutoff right now, Hz
    std::atomic<float> vowelNow { 0.25f };
    std::atomic<float> pitchNow { 0.0f };       // the 808's pitch right now, as a MIDI note number
    std::atomic<float> envNow { 0.0f };
    std::atomic<int> notesDown { 0 };
    std::atomic<float> bpm { 120.0f };
    std::atomic<bool> hostSync { false };
    std::atomic<float> printPlayhead { -1.0f };  // 0..1 through the print while it plays
    std::atomic<float> sampleLevel { 0.0f };     // the SAMPLE's peak since the screen last looked
    std::atomic<float> samplePlayhead { -1.0f }; // 0..1 through your sample, newest voice, -1 when silent
    std::atomic<bool> soundingNow { false };     // any 808 voice or sample still playing at the end of the last block

    double getSampleRate() const { return sr; }

private:
    struct Voice
    {
        bool active = false, released = false;
        int note = 36;
        float vel = 1.0f;
        float noteNow = 36.0f, noteTarget = 36.0f;   // glide
        float glideFrom = 36.0f, glideT = 1.0f;      // LINEAR and SWOOP glides: where the slide started, and how far along (0..1)
        double phase = 0.0, phase2 = 0.0, subPhase = 0.0, modPhase = 0.0;
        double t = 0.0;                              // seconds since the note started
        float env = 0.0f, attackFrom = 0.0f;
        int stage = 0;                               // 0 attack, 1 decay/hold, 2 release
        double printPos = 0.0;
        juce::uint32 age = 0;
        float clickNoise = 0.0f, clickSine = 0.0f;
        double clickPhase = 0.0;
        double moveStartQ = 0.0;
        double midC = 0.0, midM = 0.0;               // TEAROUT LAYER phases
        float midPrev = 0.0f, midPrev2 = 0.0f, midOut = 0.0f;
        // UNISON: up to 6 extra detuned copies of the 808 osc and the layer
        static constexpr int kMaxUni = 6;
        double uPh[kMaxUni] {}, uPh2[kMaxUni] {}, uMph[kMaxUni] {}, uMidC[kMaxUni] {}, uMidM[kMaxUni] {};
        float uMidPrev[kMaxUni] {};
        float uniMid = 0.0f, uniSide = 0.0f, noiseOut = 0.0f;   // this sample's extras, their stereo part, and the NOISE
        float bodyOut = 0.0f;                                     // BODY's harmonics this sample, for the clean body after SQUASH
    };

    void noteOn (int note, float vel, const EngineParams& p, double ppqNow);
    void noteOff (int note, const EngineParams& p);
    void startVoice (Voice& v, int note, float vel, bool legato, const EngineParams& p, double ppqNow);
    float renderVoice (Voice& v, const EngineParams& p, float bendSt, float modSt, float shape, float midIndex = 0.0f, float midFb = 0.0f);

    double sr = 44100.0;
    int maxBlock = 512;
    std::array<Voice, kMaxVoices> voices;
    std::vector<int> held;            // MONO: notes held, oldest first
    juce::uint32 ageCounter = 0;
    bool lastStartWasHit = false;
    float tlDecay = 0.999f, tlRelease = 0.99f, tlGlide = 0.0f;   // per-block envelope and glide coefficients
    float bend = 0.0f, bendSm = 0.0f;
    float wheel = 0.0f, wheelSm = 0.0f;   // MOD WHEEL (CC 1), 0..1
    float lastNotePlayed = -1.0f;         // GLIDE ALWAYS: where the next note slides from
    float glideStep = 1.0f;               // LINEAR and SWOOP glides: progress per sample
    FastRandom rng;
    FastRandom uniRng { 0x9e3779b9u }, noiseRng { 0x2545f491u }, move2Rng { 0x6a09e667u };
    float uniDetuneNow = 0.0f, uniSpreadNow = 0.0f, noiseNow = 0.0f;   // per block
    int uniCount = 1;
    bool thickOn = false;

    Splitter clean, cleanMid;         // the 808 and the TEAROUT LAYER, each split at CLEAN LOW END
    std::unique_ptr<juce::dsp::Oversampling<float>> os;
    std::array<GritStage, kNumStages> grit;
    std::array<Smoother, kNumStages> driveSm;
    bool gritWasOn = false;
    Talk talk;
    Smoother vowelSm, sizeSm, talkMixSm, combSm;
    bool talkWasOn = false;
    std::array<Svf, 2> bandSplit;     // GRIT BANDS crossovers (oversampled rate)
    float bandXlo = -1.0f, bandXhi = -1.0f;
    Svf filt;                         // FILTER
    Smoother cutSm;                   // FILTER cutoff, as log2 Hz
    bool filtWasOn = false;
    Talk growlTalk;                   // GROWL: its own mouth, opening U > O > A
    LR4 keepLp;                       // BODY: the low mids after GRIT, added back after FILTER, TALK and GROWL
    LR4 bodyLp;                       // BODY: the clean body that plays after SQUASH, kept below about 450 Hz
    std::vector<float> keepBuf, bodyBuf;

    Squash squash;
    Smoother moveSm, move2Sm;
    long long move2Cycle = -1; float move2Hold = 0.0f;   // MOVE 2 random: one new value per cycle
    HighPass4 uniSplit, sideSplit, sideSplit2;   // UNISON: the extras' lows go, so the low end stays the clean mono 808
    OnePoleHP noiseHp; OnePoleLP noiseLp; float noiseLpHz = -1.0f;
    double internalPpq = 0.0, lastNoteQ = 0.0;
    double menvT = 1.0e9;             // seconds since the last hit, for the MOD ENV
    float menvVel = 0.0f;             // velocity of the last hit
    Splitter monoSplit;
    DelayLine widthDelay;
    double widthLfo = 0.0;
    Smoother widthSm, outSm;
    OnePoleHP dcBlock;
    bool firstBlock = true;

    // SAMPLE voices: started by each hit, separate from the 808's voices so a one-shot can outlast its note
    struct SmpVoice
    {
        bool active = false, releasing = false, choking = false;
        int note = 36;
        double pos = 0.0, rate = 1.0, startPos = 0.0;
        float gain = 1.0f, fade = 1.0f;
        juce::uint32 age = 0;
    };
    static constexpr int kSmpVoices = 6;
    std::array<SmpVoice, kSmpVoices> smpVoices;
    juce::uint32 smpAge = 0;
    float smpHpHz = -1.0f;
    Svf smpHp;
    void startSample (int note, float vel, const EngineParams& p);
    void releaseSample (int note, bool all);
    float renderSample (const SampleData& s, const EngineParams& p, float bendRatio);
    mutable juce::SpinLock sampleLock;
    std::shared_ptr<const SampleData> pendingSample, sampleNow;
    mutable juce::SpinLock tableLock;
    std::shared_ptr<const Wavetable> pendingTable, userTableNow;
    const Wavetable* tableNow = nullptr;   // the LAYER's wavetable this block, or none
    std::vector<float> smpClean;

    // PRINT
    mutable juce::SpinLock printLock;
    std::shared_ptr<const PrintData> pendingPrint, printNow;

    // block buffers
    std::vector<float> dry, low, high, mv, upBuf, midDry, uniDry, sideDry, noiseDry;
    std::vector<float> modFilt, modGrit, modVowel, modComb, growlArr;

    // offline render tap
    std::vector<float>* capture = nullptr;
};
} // namespace toxn
