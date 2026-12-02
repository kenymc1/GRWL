#pragma once
// TOXN - keeps what you last played, so you can drag it out of the plugin as a WAV.
// The audio thread writes TOXN's output into a ring all the time. A "take" starts on the first note played
// from silence and ends once everything has rung out. The screen copies a take out on the message thread.
#include <atomic>
#include <memory>
#include <juce_audio_basics/juce_audio_basics.h>

namespace toxn
{
class TakeRecorder
{
public:
    static constexpr double kMaxSeconds = 30.0;       // the longest take you can drag (the last 30 s of a long one)
    static constexpr float kSilence = 1.0e-4f;        // -80 dB

    /** Message thread (or wherever the host prepares). Only grows the ring, so a take in progress survives a buffer-size change. */
    void prepare (double sampleRate)
    {
        const juce::SpinLock::ScopedLockType l (ringLock);
        const int want = (int) std::min (kMaxSeconds * sampleRate, 30.0 * 96000.0);
        if (std::abs (sampleRate - sr) > 0.5 || want > cap)
        {
            sr = sampleRate;
            cap = want;
            ring[0].reset (new std::atomic<float>[(size_t) cap]);
            ring[1].reset (new std::atomic<float>[(size_t) cap]);
            for (int c = 0; c < 2; ++c) for (int i = 0; i < cap; ++i) ring[c][(size_t) i].store (0.0f, std::memory_order_relaxed);
            written = 0; recording = false; lastStart = lastEnd = 0; ++serial;
        }
    }

    /** Audio thread, after TOXN has rendered the block. hitAt is where in the block the first new note started, or -1. */
    void process (const juce::AudioBuffer<float>& buf, int hitAt, int hitNote, bool sounding) noexcept
    {
        if (cap <= 0) return;
        const int n = buf.getNumSamples();
        const float* L = buf.getReadPointer (0);
        const float* R = buf.getNumChannels() > 1 ? buf.getReadPointer (1) : L;
        const long long base = written.load (std::memory_order_relaxed);
        float peak = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            const auto at = (size_t) ((base + i) % cap);
            ring[0][at].store (L[i], std::memory_order_relaxed);
            ring[1][at].store (R[i], std::memory_order_relaxed);
            const float a = std::max (std::abs (L[i]), std::abs (R[i]));
            if (a > kSilence) { lastLoud = base + i; peak = std::max (peak, a); }
        }
        written.store (base + n, std::memory_order_release);

        if (! recording.load (std::memory_order_relaxed) && hitAt >= 0)
        {
            curStart.store (base + std::clamp (hitAt, 0, n - 1), std::memory_order_relaxed);
            curNote.store (hitNote, std::memory_order_relaxed);
            quiet = 0;
            recording.store (true, std::memory_order_release);
        }
        if (recording.load (std::memory_order_relaxed))
        {
            if (! sounding && peak <= kSilence) quiet += n; else quiet = 0;
            if (quiet > (long long) (sr * 0.25))   // a quarter second of silence: the take is done
            {
                const long long s = curStart.load (std::memory_order_relaxed);
                serial.fetch_add (1, std::memory_order_acq_rel);   // odd while the pair changes
                lastStart.store (s, std::memory_order_relaxed);
                lastEnd.store (std::max (s + 1, lastLoud + 1), std::memory_order_relaxed);
                lastNote.store (curNote.load (std::memory_order_relaxed), std::memory_order_relaxed);
                serial.fetch_add (1, std::memory_order_release);
                recording.store (false, std::memory_order_release);
            }
        }
    }

    /** Changes whenever there is a new take, or the one in progress grows. For the screen. */
    long long changeStamp() const noexcept
    {
        return recording.load() ? written.load() : serial.load();
    }
    bool isRecording() const noexcept { return recording.load(); }
    bool hasTake() const noexcept { return recording.load() || lastEnd.load() > lastStart.load(); }
    double getSampleRate() const noexcept { return sr; }

    struct Take { juce::AudioBuffer<float> audio; double sampleRate = 0.0; int note = 36; };

    /** Message thread: copies out the take in progress, or the last one that finished. Empty if there is none. */
    Take copyTake() const
    {
        Take t;
        const juce::SpinLock::ScopedLockType l (ringLock);
        if (cap <= 0) return t;
        long long s = 0, e = 0;
        int note = 36;
        for (int tries = 0; tries < 8; ++tries)
        {
            const int before = serial.load (std::memory_order_acquire);
            if (recording.load (std::memory_order_acquire))
            {
                s = curStart.load(); e = written.load(); note = curNote.load();
            }
            else
            {
                s = lastStart.load(); e = lastEnd.load(); note = lastNote.load();
            }
            if ((before & 1) == 0 && before == serial.load (std::memory_order_acquire)) break;
        }
        // keep a second clear of where the audio thread is writing, so nothing changes under the copy
        const long long margin = (long long) sr;
        const long long now = written.load();
        s = std::max (s, now - (long long) cap + margin);
        if (e <= s) return t;
        const int len = (int) (e - s);
        t.audio.setSize (2, len);
        for (int c = 0; c < 2; ++c)
        {
            float* d = t.audio.getWritePointer (c);
            for (int i = 0; i < len; ++i) d[i] = ring[c][(size_t) ((s + i) % cap)].load (std::memory_order_relaxed);
        }
        t.sampleRate = sr;
        t.note = note;
        return t;
    }

private:
    double sr = 0.0;
    int cap = 0;
    std::unique_ptr<std::atomic<float>[]> ring[2];
    mutable juce::SpinLock ringLock;   // prepare and copyTake only; the audio thread never takes it
    std::atomic<long long> written { 0 }, curStart { 0 }, lastStart { 0 }, lastEnd { 0 };
    std::atomic<int> serial { 0 }, curNote { 36 }, lastNote { 36 };
    std::atomic<bool> recording { false };
    long long lastLoud = 0, quiet = 0;   // audio thread only
};
} // namespace toxn
