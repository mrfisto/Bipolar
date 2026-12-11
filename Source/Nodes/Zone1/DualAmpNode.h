#pragma once
// Dual Amp + Dual IR ("Voice" stage in the Strata view): two complete rigs, A and B, each an amp
// character followed by a cab, blended with one control.
//   Amp characters (described by sound, not by a model of real gear):
//     Clean   - headroom, a little warmth and weight;
//     Grind   - preamp-style mid grind (SansAmp-like character), thick and compressed;
//     Modern  - tight lows, scooped mids, bright and aggressive;
//     Vintage - dark, round, mid-forward tube breakup.
//   Cabs: two built-in curves (Tight, Deep), a loaded .wav IR, or Off.
// A <-> B blend is equal-power (two different rigs are uncorrelated signals, CLAUDE.md rule 2).
// Rig B has phase invert and a 0..2 ms alignment, to line the two cabs/mics up. Width pans A left
// and B right. Amps run 4x oversampled; IRs use zero-latency convolution. IR files are read on the
// message thread and swapped in wait-free by juce::dsp::Convolution (resampled to the host rate,
// with its own crossfade). Switching cab source crossfades over 10 ms.
#include "Engine/DSPNode.h"
#include "DSP/Basics.h"
#include "DSP/Biquad.h"
#include "DSP/Drive.h"
#include <juce_audio_formats/juce_audio_formats.h>

namespace bp
{

class AmpCharacter
{
public:
    enum Type { Clean = 0, Grind, Modern, Vintage };

    void prepare (double rate, double osRate) { sr = rate; osr = osRate; type = -1; reset(); }
    void reset()
    {
        for (auto& c : pf) for (auto& f : c) f.reset();
        for (auto* b : { &pre1, &pre2, &post1, &post2, &post3 }) b->reset();
    }

    // Message-free setup, called once per block on the audio thread (no allocation).
    void setup (int newType, float gain01)
    {
        newType = juce::jlimit (0, 3, newType);
        if (newType != type) { type = newType; design(); }
        const float maxDb[] = { 18.0f, 36.0f, 42.0f, 30.0f };
        g = juce::Decibels::decibelsToGain (gain01 * maxDb[type]);
        trim = 1.0f / std::sqrt (g);
        k3 = std::cbrt (g);
    }

    // Oversampled part: pre-emphasis + non-linear stages.
    float processOS (int ch, float x)
    {
        auto pick = [ch] (StereoBiquad& b) -> Biquad& { return ch == 0 ? b.l : b.r; };
        auto& s = pf[ch & 1];
        x = pick (pre2).process (pick (pre1).process (x)) * g;
        switch (type)
        {
            case Clean:   x = std::tanh (x * 0.7f) / 0.7f; break;
            case Grind:   x = tube (s[0], x, 0.1f); x = tube (s[1], 1.5f * x, 0.05f); break;
            case Modern:  x = knee4 (x * 0.8f); x = tube (s[0], 1.2f * x, 0.0f); break;
            default:      x *= k3 / g;                                   // three stages share the gain
                          x = tube (s[0], x, 0.2f); x = tube (s[1], x * k3, 0.15f); x = tube (s[2], x * k3, 0.1f); break;
        }
        return x * trim;
    }

    // Base-rate part: post voicing.
    void processPost (float* l, float* r, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            l[i] = post3.l.process (post2.l.process (post1.l.process (l[i])));
            r[i] = post3.r.process (post2.r.process (post1.r.process (r[i])));
        }
    }

private:
    float tube (PostFilter& f, float x, float bias) const { return f.process (std::tanh (x + bias) - std::tanh (bias), ahp, alp); }

    void design()
    {
        ahp = onePoleCoef (30.0f, osr);
        alp = onePoleCoef (type == Vintage ? 6000.0f : 9000.0f, osr);
        auto set = [] (StereoBiquad& b, auto fn) { fn (b.l); b.copyCoefficients(); };
        switch (type)
        {
            case Clean:
                set (pre1, [&] (Biquad& b) { b.setLowShelf (osr, 80.0f, 0.7f, 2.0f); });
                set (pre2, [&] (Biquad& b) { b.setIdentity(); });
                set (post1, [&] (Biquad& b) { b.setHighShelf (sr, 3000.0f, 0.7f, 1.5f); });
                set (post2, [&] (Biquad& b) { b.setLowPass (sr, 12000.0f, 0.7071f); });
                set (post3, [&] (Biquad& b) { b.setIdentity(); });
                break;
            case Grind:
                set (pre1, [&] (Biquad& b) { b.setHighPass (osr, 40.0f, 0.7071f); });
                set (pre2, [&] (Biquad& b) { b.setPeak (osr, 800.0f, 0.7f, 4.0f); });
                set (post1, [&] (Biquad& b) { b.setLowShelf (sr, 90.0f, 0.7f, 4.0f); });
                set (post2, [&] (Biquad& b) { b.setPeak (sr, 500.0f, 0.8f, -2.0f); });
                set (post3, [&] (Biquad& b) { b.setLowPass (sr, 5500.0f, 0.7071f); });
                break;
            case Modern:
                set (pre1, [&] (Biquad& b) { b.setHighPass (osr, 90.0f, 0.7071f); });
                set (pre2, [&] (Biquad& b) { b.setHighShelf (osr, 1200.0f, 0.7f, 4.0f); });
                set (post1, [&] (Biquad& b) { b.setPeak (sr, 500.0f, 0.8f, -5.0f); });
                set (post2, [&] (Biquad& b) { b.setPeak (sr, 3000.0f, 1.0f, 3.0f); });
                set (post3, [&] (Biquad& b) { b.setLowPass (sr, 8000.0f, 0.7071f); });
                break;
            default:
                set (pre1, [&] (Biquad& b) { b.setLowPass (osr, 6000.0f, 0.7071f); });
                set (pre2, [&] (Biquad& b) { b.setIdentity(); });
                set (post1, [&] (Biquad& b) { b.setPeak (sr, 450.0f, 0.8f, 3.0f); });
                set (post2, [&] (Biquad& b) { b.setLowPass (sr, 3200.0f, 0.7071f); });
                set (post3, [&] (Biquad& b) { b.setLowShelf (sr, 100.0f, 0.7f, 2.0f); });
                break;
        }
    }

    double sr = 48000.0, osr = 192000.0;
    int type = -1;
    float g = 1.0f, k3 = 1.0f, trim = 1.0f, ahp = 0.001f, alp = 0.2f;
    PostFilter pf[2][3];
    StereoBiquad pre1, pre2, post1, post2, post3;
};

// Cab section of one rig: built-in Tight / Deep curves, IR, or Off, with a 10 ms crossfade when
// the source changes.
class CabSection
{
public:
    enum Source { Tight = 0, Deep, IR, Off };

    CabSection() : conv (juce::dsp::Convolution::Latency { 0 }) {}

    void prepare (double rate, int maxBlock)
    {
        sr = rate;
        juce::dsp::ProcessSpec spec { sr, (juce::uint32) maxBlock, 2 };
        conv.prepare (spec);
        auto set = [] (StereoBiquad& b, auto fn) { fn (b.l); b.copyCoefficients(); };
        auto* t = curves[Tight]; auto* d = curves[Deep];
        set (t[0], [&] (Biquad& b) { b.setHighPass (sr, 70.0f, 0.7071f); });
        set (t[1], [&] (Biquad& b) { b.setPeak (sr, 120.0f, 1.0f, 2.0f); });
        set (t[2], [&] (Biquad& b) { b.setPeak (sr, 2500.0f, 1.2f, 3.0f); });
        set (t[3], [&] (Biquad& b) { b.setLowPass (sr, 4500.0f, 0.5412f); });
        set (t[4], [&] (Biquad& b) { b.setLowPass (sr, 4500.0f, 1.3066f); });
        set (d[0], [&] (Biquad& b) { b.setHighPass (sr, 45.0f, 0.7071f); });
        set (d[1], [&] (Biquad& b) { b.setPeak (sr, 85.0f, 1.0f, 3.0f); });
        set (d[2], [&] (Biquad& b) { b.setPeak (sr, 600.0f, 1.0f, -3.0f); });
        set (d[3], [&] (Biquad& b) { b.setPeak (sr, 1800.0f, 1.5f, 2.0f); });
        set (d[4], [&] (Biquad& b) { b.setLowPass (sr, 3200.0f, 0.7071f); });
        tmpL.assign ((size_t) maxBlock, 0.0f); tmpR.assign ((size_t) maxBlock, 0.0f);
        warmL.assign ((size_t) maxBlock, 0.0f); warmR.assign ((size_t) maxBlock, 0.0f);
        fadeLen = juce::jmax (1, (int) (sr * 0.010));
    }
    void reset()
    {
        conv.reset();
        for (auto& c : curves) for (auto& b : c) b.reset();
        current = previous = -1; fadePos = 0;
    }

    // Message thread: wait-free hand-over of a new IR (mono, resampled by the convolution).
    void loadIR (juce::AudioBuffer<float>&& ir, double irRate)
    {
        conv.loadImpulseResponse (std::move (ir), irRate, juce::dsp::Convolution::Stereo::no,
                                  juce::dsp::Convolution::Trim::yes, juce::dsp::Convolution::Normalise::yes);
        irWanted.store (true);
    }
    void clearIR() { irWanted.store (false); }
    bool irReady() const { return irWanted.load() && conv.getCurrentIRSize() > 1; }

    void process (float* l, float* r, int n, int requested)
    {
        int src = juce::jlimit (0, 3, requested);
        if (src == IR && ! irReady())
        {
            // The convolution picks up a newly loaded IR inside process(): keep it running on a
            // scratch copy until the IR is in place, meanwhile the built-in curve plays.
            if (irWanted.load())
            {
                std::copy (l, l + n, warmL.begin()); std::copy (r, r + n, warmR.begin());
                run (IR, warmL.data(), warmR.data(), n);
            }
            src = Tight;
        }
        if (current < 0) { current = src; previous = src; fadePos = fadeLen; activate (src); }
        else if (src != current)
        {
            previous = current; current = src; fadePos = 0;
            activate (src);
        }
        if (fadePos >= fadeLen) { run (current, l, r, n); return; }

        std::copy (l, l + n, tmpL.begin()); std::copy (r, r + n, tmpR.begin());
        run (previous, tmpL.data(), tmpR.data(), n);
        run (current, l, r, n);
        for (int i = 0; i < n; ++i)
        {
            const float t = juce::jmin (1.0f, (float) fadePos / (float) fadeLen);
            l[i] = tmpL[(size_t) i] * (1.0f - t) + l[i] * t;
            r[i] = tmpR[(size_t) i] * (1.0f - t) + r[i] * t;
            if (fadePos < fadeLen) ++fadePos;
        }
    }

    int getCurrentSource() const { return current; }

private:
    void activate (int s)   // a source that was idle starts from a clean state (no stale tail)
    {
        if (s == IR) conv.reset();
        else if (s < IR) for (auto& b : curves[s]) b.reset();
    }

    void run (int s, float* l, float* r, int n)
    {
        if (s == Off) return;
        if (s == IR)
        {
            float* ch[2] = { l, r };
            juce::dsp::AudioBlock<float> b (ch, 2, (size_t) n);
            conv.process (juce::dsp::ProcessContextReplacing<float> (b));
            b.multiplyBy (irGain);
            return;
        }
        auto* c = curves[s];
        for (int i = 0; i < n; ++i)
        {
            float x = l[i], y = r[i];
            for (int k = 0; k < 5; ++k) { x = c[k].l.process (x); y = c[k].r.process (y); }
            l[i] = x; r[i] = y;
        }
    }

    static constexpr float irGain = 4.0f;   // normalised IRs come out quiet (as in SubNova)
    double sr = 48000.0;
    juce::dsp::Convolution conv;
    std::atomic<bool> irWanted { false };
    StereoBiquad curves[2][5];
    std::vector<float> tmpL, tmpR, warmL, warmR;
    int current = -1, previous = -1, fadePos = 0, fadeLen = 480;
};

class DualAmpNode : public DSPNode
{
public:
    DualAmpNode()
    {
        for (int k = 0; k < 2; ++k)
        {
            const juce::String s = k == 0 ? "A" : "B", id = k == 0 ? "a" : "b";
            pType[k] = &addParam (id + "type", "Amp " + s, 0, 3, k == 0 ? 0 : 1);
            pGain[k] = &addParam (id + "gain", "Gain " + s, 0, 100, 30, "%");
            pCab[k] = &addParam (id + "cab", "Cab " + s, 0, 3, k == 0 ? 0 : 1);
            pType[k]->choices = { "Clean", "Grind", "Modern", "Vintage" };
            pCab[k]->choices = { "Tight", "Deep", "IR file", "Off" };
        }
        pBlend = &addParam ("blend", "A / B", 0, 100, 0, "%");
        pPhaseB = &addParam ("phaseb", "Phase B", 0, 1, 0, {}, true);
        pAlignB = &addParam ("alignb", "Align B", 0, 2, 0, "ms");
        pWidth = &addParam ("width", "Width", 0, 100, 0, "%");
        pLevel = &addParam ("level", "Level", -24, 12, 0, "dB");
    }
    juce::String getTypeId() const override { return "dual_amp"; }
    juce::String getDisplayName() const override { return "Amp + Cab"; }

    int getNumFileSlots() const override { return 2; }
    juce::String getFileSlotName (int s) const override { return s == 0 ? "IR A" : "IR B"; }

    juce::String loadFile (int slot, const juce::File& f) override
    {
        if (slot < 0 || slot > 1) return "Invalid IR slot";
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (f));
        if (reader == nullptr) return "Can't read " + f.getFileName() + " (use a .wav or .aiff impulse response)";
        if (reader->sampleRate <= 0 || reader->lengthInSamples < 16) return f.getFileName() + " is too short to be an impulse response";
        const int len = (int) std::min (reader->lengthInSamples, (juce::int64) (reader->sampleRate * maxIRSeconds));
        const int chans = juce::jlimit (1, 2, (int) reader->numChannels);
        juce::AudioBuffer<float> raw (chans, len);
        reader->read (&raw, 0, len, 0, true, chans > 1);
        juce::AudioBuffer<float> mono (1, len);
        mono.copyFrom (0, 0, raw, 0, 0, len);
        if (chans > 1) { mono.addFrom (0, 0, raw, 1, 0, len); mono.applyGain (0.5f); }
        if (mono.getMagnitude (0, len) < 1.0e-6f) return f.getFileName() + " is silent";
        cab[slot].loadIR (std::move (mono), reader->sampleRate);
        rememberFilePath (slot, f.getFullPathName());
        pCab[slot]->set ((float) CabSection::IR);
        return {};
    }
    void clearFile (int slot) override
    {
        if (slot < 0 || slot > 1) return;
        cab[slot].clearIR();
        rememberFilePath (slot, {});
        if (juce::roundToInt (pCab[slot]->get()) == CabSection::IR) pCab[slot]->set ((float) CabSection::Tight);
    }
    bool isIRReady (int slot) const { return cab[slot].irReady(); }

    void prepare (double s, int maxBlock) override
    {
        sr = s;
        for (int k = 0; k < 2; ++k)
        {
            os[k].prepare (maxBlock);
            amp[k].prepare (sr, sr * Oversampler4x::factor);
            cab[k].prepare (sr, maxBlock);
            bufL[k].assign ((size_t) maxBlock, 0.0f); bufR[k].assign ((size_t) maxBlock, 0.0f);
        }
        align.prepare ((int) std::ceil (sr * 0.002) + 4);
        gainA.reset (sr, 0.03); gainB.reset (sr, 0.03); widthSm.reset (sr, 0.03); levelSm.reset (sr, 0.03); alignSm.reset (sr, 0.05);
    }
    void reset() override
    {
        for (int k = 0; k < 2; ++k) { os[k].reset(); amp[k].reset(); cab[k].reset(); }
        align.reset();
        snap = true;
    }

    void process (const ProcessIO& io) override
    {
        const int n = io.numSamples;
        auto& in = io.audioIn[0]; auto& out = io.audioOut[0];

        const float b = pBlend->get() * 0.01f;
        const float ga = std::cos (b * juce::MathConstants<float>::halfPi);
        float gb = std::sin (b * juce::MathConstants<float>::halfPi);
        if (pPhaseB->get() > 0.5f) gb = -gb;
        const float lv = juce::Decibels::decibelsToGain (pLevel->get());
        const float al = pAlignB->get() * 0.001f * (float) sr;
        if (snap)
        {
            gainA.setCurrentAndTargetValue (ga); gainB.setCurrentAndTargetValue (gb);
            widthSm.setCurrentAndTargetValue (pWidth->get() * 0.01f); levelSm.setCurrentAndTargetValue (lv);
            alignSm.setCurrentAndTargetValue (al);
            snap = false;
        }
        else
        {
            gainA.setTargetValue (ga); gainB.setTargetValue (gb);
            widthSm.setTargetValue (pWidth->get() * 0.01f); levelSm.setTargetValue (lv); alignSm.setTargetValue (al);
        }

        // A rig whose blend gain is (and stays) zero is not processed.
        const bool active[2] = { gainA.isSmoothing() || std::abs (ga) > 0.0f, gainB.isSmoothing() || std::abs (gb) > 0.0f };
        for (int k = 0; k < 2; ++k)
        {
            if (! active[k]) { wasActive[k] = false; continue; }
            if (! wasActive[k]) { os[k].reset(); amp[k].reset(); wasActive[k] = true; }
            amp[k].setup (juce::roundToInt (pType[k]->get()), pGain[k]->get() * 0.01f);
            auto up = os[k].up (in, n);
            for (int c = 0; c < 2; ++c)
            {
                float* x = up.getChannelPointer ((size_t) c);
                for (size_t i = 0; i < up.getNumSamples(); ++i) x[i] = amp[k].processOS (c, x[i]);
            }
            os[k].down (bufL[k].data(), bufR[k].data(), n);
            amp[k].processPost (bufL[k].data(), bufR[k].data(), n);
            cab[k].process (bufL[k].data(), bufR[k].data(), n, juce::roundToInt (pCab[k]->get()));
        }

        for (int i = 0; i < n; ++i)
        {
            const float a = gainA.getNextValue(), bb = gainB.getNextValue();
            const float w = widthSm.getNextValue(), g = levelSm.getNextValue();
            float al_ = 0.0f, ar_ = 0.0f, bl_ = 0.0f, br_ = 0.0f;
            if (active[0]) { al_ = bufL[0][(size_t) i] * a; ar_ = bufR[0][(size_t) i] * a; }
            if (active[1])
            {
                float l = bufL[1][(size_t) i], r = bufR[1][(size_t) i];
                const float d = alignSm.getNextValue();
                const int di = (int) d; const float fr = d - (float) di;
                float l0 = l, r0 = r; align.process (l0, r0, di);
                float l1 = 0, r1 = 0; align.peek (l1, r1, di + 1);
                bl_ = (l0 + fr * (l1 - l0)) * bb; br_ = (r0 + fr * (r1 - r0)) * bb;
            }
            else alignSm.skip (1);
            // Width: A towards the left, B towards the right
            out.l[i] = (al_ + bl_ * (1.0f - w)) * g;
            out.r[i] = (ar_ * (1.0f - w) + br_) * g;
        }
    }

private:
    static constexpr double maxIRSeconds = 1.0;
    NodeParam *pType[2], *pGain[2], *pCab[2], *pBlend, *pPhaseB, *pAlignB, *pWidth, *pLevel;
    double sr = 48000.0;
    Oversampler4x os[2];
    AmpCharacter amp[2];
    CabSection cab[2];
    std::vector<float> bufL[2], bufR[2];
    StereoDelay align;
    juce::SmoothedValue<float> gainA, gainB, widthSm, alignSm;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> levelSm;
    bool snap = true, wasActive[2] = { false, false };
};

} // namespace bp
