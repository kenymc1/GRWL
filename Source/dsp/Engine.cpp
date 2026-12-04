#include "Engine.h"

namespace toxn
{
namespace
{
constexpr int kChunk = 256;
inline float noteHz (float note) noexcept { return 440.0f * std::pow (2.0f, (note - 69.0f) / 12.0f); }
inline float decayCoeff (float ms, double sr) noexcept   // falls by 60 dB over ms
{
    return (float) std::exp (std::log (0.001) / std::max (1.0, 0.001 * (double) ms * sr));
}
inline float softClip (float x) noexcept
{
    const float a = std::abs (x);
    if (a < 0.7f) return x;
    return (x < 0.0f ? -1.0f : 1.0f) * (0.7f + 0.29f * std::tanh ((a - 0.7f) / 0.29f));
}
/** One sample of the 808 oscillator, advancing its phases. Shared by the main voice and the UNISON copies. */
inline float oscWave (int wave, double& ph, double& ph2, double& mph, double dt, float sh, float dropEnv) noexcept
{
    float osc = 0.0f;
    switch (wave)
    {
        case 1: // triangle
        {
            const float tri = 1.0f - 4.0f * std::abs ((float) ph - 0.5f);
            const float g = 1.0f + sh * 5.0f;
            osc = std::tanh (tri * g) / std::tanh (g);
            break;
        }
        case 2: // square with pulse width
        {
            const double pw = 0.5 - sh * 0.42;
            float y = ph < pw ? 1.0f : -1.0f;
            const double ddt = std::clamp (dt, 1.0e-6, 0.45);
            y += BlepSaw::blep (ph, ddt);
            double t2 = ph + (1.0 - pw); if (t2 >= 1.0) t2 -= 1.0;
            y -= BlepSaw::blep (t2, ddt);
            osc = y * 0.7f;
            break;
        }
        case 3: // saw, with a detuned second saw
        {
            const double ddt = std::clamp (dt, 1.0e-6, 0.45);
            const float s1 = (float) (2.0 * ph - 1.0) - BlepSaw::blep (ph, ddt);
            const double dt2 = ddt * std::pow (2.0, (0.04 + sh * 0.3) / 12.0);
            const float s2 = (float) (2.0 * ph2 - 1.0) - BlepSaw::blep (ph2, dt2);
            ph2 += dt2; if (ph2 >= 1.0) ph2 -= 1.0;
            osc = (s1 + sh * s2) / (1.0f + sh) * 0.75f;
            break;
        }
        case 4: // FM: the depth falls with the pitch drop
        {
            const float index = sh * 7.0f * (0.25f + 0.75f * dropEnv) + 0.3f;
            const float m = std::sin (kTwoPi * (float) mph);
            mph += dt; if (mph >= 1.0) mph -= 1.0;
            osc = std::sin (kTwoPi * (float) ph + index * m);
            break;
        }
        default: // sine
        {
            const float s = std::sin (kTwoPi * (float) ph);
            if (sh > 0.001f) { const float g = 1.0f + sh * 5.0f; osc = std::tanh (s * g) / std::tanh (g); }
            else osc = s;
            break;
        }
    }
    ph += dt; if (ph >= 1.0) ph -= 1.0;
    return osc;
}
/** BODY: warm harmonics locked to the oscillator's phase ph (0..1) at step dt: a tube-like 2nd, a 3rd and a soft 4th.
    Each harmonic fades out before it would fold over the top of the spectrum. */
inline float bodyHarmonics (double ph, double dt, float amt) noexcept
{
    if (amt <= 0.0f) return 0.0f;
    const float x = kTwoPi * (float) ph;
    auto fade = [dt] (double n) { const double f = n * dt; return f < 0.3 ? 1.0f : f > 0.45 ? 0.0f : (float) ((0.45 - f) / 0.15); };
    return amt * (-0.55f * std::cos (2.0f * x) * fade (2.0) - 0.24f * std::sin (3.0f * x) * fade (3.0) - 0.1f * std::cos (4.0f * x) * fade (4.0));
}
} // namespace

void oscCycle (int wave, float shape, float body, float* out, int n)
{
    double ph = 0.0, ph2 = 0.0, mph = 0.0;
    const double dt = 1.0 / std::max (2, n);
    for (int pass = 0; pass < 2; ++pass)   // once round to settle the FM and second-saw phases
        for (int i = 0; i < n; ++i)
        {
            const double ph0 = ph;
            const float y = oscWave (wave, ph, ph2, mph, dt, shape, 0.0f) + bodyHarmonics (ph0, dt, body);
            if (pass == 1) out[i] = y;
        }
}

void Engine::prepare (double sampleRate, int maxBlockSize)
{
    sr = sampleRate;
    maxBlock = std::max (32, maxBlockSize);
    clean.prepare (sr); cleanMid.prepare (sr); growlTalk.prepare (sr);
    os = std::make_unique<juce::dsp::Oversampling<float>> (1, 1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, false, false);
    os->initProcessing ((size_t) kChunk);
    for (auto& g : grit) g.prepare (sr * 2.0);
    for (auto& d : driveSm) d.prepare (sr * 2.0, 20.0f);
    talk.prepare (sr);
    vowelSm.prepare (sr, 25.0f); sizeSm.prepare (sr, 25.0f); talkMixSm.prepare (sr, 20.0f); combSm.prepare (sr, 20.0f);
    squash.prepare (sr);
    moveSm.prepare (sr, 1.5f); move2Sm.prepare (sr, 1.5f);
    uniSplit.prepare (sr); sideSplit.prepare (sr); sideSplit2.prepare (sr);
    noiseHp.setCutoff (sr, 100.0); noiseLpHz = -1.0f;
    cutSm.prepare (sr, 15.0f);
    monoSplit.prepare (sr);
    widthDelay.prepare ((int) (sr * 0.03));
    widthSm.prepare (sr, 30.0f); outSm.prepare (sr, 20.0f);
    dcBlock.setCutoff (sr, 8.0);
    dry.assign (kChunk, 0.0f); low.assign (kChunk, 0.0f); high.assign (kChunk, 0.0f); mv.assign (kChunk, 0.0f);
    keepLp.set (Biquad::Type::lowpass, sr, 320.0); bodyLp.set (Biquad::Type::lowpass, sr, 450.0);
    keepBuf.assign (kChunk, 0.0f); bodyBuf.assign (kChunk, 0.0f);
    upBuf.assign (kChunk, 0.0f);   // the 808's pitch per sample, for the comb and the filter's key follow
    for (auto* b : { &modFilt, &modGrit, &modVowel, &modComb, &growlArr, &midDry, &uniDry, &sideDry, &noiseDry, &smpClean }) b->assign (kChunk, 0.0f);
    smpHpHz = -1.0f;
    factoryWavetables();   // built once, here, never on the audio thread
    reset();
}

void Engine::reset()
{
    for (auto& v : voices) v = Voice();
    held.clear();
    bend = bendSm = 0.0f;
    wheel = wheelSm = 0.0f;
    lastNotePlayed = -1.0f;
    clean.reset(); cleanMid.reset(); growlTalk.reset();
    if (os) os->reset();
    for (auto& g : grit) g.reset();
    talk.reset(); squash.reset();
    for (auto& b : bandSplit) b.reset();
    bandXlo = bandXhi = -1.0f;
    filt.reset(); keepLp.reset(); bodyLp.reset();
    filtWasOn = false;
    menvT = 1.0e9; menvVel = 0.0f;
    monoSplit.reset(); widthDelay.reset(); dcBlock.reset();
    uniSplit.reset(); sideSplit.reset(); sideSplit2.reset(); noiseHp.reset(); noiseLp.reset();
    move2Cycle = -1; move2Hold = 0.0f;
    for (auto& sv : smpVoices) sv = SmpVoice();
    smpHp.reset();
    internalPpq = 0.0;
    firstBlock = true;
    gritWasOn = talkWasOn = false;
    notesDown = 0;
}

void Engine::setPrint (std::shared_ptr<const PrintData> pd)
{
    const juce::SpinLock::ScopedLockType l (printLock);
    pendingPrint = std::move (pd);
}

std::shared_ptr<const PrintData> Engine::getPrint() const
{
    const juce::SpinLock::ScopedLockType l (printLock);
    return pendingPrint;
}

void Engine::setSample (std::shared_ptr<const SampleData> sd)
{
    const juce::SpinLock::ScopedLockType l (sampleLock);
    pendingSample = std::move (sd);
}

std::shared_ptr<const SampleData> Engine::getSample() const
{
    const juce::SpinLock::ScopedLockType l (sampleLock);
    return pendingSample;
}

void Engine::setUserWavetable (std::shared_ptr<const Wavetable> wt)
{
    const juce::SpinLock::ScopedLockType l (tableLock);
    pendingTable = std::move (wt);
}

std::shared_ptr<const Wavetable> Engine::getUserWavetable() const
{
    const juce::SpinLock::ScopedLockType l (tableLock);
    return pendingTable;
}

//============================================================================== SAMPLE
void Engine::startSample (int note, float vel, const EngineParams& p)
{
    if (sampleNow == nullptr || sampleNow->samples.size() < 64) return;
    // MONO: a new hit chokes the last one. POLY: the same key pressed again chokes its own last hit.
    for (auto& sv : smpVoices)
        if (sv.active && ! sv.choking && (! p.poly || sv.note == note)) sv.choking = true;
    SmpVoice* pick = nullptr;
    for (auto& sv : smpVoices) if (! sv.active) { pick = &sv; break; }
    if (pick == nullptr)
    {
        pick = &smpVoices[0];
        for (auto& sv : smpVoices) if (sv.age < pick->age) pick = &sv;
    }
    auto& sv = *pick;
    const float semis = (p.smpFollow ? (float) (note - p.smpRoot) + p.tuneSt : 0.0f) + p.smpTune;
    sv = SmpVoice();
    sv.active = true;
    sv.note = note;
    sv.rate = sampleNow->sampleRate / sr * std::pow (2.0, (double) semis / 12.0);
    sv.startPos = sv.pos = std::floor (clamp01 (p.smpStart) * (double) (sampleNow->samples.size() - 1));
    sv.gain = dbToGain (p.smpLevelDb) * (0.45f + 0.55f * vel);
    sv.age = ++smpAge;
}

void Engine::releaseSample (int note, bool all)
{
    for (auto& sv : smpVoices)
        if (sv.active && (all || sv.note == note)) sv.releasing = true;
}

float Engine::renderSample (const SampleData& s, const EngineParams& p, float bendRatio)
{
    const auto& d = s.samples;
    const double len = (double) d.size();
    const float chokeStep = 1.0f / (float) std::max (1.0, sr * 0.005);   // 5 ms
    const double edge = sr * 0.002;                                      // 2 ms in and out, so cuts never click
    float out = 0.0f;
    for (auto& sv : smpVoices)
    {
        if (! sv.active) continue;
        if (sv.pos >= len - 2.0) { sv.active = false; continue; }
        const int i = (int) sv.pos;
        const float f = (float) (sv.pos - (double) i);
        // 4-point cubic, so pitched-down samples stay smooth
        const float y0 = d[(size_t) std::max (0, i - 1)], y1 = d[(size_t) i], y2 = d[(size_t) (i + 1)], y3 = d[(size_t) std::min ((int) len - 1, i + 2)];
        const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        float y = ((c3 * f + c2) * f + c1) * f + y1;
        const double played = (sv.pos - sv.startPos) / std::max (1.0e-6, sv.rate);
        const double left = (len - 2.0 - sv.pos) / std::max (1.0e-6, sv.rate);
        y *= (float) std::min ({ 1.0, sv.startPos > 0.0 ? played / edge : 1.0, left / edge });   // a file's own attack is kept whole
        if (sv.choking) { sv.fade -= chokeStep; if (sv.fade <= 0.0f) { sv.active = false; continue; } }
        else if (sv.releasing && p.smpHold) { sv.fade *= tlRelease; if (sv.fade < 1.0e-4f) { sv.active = false; continue; } }
        out += y * sv.gain * sv.fade;
        sv.pos += sv.rate * (double) bendRatio;
    }
    if (p.smpLowCut > 0.5f)
    {
        if (std::abs (p.smpLowCut - smpHpHz) > 0.01f) { smpHpHz = p.smpLowCut; smpHp.set (sr, smpHpHz, 0.7071); }
        out = smpHp.process (out, 0).hp;
    }
    return out;
}

//==============================================================================
void Engine::startVoice (Voice& v, int note, float vel, bool legato, const EngineParams& p, double ppqNow)
{
    const bool wasSounding = v.active;
    v.active = true;
    v.released = false;
    v.note = note;
    v.noteTarget = (float) note;
    v.glideFrom = v.noteNow; v.glideT = 0.0f;
    const float slideFrom = lastNotePlayed;
    lastNotePlayed = (float) note;
    if (legato)
    {
        if (p.glideMs < 0.5f) v.noteNow = (float) note;
        return;   // a slide: no new hit, no new pitch drop
    }
    v.vel = vel;
    v.noteNow = (float) note;
    if (p.glideAlways && p.glideMs >= 0.5f && slideFrom >= 0.0f)   // GLIDE ALWAYS: a new hit, sliding in from the last note
    {
        v.noteNow = slideFrom;
        v.glideFrom = slideFrom; v.glideT = 0.0f;
    }
    v.t = 0.0;
    v.stage = 0;
    v.attackFrom = wasSounding ? v.env : 0.0f;
    if (! wasSounding || v.env < 0.05f)
    {
        v.phase = v.phase2 = v.subPhase = v.modPhase = 0.0; v.env = 0.0f; v.attackFrom = 0.0f;
        for (int k = 0; k < Voice::kMaxUni; ++k)   // UNISON copies start at scattered phases, so they never flam
        {
            v.uPh[k] = v.uMidC[k] = 0.5 + 0.5 * uniRng.nextBipolar();
            v.uPh2[k] = v.uMph[k] = v.uMidM[k] = 0.5 + 0.5 * uniRng.nextBipolar();
            v.uMidPrev[k] = 0.0f;
        }
    }
    v.printPos = 0.0;
    v.clickPhase = 0.0;
    v.age = ++ageCounter;
    v.moveStartQ = ppqNow;
}

void Engine::noteOn (int note, float vel, const EngineParams& p, double ppqNow)
{
    if (! p.poly)
    {
        auto& v = voices[0];
        const bool legato = ! held.empty() && v.active && ! v.released;
        held.erase (std::remove (held.begin(), held.end(), note), held.end());
        held.push_back (note);
        if (! legato) lastNoteQ = ppqNow;
        lastStartWasHit = ! legato;
        startVoice (v, note, vel, legato, p, ppqNow);
        for (int i = 1; i < kMaxVoices; ++i) if (voices[(size_t) i].active) { voices[(size_t) i].stage = 2; voices[(size_t) i].released = true; }
        return;
    }
    lastNoteQ = ppqNow;
    lastStartWasHit = true;
    Voice* pick = nullptr;
    for (auto& v : voices) if (v.active && v.note == note) { pick = &v; break; }
    if (pick == nullptr) for (auto& v : voices) if (! v.active) { pick = &v; break; }
    if (pick == nullptr)
    {
        pick = &voices[0];
        for (auto& v : voices) if (v.age < pick->age) pick = &v;
    }
    startVoice (*pick, note, vel, false, p, ppqNow);
}

void Engine::noteOff (int note, const EngineParams& p)
{
    if (! p.poly)
    {
        held.erase (std::remove (held.begin(), held.end(), note), held.end());
        auto& v = voices[0];
        if (v.active && ! v.released && v.note == note)
        {
            if (! held.empty())
            {
                v.note = held.back(); v.noteTarget = (float) v.note; lastNotePlayed = v.noteTarget;
                v.glideFrom = v.noteNow; v.glideT = 0.0f;
                if (p.glideMs < 0.5f) v.noteNow = v.noteTarget;
            }
            else { v.stage = 2; v.released = true; }
        }
        return;
    }
    for (auto& v : voices)
        if (v.active && ! v.released && v.note == note) { v.stage = 2; v.released = true; }
}

float Engine::renderVoice (Voice& v, const EngineParams& p, float bendSt, float moveSt, float sh, float midIndex, float midFb)
{
    if (std::abs (v.noteNow - v.noteTarget) > 0.0f)
    {
        if (p.glideCurve == 0)   // SMOOTH: rushes away, eases in
        {
            v.noteNow = v.noteTarget + tlGlide * (v.noteNow - v.noteTarget);
            if (std::abs (v.noteNow - v.noteTarget) < 0.001f) v.noteNow = v.noteTarget;
        }
        else                     // LINEAR, or SWOOP: hangs on the old note, then dives
        {
            v.glideT = std::min (1.0f, v.glideT + glideStep);
            const float g = p.glideCurve == 2 ? v.glideT * v.glideT * v.glideT : v.glideT;
            v.noteNow = v.glideT >= 1.0f ? v.noteTarget : v.glideFrom + (v.noteTarget - v.glideFrom) * g;
        }
    }
    const PrintData* pd = (p.printOn && printNow != nullptr && printNow->samples.size() > 64) ? printNow.get() : nullptr;
    const float tau = std::max (0.0005f, p.dropMs * 0.001f / 3.0f);
    const float dropEnv = std::exp (-(float) v.t / tau);
    const float semis = v.noteNow + p.tuneSt + bendSt + moveSt + (pd != nullptr ? 0.0f : p.dropSt * dropEnv);
    const float hz = noteHz (semis);

    // amp envelope
    switch (v.stage)
    {
        case 0:
        {
            const float atk = std::max (0.0002f, p.attackMs * 0.001f);
            const float k = std::min (1.0f, (float) v.t / atk);
            v.env = v.attackFrom + (1.0f - v.attackFrom) * k;
            if (k >= 1.0f) v.stage = 1;
            break;
        }
        case 1:
            if (! p.holdNote && pd == nullptr) v.env *= tlDecay;
            break;
        default:
            v.env *= tlRelease;
            break;
    }
    if (v.env < 1.0e-4f && v.stage != 0) { v.active = false; v.env = 0.0f; return 0.0f; }

    float out = 0.0f;
    const double dt = hz / sr;
    if (pd != nullptr)
    {
        const auto& s = pd->samples;
        const double len = (double) s.size();
        const double xf = std::min (len * 0.25, pd->sampleRate * 0.02);
        auto read = [&] (double pos)
        {
            const int i = (int) pos;
            const float f = (float) (pos - i);
            const float a = s[(size_t) std::clamp (i, 0, (int) len - 1)], b = s[(size_t) std::clamp (i + 1, 0, (int) len - 1)];
            return a + (b - a) * f;
        };
        if (v.printPos >= len - 1.0 && ! p.printLoop) { v.active = false; v.env = 0.0f; return 0.0f; }
        if (p.printLoop && v.printPos >= len - xf)
        {
            const float w = (float) ((v.printPos - (len - xf)) / xf);
            out = read (v.printPos) * (1.0f - w) + read (v.printPos - (len - xf)) * w;
        }
        else out = read (v.printPos);
        v.printPos += (double) (hz / noteHz ((float) PrintData::refNote)) * pd->sampleRate / sr;
        if (p.printLoop && v.printPos >= len) v.printPos -= (len - xf);
        out *= v.env;
    }
    else
    {
        const double ph0 = v.phase;
        float osc = oscWave (p.wave, v.phase, v.phase2, v.modPhase, dt, sh, dropEnv);
        v.bodyOut = bodyHarmonics (ph0, dt, p.body);
        osc += v.bodyOut;

        float sub = 0.0f;
        if (p.sub > 0.001f)
        {
            sub = std::sin (kTwoPi * (float) v.subPhase) * p.sub * 0.8f;
            v.subPhase += p.subDown ? dt * 0.5 : dt; if (v.subPhase >= 1.0) v.subPhase -= 1.0;
        }

        float click = 0.0f;
        if (p.click > 0.001f && v.t < 0.03)
        {
            const float tt = (float) v.t;
            click = (rng.nextBipolar() * std::exp (-tt / 0.0006f) * 0.6f
                     + std::sin (kTwoPi * (float) v.clickPhase) * std::exp (-tt / 0.0035f)) * p.click * 0.7f;
            v.clickPhase += 1200.0 / sr;
        }
        out = (osc * 0.8f + sub) * v.env + click * std::min (1.0f, v.env * 4.0f + 0.2f);

        // TEAROUT LAYER: two-operator FM with feedback on the modulator (smooth growl to buzzing saw to tear)
        v.midOut = 0.0f;
        if (p.midOn && p.midLevel > 0.001f && tableNow != nullptr)   // WAVETABLE: midIndex is the position, midFb the warp
        {
            static const double ratios[] = { 1.0, 2.0, 1.5, 0.5 };
            const double r = ratios[std::clamp (p.midRatio, 0, 3)];
            const float c = tableNow->read (v.midC, midIndex, dt * r, midFb);
            v.midC += dt * r; if (v.midC >= 1.0) v.midC -= 1.0;
            v.midOut = c * p.midLevel * v.env * (0.45f + 0.55f * v.vel);
        }
        else if (p.midOn && p.midLevel > 0.001f)
        {
            static const double ratios[] = { 1.0, 2.0, 1.5, 0.5 };
            const double r = ratios[std::clamp (p.midRatio, 0, 3)];
            const float fbAmt = midFb * 1.1f;
            const float m = std::sin (kTwoPi * (float) v.midM + fbAmt * 0.5f * (v.midPrev + v.midPrev2));
            v.midPrev2 = v.midPrev; v.midPrev = m;
            const float c = std::sin (kTwoPi * (float) v.midC + midIndex * m);
            v.midM += dt * r; if (v.midM >= 1.0) v.midM -= 1.0;
            v.midC += dt; if (v.midC >= 1.0) v.midC -= 1.0;
            v.midOut = c * p.midLevel * v.env * (0.45f + 0.55f * v.vel);
        }

        // UNISON and NOISE (on the LAYER's power): extra detuned copies of the osc and the layer, spread left and right
        v.uniMid = v.uniSide = v.noiseOut = 0.0f;
        if (thickOn)
        {
            const float velK = 0.45f + 0.55f * v.vel;
            if (uniCount > 1)
            {
                const int nx = uniCount - 1, half = (nx + 1) / 2;
                const float w = 0.75f / std::sqrt ((float) nx);
                const bool layerToo = p.midLevel > 0.001f;
                static const double ratios[] = { 1.0, 2.0, 1.5, 0.5 };
                const double r = ratios[std::clamp (p.midRatio, 0, 3)];
                float sum = 0.0f, side = 0.0f;
                for (int k = 0; k < nx; ++k)
                {
                    const int kk = k + 1;
                    const float sign = (kk & 1) ? 1.0f : -1.0f;
                    const float off = sign * (float) ((kk + 1) / 2) / (float) half;
                    const double dtk = dt * std::exp2 ((double) (off * uniDetuneNow) * 0.6 / 12.0);   // up to +/-60 cents
                    const double uph0 = v.uPh[k];
                    float o = (oscWave (p.wave, v.uPh[k], v.uPh2[k], v.uMph[k], dtk, sh, dropEnv) + bodyHarmonics (uph0, dtk, p.body)) * 0.8f;
                    if (layerToo && tableNow != nullptr)
                    {
                        o += tableNow->read (v.uMidC[k], midIndex, dtk * r, midFb) * p.midLevel;
                        v.uMidC[k] += dtk * r; if (v.uMidC[k] >= 1.0) v.uMidC[k] -= 1.0;
                    }
                    else if (layerToo)
                    {
                        const float m = std::sin (kTwoPi * (float) v.uMidM[k] + midFb * 1.1f * v.uMidPrev[k]);
                        v.uMidPrev[k] = m;
                        o += std::sin (kTwoPi * (float) v.uMidC[k] + midIndex * m) * p.midLevel;
                        v.uMidM[k] += dtk * r; if (v.uMidM[k] >= 1.0) v.uMidM[k] -= 1.0;
                        v.uMidC[k] += dtk; if (v.uMidC[k] >= 1.0) v.uMidC[k] -= 1.0;
                    }
                    sum += o; side += sign * o;
                }
                v.uniMid = sum * w * v.env * velK;
                v.uniSide = side * w * v.env * velK;
            }
            if (noiseNow > 0.0005f) v.noiseOut = noiseRng.nextBipolar() * v.env * velK;
        }
    }
    v.t += 1.0 / sr;
    return out * (0.45f + 0.55f * v.vel);
}

//==============================================================================
void Engine::process (juce::AudioBuffer<float>& buffer, const juce::MidiBuffer& midi, const EngineParams& p, const Transport& t)
{
    const int n = buffer.getNumSamples();
    const int numCh = std::min (2, buffer.getNumChannels());
    if (numCh == 0 || n == 0) return;
    float* L = buffer.getWritePointer (0);
    float* R = numCh > 1 ? buffer.getWritePointer (1) : nullptr;

    {   // a new print waiting?
        const juce::SpinLock::ScopedTryLockType l (printLock);
        if (l.isLocked() && pendingPrint != printNow) printNow = pendingPrint;
    }
    {   // your own wavetable waiting?
        const juce::SpinLock::ScopedTryLockType l (tableLock);
        if (l.isLocked() && pendingTable != userTableNow) userTableNow = pendingTable;
    }
    tableNow = nullptr;
    if (p.midType == 1)
    {
        const auto& fac = factoryWavetables();
        tableNow = p.wtTable >= kUserTable && userTableNow != nullptr ? userTableNow.get()
                                                                      : fac[(size_t) std::clamp (p.wtTable, 0, kNumFactoryTables - 1)].get();
    }
    {   // a new sample waiting? (the old one stops at once, so no voice reads freed memory)
        const juce::SpinLock::ScopedTryLockType l (sampleLock);
        if (l.isLocked() && pendingSample != sampleNow)
        {
            sampleNow = pendingSample;
            for (auto& sv : smpVoices) sv.active = false;
        }
    }

    // ---- tempo and song position
    const double tempo = std::clamp (t.bpm > 1.0 ? t.bpm : 120.0, 30.0, 300.0);
    const double qPerSample = tempo / (60.0 * sr);
    const bool synced = t.hasHost && t.playing;
    const double ppq0 = synced ? t.ppq : internalPpq;
    internalPpq = ppq0 + n * qPerSample;
    bpm = (float) tempo; hostSync = synced;

    // ---- block settings
    const float m2 = clampf (p.mangle * 2.0f, 0.0f, 2.0f);       // 1 = as set
    const float modScale = p.moveOn ? m2 : 0.0f;
    const float mixScale = std::min (1.0f, m2);
    tlDecay = decayCoeff (p.decayMs, sr);
    tlRelease = decayCoeff (p.releaseMs, sr);
    tlGlide = timeToCoeff (std::max (0.5f, p.glideMs / 3.0f), sr);
    glideStep = 1.0f / (float) std::max (1.0, (double) p.glideMs * 0.001 * sr);
    for (int k = 0; k < kNumStages; ++k) driveSm[(size_t) k].setTarget (p.gritDrive[(size_t) k] * m2);
    vowelSm.setTarget (p.vowel); sizeSm.setTarget (p.sizeSt); talkMixSm.setTarget (p.talkMix * mixScale);
    widthSm.setTarget (p.width); outSm.setTarget (dbToGain (p.outDb));
    if (firstBlock)
    {
        for (int k = 0; k < kNumStages; ++k) driveSm[(size_t) k].reset (p.gritDrive[(size_t) k] * m2);
        vowelSm.reset (p.vowel); sizeSm.reset (p.sizeSt); talkMixSm.reset (p.talkMix * mixScale);
        widthSm.reset (p.width); outSm.reset (dbToGain (p.outDb));
        firstBlock = false;
    }
    const bool gritActive = p.gritOn && m2 > 0.0f;
    const bool talkActive = p.talkOn && m2 > 0.0f;
    const bool useLayer = p.midOn && p.midLevel > 0.001f && m2 > 0.0f && ! (p.printOn && printNow != nullptr);
    const bool useClean = (gritActive || talkActive || (p.filtOn && m2 > 0.0f) || p.growl > 0.0005f || useLayer) && p.cleanHz > 0.5f;
    if (useClean) { clean.setFreq (p.cleanHz); cleanMid.setFreq (p.cleanHz); }
    if (gritActive && ! gritWasOn) { os->reset(); for (auto& g : grit) g.reset(); clean.reset(); }
    if (talkActive && ! talkWasOn) { talk.reset(); clean.reset(); }
    gritWasOn = gritActive; talkWasOn = talkActive;
    const double rateQ = moveRateQuarters (p.moveRate);
    const double rateQ2 = moveRateQuarters (p.move2Rate);

    // UNISON and NOISE live on the LAYER's power, and are off while the PRINT plays
    thickOn = p.midOn && m2 > 0.0f && ! (p.printOn && printNow != nullptr);
    uniCount = thickOn ? std::clamp (p.uniVoices, 1, Voice::kMaxUni + 1) : 1;
    uniDetuneNow = p.uniDetune; uniSpreadNow = p.uniSpread;
    noiseNow = thickOn ? p.noiseLevel : 0.0f;
    const bool useUni = uniCount > 1, useNoise = noiseNow > 0.0005f;
    if (useUni)
    {
        uniSplit.setFreq (std::max (80.0f, std::max (p.cleanHz, p.monoBelow)));
        sideSplit.setFreq (std::max (120.0f, p.monoBelow)); sideSplit2.setFreq (std::max (120.0f, p.monoBelow));
    }
    float noiseComp = 1.0f;
    if (useNoise)
    {
        const float hz = std::min ((float) (sr * 0.45), 200.0f * std::exp2 (clamp01 (p.noiseColor) * 6.5f));
        if (std::abs (hz - noiseLpHz) > 0.5f) { noiseLpHz = hz; noiseLp.setCutoff (sr, hz); }
        noiseComp = clampf (std::sqrt (4000.0f / hz), 0.45f, 4.0f);   // dark noise loses level in the filter, bright hiss sounds louder
    }
    const float sideDrive = 1.0f + 3.0f * std::min (1.0f, m2 * 0.5f) * (gritActive ? 1.0f : 0.3f);
    const float sqAmt = p.squashOn ? clampf (p.squashAmt * std::min (m2, 1.6f), 0.0f, 1.0f) : 0.0f;
    const float bandGain[3] = { dbToGain (p.bandDb[0]), dbToGain (p.bandDb[1]), dbToGain (p.bandDb[2]) };
    squash.setTime (p.squashTime);
    monoSplit.setFreq (std::max (20.0f, p.monoBelow));
    const float talkReso = clampf (p.reso + std::max (0.0f, m2 - 1.0f) * 0.35f, 0.0f, 1.0f);

    // mod matrix: is anything routed to a destination?
    // the WHEEL row counts only while the wheel is up, so a preset with the wheel down sounds just as it did
    const bool wheelLive = wheel > 1.0e-4f || wheelSm > 1.0e-4f;
    bool wheelRoutes = false;
    for (int d = 0; d < kDestChop; ++d) wheelRoutes = wheelRoutes || std::abs (p.mod[kSrcWheel][(size_t) d]) > 1.0e-4f;
    wheelRoutes = wheelRoutes && wheelLive;
    auto routed = [&] (int d)
    {
        if (wheelRoutes && std::abs (p.mod[kSrcWheel][(size_t) d]) > 1.0e-4f) return true;
        if (modScale <= 0.0f) return false;
        for (int s = 0; s < kSrcWheel; ++s) if (std::abs (p.mod[(size_t) s][(size_t) d]) > 1.0e-4f) return true;
        return false;
    };
    const bool filtActive = p.filtOn && m2 > 0.0f;
    const bool growlActive = p.growl > 0.0005f || routed (kDestGrowl);
    const bool anyMod = modScale > 0.0f;
    // BODY keeps the low mids through the parts of the chain that would scoop them out
    const bool useKeep = p.body > 0.001f && (filtActive || talkActive || growlActive);
    const float keepAmt = std::min (1.0f, p.body * 1.25f);
    if (! useKeep) keepLp.reset();
    // with the chain on, BODY also plays clean after SQUASH (with it off, the 808 itself already carries it out clean)
    const bool useBodyClean = p.body > 0.001f && (gritActive || talkActive || (p.filtOn && m2 > 0.0f) || p.growl > 0.0005f || useLayer) && ! (p.printOn && printNow != nullptr);
    constexpr float bodyCleanGain = 1.5f;
    if (! useBodyClean) bodyLp.reset();
    if (filtActive && ! filtWasOn) { filt.reset(); cutSm.reset (std::log2 (p.filtHz)); }
    filtWasOn = filtActive;
    cutSm.setTarget (std::log2 (std::max (20.0f, p.filtHz)));
    const float filtQ = 0.5f + p.filtReso * p.filtReso * 11.5f;
    const float filtD = p.filtDrive * std::min (m2, 1.5f);
    const float filtG = 1.0f + 7.0f * filtD;
    const float envAtk = std::max (0.0f, p.envAttackMs) * 0.001f;
    const float envDec = std::max (0.01f, p.envDecayMs * 0.001f);
    if (p.gritMode == 2)
    {
        const float xlo = std::clamp (p.gritXlo, 40.0f, 4000.0f), xhi = std::clamp (std::max (p.gritXhi, xlo * 1.5f), 100.0f, 16000.0f);
        if (std::abs (xlo - bandXlo) > 0.01f) { bandXlo = xlo; bandSplit[0].set (sr * 2.0, xlo, 0.7071); }
        if (std::abs (xhi - bandXhi) > 0.01f) { bandXhi = xhi; bandSplit[1].set (sr * 2.0, xhi, 0.7071); }
    }

    // SAMPLE: rests while PLAY PRINT is on, like the LAYER (a print already has it in)
    const bool useSample = p.smpOn && sampleNow != nullptr && sampleNow->samples.size() >= 64 && ! (p.printOn && printNow != nullptr);
    const bool sampleInChain = p.smpRoute == 1;
    float smpAcc = 0.0f;

    auto midiIt = midi.cbegin();
    const auto midiEnd = midi.cend();
    float pkL = 0.0f, pkR = 0.0f, layerAcc = 0.0f, gritAcc = 0.0f, filtAcc = 0.0f, talkAcc = 0.0f;
    float lastEnv = 0.0f, lastGrowl = p.growl, lastCut = p.filtHz;
    float lastPitch = pitchNow.load (std::memory_order_relaxed);
    float* pitchArr = upBuf.data();

    for (int start = 0; start < n; start += kChunk)
    {
        const int len = std::min (kChunk, n - start);

        // ---- voices and MOVE
        for (int i = 0; i < len; ++i)
        {
            const int idx = start + i;
            const double q = ppq0 + idx * qPerSample;
            for (; midiIt != midiEnd && (*midiIt).samplePosition <= idx; ++midiIt)
            {
                const auto msg = (*midiIt).getMessage();
                if (msg.isNoteOn())
                {
                    noteOn (msg.getNoteNumber(), msg.getFloatVelocity(), p, q);
                    if (lastStartWasHit) { menvT = 0.0; menvVel = msg.getFloatVelocity(); }
                    if (lastStartWasHit && useSample) startSample (msg.getNoteNumber(), msg.getFloatVelocity(), p);
                    if (lastStartWasHit && capture == nullptr)
                    {
                        hitPos = (scopePos.load (std::memory_order_relaxed) + i) & (scopeSize - 1);
                        ++hitCount;
                    }
                }
                else if (msg.isNoteOff())
                {
                    noteOff (msg.getNoteNumber(), p);
                    // HOLD: in MONO the sample lets go when the last held key does, in POLY with its own key
                    if (p.poly) releaseSample (msg.getNoteNumber(), false);
                    else if (held.empty()) releaseSample (0, true);
                }
                else if (msg.isPitchWheel()) bend = (float) (msg.getPitchWheelValue() - 8192) / 8192.0f;
                else if (msg.isController() && msg.getControllerNumber() == 1) wheel = (float) msg.getControllerValue() / 127.0f;
                else if (msg.isAllNotesOff() || msg.isAllSoundOff())
                {
                    held.clear();
                    for (auto& v : voices) if (v.active) { v.stage = 2; v.released = true; }
                    for (auto& sv : smpVoices) if (sv.active) sv.choking = true;
                }
            }
            const double ph = wrap01 ((p.moveEachNote ? q - lastNoteQ : q) / rateQ);
            moveSm.setTarget (moveCurve (p.points, p.moveShape, ph));
            const float m = moveSm.next();
            mv[(size_t) i] = m;
            if (i == 0 && start == 0) { movePhase = (float) ph; moveValue = m; }

            // MOVE 2: a second synced wobble with a fixed wave, its own rate
            const double q2 = (p.moveEachNote ? q - lastNoteQ : q) / rateQ2;
            const double ph2 = wrap01 (q2);
            float w2 = 0.0f;
            switch (p.move2Wave)
            {
                case 1:  w2 = (float) (ph2 < 0.5 ? 2.0 * ph2 : 2.0 - 2.0 * ph2); break;   // triangle
                case 2:  w2 = (float) (1.0 - ph2); break;                                 // saw down
                case 3:  w2 = (float) ph2; break;                                         // saw up
                case 4:  w2 = ph2 < 0.5 ? 1.0f : 0.0f; break;                             // square
                case 5:                                                                     // random, held for each step
                {
                    const auto cyc = (long long) std::floor (q2);
                    if (cyc != move2Cycle) { move2Cycle = cyc; move2Hold = 0.5f + 0.5f * move2Rng.nextBipolar(); }
                    w2 = move2Hold;
                    break;
                }
                default: w2 = 0.5f - 0.5f * std::cos (kTwoPi * (float) ph2); break;        // sine
            }
            move2Sm.setTarget (w2);
            w2 = move2Sm.next();
            if (i == 0 && start == 0) { move2Phase = (float) ph2; move2Value = w2; }
            bendSm += (bend - bendSm) * 0.002f;
            wheelSm += (wheel - wheelSm) * 0.002f;

            // ---- mod matrix: MOVE, MOD ENV and VELOCITY, scaled by MANGLE, all on MOVE's power
            const float envV = menvT < (double) envAtk ? (float) (menvT / envAtk)
                                                      : std::exp (-4.6f * (float) (menvT - envAtk) / envDec);
            menvT += 1.0 / sr;
            lastEnv = envV;
            float md[kModDests] {};
            if (anyMod)
            {
                const float envDepth = std::abs (p.wheelEnv) > 1.0e-6f ? std::max (0.0f, 1.0f + p.wheelEnv * wheelSm) : 1.0f;   // WHEEL > ENV
                const float src[kSrcWheel] = { m * modScale, envV * modScale * envDepth, menvVel * modScale, w2 * modScale };
                for (int s = 0; s < kSrcWheel; ++s)
                    if (std::abs (src[s]) > 0.0f)
                        for (int d = 0; d < kDestChop; ++d) md[d] += p.mod[(size_t) s][(size_t) d] * src[s];
            }
            if (wheelRoutes)   // MOD WHEEL: at its own depths, MOVE on or off
                for (int d = 0; d < kDestChop; ++d) md[d] += p.mod[kSrcWheel][(size_t) d] * wheelSm;
            const float growl = clamp01 (p.growl + md[kDestGrowl]);
            growlArr[(size_t) i] = growl;
            modFilt[(size_t) i] = md[kDestFilter]; modGrit[(size_t) i] = md[kDestGrit];
            modVowel[(size_t) i] = md[kDestVowel]; modComb[(size_t) i] = md[kDestComb];
            const float moveSt = md[kDestPitch];
            const float shapeNow = clamp01 (p.shape + md[kDestShape]);
            if (i == 0 && start == 0) this->shapeNow = shapeNow;

            // TEAROUT LAYER: FM index and feedback, opened by SHAPE in the matrix and by GROWL
            // WAVETABLE: SHAPE in the matrix and GROWL sweep the position, GROWL pushes the warp
            const float midIdx = tableNow != nullptr ? clamp01 (p.wtPos + md[kDestShape] + 0.55f * growl)
                                                     : 9.0f * clamp01 (p.midFm + md[kDestShape] + 0.55f * growl);
            const float midFbNow = tableNow != nullptr ? clamp01 (p.wtWarp + 0.3f * growl) : clamp01 (p.midFb + 0.35f * growl);
            if (i == 0 && start == 0) { wtPosNow = tableNow != nullptr ? midIdx : midIdx / 9.0f; wtWarpNow = midFbNow; }
            float sum = 0.0f, midSum = 0.0f, uniSum = 0.0f, sideSum = 0.0f, noiseSum = 0.0f, bodySum = 0.0f;
            const Voice* newest = nullptr;
            for (auto& v : voices)
                if (v.active)
                {
                    sum += renderVoice (v, p, bendSm * (float) p.bendRange, moveSt, shapeNow, midIdx, midFbNow);
                    midSum += v.midOut;
                    bodySum += v.bodyOut * v.env * (0.45f + 0.55f * v.vel);
                    uniSum += v.uniMid; sideSum += v.uniSide; noiseSum += v.noiseOut;
                    if (v.active && (newest == nullptr || v.age > newest->age)) newest = &v;
                }
            if (newest != nullptr) lastPitch = newest->noteNow + p.tuneSt + bendSm * (float) p.bendRange + moveSt
                                              + (p.printOn ? 0.0f : p.dropSt * std::exp (-(float) newest->t / std::max (0.0005f, p.dropMs * 0.001f / 3.0f)));
            pitchArr[i] = lastPitch;
            float smp = 0.0f;
            if (useSample)
            {
                smp = renderSample (*sampleNow, p, std::exp2 (bendSm * (float) p.bendRange / 12.0f));
                smpAcc = std::max (smpAcc, std::abs (smp));
            }
            smpClean[(size_t) i] = sampleInChain ? 0.0f : smp;
            dry[(size_t) i] = sum + (sampleInChain ? smp : 0.0f);
            midDry[(size_t) i] = useLayer ? midSum * mixScale : 0.0f;
            uniDry[(size_t) i] = useUni ? uniSum * mixScale : 0.0f;
            sideDry[(size_t) i] = useUni ? sideSum * mixScale * uniSpreadNow : 0.0f;
            noiseDry[(size_t) i] = useNoise ? noiseSum * mixScale : 0.0f;
            layerAcc = std::max (layerAcc, std::abs (midDry[(size_t) i]));
            bodyBuf[(size_t) i] = useBodyClean ? bodyLp.process (bodySum * 0.8f * bodyCleanGain) : 0.0f;
        }

        // ---- clean low end split
        for (int i = 0; i < len; ++i)
        {
            if (useClean) clean.process (dry[(size_t) i], low[(size_t) i], high[(size_t) i]);
            else { low[(size_t) i] = 0.0f; high[(size_t) i] = dry[(size_t) i]; }
            if (useLayer)
            {
                float ml = 0.0f, mh = midDry[(size_t) i];
                if (useClean) cleanMid.process (midDry[(size_t) i], ml, mh);   // the layer's own lows are dropped: the 808 is the sub
                high[(size_t) i] += mh;
            }
            if (useUni)
            {
                high[(size_t) i] += uniSplit.process (uniDry[(size_t) i]);   // its lows dropped: the 808 stays the mono sub
            }
            if (useNoise)   // NOISE goes in before GRIT, so the mangler chews on it
                high[(size_t) i] += noiseLp.process (noiseHp.process (noiseDry[(size_t) i], 0), 0) * noiseNow * noiseComp * 0.7f;
        }

        // ---- GRIT, oversampled 2x
        if (gritActive)
        {
            float* chans[1] = { high.data() };
            juce::dsp::AudioBlock<float> block (chans, 1, (size_t) len);
            auto up = os->processSamplesUp (block);
            float* u = up.getChannelPointer (0);
            const int upN = (int) up.getNumSamples();
            for (int j = 0; j < upN; ++j)
            {
                const float gm = modGrit[(size_t) std::min (len - 1, j / 2)];
                float x = u[j];
                const float in = x;
                if (p.gritMode == 2)
                {
                    // BANDS: lows, mids and highs each get their own stage. The split sums back exactly.
                    const float lo = bandSplit[0].process (x, 0).lp;
                    const float rest = x - lo;
                    const float mid = bandSplit[1].process (rest, 0).lp;
                    const float band[kNumStages] = { lo, mid, rest - mid };
                    float acc = 0.0f;
                    for (int k = 0; k < kNumStages; ++k)
                    {
                        const float d = driveSm[(size_t) k].next() + gm;
                        const int type = p.gritType[(size_t) k];
                        const float b = band[k];
                        if (type == 0) { acc += b; continue; }
                        const float y = grit[(size_t) k].process (type, b, d, p.gritTone[(size_t) k], p.gritBias[(size_t) k]);
                        acc += b + (y - b) * p.gritMix[(size_t) k] * mixScale;
                    }
                    x = acc;
                }
                else if (p.gritMode == 0)
                {
                    for (int k = 0; k < kNumStages; ++k)
                    {
                        const float d = driveSm[(size_t) k].next() + gm;
                        const int type = p.gritType[(size_t) k];
                        if (type == 0) continue;
                        const float y = grit[(size_t) k].process (type, x, d, p.gritTone[(size_t) k], p.gritBias[(size_t) k]);
                        x += (y - x) * p.gritMix[(size_t) k] * mixScale;
                    }
                }
                else
                {
                    float acc = 0.0f; int cnt = 0;
                    for (int k = 0; k < kNumStages; ++k)
                    {
                        const float d = driveSm[(size_t) k].next() + gm;
                        const int type = p.gritType[(size_t) k];
                        if (type == 0) continue;
                        const float y = grit[(size_t) k].process (type, in, d, p.gritTone[(size_t) k], p.gritBias[(size_t) k]);
                        acc += in + (y - in) * p.gritMix[(size_t) k] * mixScale;
                        ++cnt;
                    }
                    if (cnt > 0) x = acc / (float) cnt;
                }
                gritAcc = std::max (gritAcc, std::abs (x - in));
                u[j] = x;
            }
            os->processSamplesDown (block);
        }

        // ---- BODY: hold on to the low mids (up to about 320 Hz) as GRIT left them, to add back after the mouths and the filter
        if (useKeep)
            for (int i = 0; i < len; ++i) keepBuf[(size_t) i] = keepLp.process (high[(size_t) i]);

        // ---- FILTER: drive into a resonant low-pass, band-pass, high-pass or notch, with key follow and the matrix on the cutoff
        if (filtActive)
        {
            const float nyq = (float) (sr * 0.45);
            for (int i = 0; i < len; ++i)
            {
                const float st = p.filtKey * (pitchArr[i] - 36.0f) + modFilt[(size_t) i];
                const float hz = clampf (std::exp2 (cutSm.next() + st / 12.0f), 20.0f, nyq);
                filt.set (sr, hz, filtQ);
                const float x = high[(size_t) i];
                const float in = filtD > 0.001f ? std::tanh (x * filtG) / filtG * (1.0f + filtD) : x;
                const auto o = filt.process (in, 0);
                const float y = p.filtType == 1 ? o.bp * std::sqrt (filt.k)   // band-pass: the peak rises gently with resonance
                              : p.filtType == 2 ? o.hp
                              : p.filtType == 3 ? o.lp + o.hp                    // notch
                              : o.lp;
                high[(size_t) i] = y;
                filtAcc = std::max (filtAcc, std::abs (y - x));
                if (i == len - 1) lastCut = hz;
            }
        }
        else lastCut = std::exp2 (cutSm.target);

        // ---- TALK
        if (talkActive)
        {
            for (int i = 0; i < len; ++i)
            {
                const float vw = clampf (vowelSm.next() + modVowel[(size_t) i], 0.0f, 1.0f);
                const float combNote = pitchArr[i] + p.combSt + modComb[(size_t) i];
                const float x = high[(size_t) i];
                const float y = talk.process (x, p.talkMode, vw, sizeSm.next(), talkReso, noteHz (combNote), p.combFb);
                const float mix = talkMixSm.next();
                high[(size_t) i] = x + (y - x) * mix;
                talkAcc = std::max (talkAcc, std::abs (y) * mix);
                if (i == len - 1) vowelNow = vw;
            }
        }
        else vowelNow = clampf (p.vowel + modVowel[(size_t) (len - 1)], 0.0f, 1.0f);

        // ---- GROWL: one fader that opens a mouth (U > O > A), pushes the TEAROUT LAYER's FM, and drives it all thicker
        if (growlActive)
        {
            for (int i = 0; i < len; ++i)
            {
                const float g = growlArr[(size_t) i];
                const float x = high[(size_t) i];
                const float vw = 1.0f - g;                                   // U at the bottom, A at the top
                const float f = growlTalk.process (x, 0, vw, -2.0f + 3.0f * g, 0.55f + 0.25f * g, 100.0f, 0.0f);
                const float wet = smoothstep (0.0f, 0.2f, g) * 0.7f;
                float y = x + (f - x) * wet;
                const float gd = 1.0f + 6.0f * g;
                y = std::tanh (y * gd) / std::sqrt (gd);
                high[(size_t) i] = y;
            }
        }
        // ---- TALK DRIVE: drive again after the mouths, so the vowels come out thick, not thin
        if (talkActive && p.postDrive > 0.001f)
        {
            const float G = dbToGain (p.postDrive * 30.0f * std::min (m2, 1.5f));
            const float comp = lerpf (1.0f, 1.6f, std::min (1.0f, p.postDrive * 4.0f)) / std::sqrt (G);   // no jump in level as it leaves 0
            for (int i = 0; i < len; ++i)
                high[(size_t) i] = std::tanh (high[(size_t) i] * G) * comp;
        }
        lastGrowl = growlArr[(size_t) (len - 1)];
        if (useKeep)
            for (int i = 0; i < len; ++i) high[(size_t) i] += keepBuf[(size_t) i] * keepAmt;

        // ---- back together, MOVE's volume chop, SQUASH, master
        for (int i = 0; i < len; ++i)
        {
            float y = low[(size_t) i] + high[(size_t) i];
            const float chop = p.mod[0][kDestChop];
            if (p.moveOn && chop > 0.0f)
                y *= std::max (0.0f, 1.0f - std::min (1.0f, chop * modScale) * (1.0f - mv[(size_t) i]));
            if (p.squashOn) y = squash.process (y, sqAmt, p.squashUp, bandGain);
            y += bodyBuf[(size_t) i];   // BODY: clean low mids beside the chain, so the growl never goes hollow
            y += smpClean[(size_t) i];   // SAMPLE on CLEAN: beside the chain, into the master
            if (! std::isfinite (y)) { y = 0.0f; reset(); }
            if (capture != nullptr) capture->push_back (y);

            y = dcBlock.process (y, 0);
            float lo, hi;
            monoSplit.process (y, lo, hi);
            if (p.monoBelow < 1.0f) { lo = 0.0f; hi = y; }
            widthDelay.write (hi, 0.0f);
            widthDelay.advance();
            widthLfo += 0.31 / sr; if (widthLfo >= 1.0) widthLfo -= 1.0;
            const float dly = (float) ((0.006 + 0.0018 * std::sin (6.2831853 * widthLfo)) * sr);
            float side = widthSm.next() * 0.7f * widthDelay.read (0, dly);
            if (useUni && uniSpreadNow > 0.0f)
            {
                // UNISON spread: the extras' left-right part, roughed up to match the middle, then cut below the mono line
                // (after the drive, so nothing it stirs up lands in the lows)
                side += sideSplit2.process (sideSplit.process (std::tanh (sideDry[(size_t) i] * sideDrive) / std::sqrt (sideDrive)));   // 48 dB/oct
            }
            const float g = outSm.next();
            float l = (y + side) * g, r = (y - side) * g;
            if (p.clip == 1) { l = softClip (l); r = softClip (r); }
            else if (p.clip == 2) { l = clampf (l, -0.99f, 0.99f); r = clampf (r, -0.99f, 0.99f); }
            const int idx = start + i;
            if (R != nullptr) { L[idx] = l; R[idx] = r; }
            else L[idx] = 0.5f * (l + r);
            pkL = std::max (pkL, std::abs (l)); pkR = std::max (pkR, std::abs (r));

            const int sp = scopePos.load (std::memory_order_relaxed);
            scopePost[(size_t) sp].store (0.5f * (l + r), std::memory_order_relaxed);
            scopePre[(size_t) sp].store (dry[(size_t) i], std::memory_order_relaxed);
            scopePos.store ((sp + 1) & (scopeSize - 1), std::memory_order_release);
        }
    }

    // ---- for the screen
    outPeakCh[0] = std::max (outPeakCh[0].load(), pkL);
    outPeakCh[1] = std::max (outPeakCh[1].load(), pkR);
    layerLevel = std::max (layerLevel.load(), std::min (1.0f, layerAcc));
    gritLevel = std::max (gritLevel.load(), std::min (1.0f, gritAcc));
    talkLevel = std::max (talkLevel.load(), std::min (1.0f, talkAcc));
    filtLevel = std::max (filtLevel.load(), std::min (1.0f, filtAcc));
    modEnvNow = lastEnv; velNow = menvVel; growlNow = lastGrowl; cutoffNow = lastCut;
    wheelNow = wheelSm;
    if (tableNow == nullptr) { wtPosNow = p.wtPos; wtWarpNow = p.wtWarp; }
    for (int b = 0; b < 3; ++b) squashGr[b] = p.squashOn ? squash.grDb[b] : 0.0f;
    pitchNow = lastPitch;
    float e = 0.0f; int down = 0; float playPos = -1.0f;
    for (auto& v : voices)
        if (v.active)
        {
            e = std::max (e, v.env);
            if (! v.released) ++down;
            if (p.printOn && printNow != nullptr && ! printNow->samples.empty())
                playPos = (float) (v.printPos / (double) printNow->samples.size());
        }
    envNow = e; notesDown = down; printPlayhead = playPos;
    float smpPlay = -1.0f; bool smpActive = false;
    juce::uint32 newestAge = 0;
    for (auto& sv : smpVoices)
        if (sv.active)
        {
            smpActive = true;
            if (sv.age >= newestAge && sampleNow != nullptr && ! sampleNow->samples.empty())
            { newestAge = sv.age; smpPlay = (float) (sv.pos / (double) sampleNow->samples.size()); }
        }
    sampleLevel = std::max (sampleLevel.load(), std::min (1.0f, smpAcc));
    samplePlayhead = smpPlay;
    soundingNow = smpActive || e > 0.0f;
}

//==============================================================================
std::shared_ptr<PrintData> Engine::renderPrint (const EngineParams& p, double sampleRate, double tempo, std::shared_ptr<const PrintData> source,
                                                std::shared_ptr<const SampleData> sample, std::shared_ptr<const Wavetable> userTable)
{
    auto e = std::make_unique<Engine>();
    constexpr int block = 512;
    e->prepare (sampleRate, block);
    e->setPrint (source);
    e->setSample (sample);
    e->setUserWavetable (userTable);
    EngineParams q = p;
    q.poly = false;
    tempo = std::clamp (tempo > 1.0 ? tempo : 120.0, 30.0, 300.0);
    const int total = std::min ((int) (sampleRate * 20.0), (int) (printQuarters (p.printLen) * 60.0 / tempo * sampleRate));
    auto out = std::make_shared<PrintData>();
    out->sampleRate = sampleRate;
    out->layers = (p.printOn && source != nullptr && ! source->samples.empty()) ? source->layers + 1 : 1;
    out->samples.reserve ((size_t) total + block);
    e->capture = &out->samples;
    juce::AudioBuffer<float> buf (2, block);
    Transport tr; tr.bpm = tempo;
    bool first = true;
    while ((int) out->samples.size() < total)
    {
        juce::MidiBuffer midi;
        if (first) midi.addEvent (juce::MidiMessage::noteOn (1, PrintData::refNote, 1.0f), 0);
        first = false;
        buf.clear();
        e->process (buf, midi, q, tr);
    }
    out->samples.resize ((size_t) total);
    const int fade = std::min (total / 4, (int) (sampleRate * 0.004));
    for (int i = 0; i < fade; ++i) out->samples[(size_t) (total - 1 - i)] *= (float) i / (float) fade;
    return out;
}
} // namespace toxn
