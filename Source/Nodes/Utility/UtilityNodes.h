#pragma once
// Utility nodes: graph endpoints, Splitter / Crossover, Mixer, Gain / VCA, Feedback.
#include "Engine/DSPNode.h"
#include "DSP/Basics.h"

namespace bp
{

// Graph endpoints. The engine feeds GraphInput's output and reads GraphOutput's input directly.
class GraphInputNode : public DSPNode
{
public:
    juce::String getTypeId() const override { return "graph_in"; }
    juce::String getDisplayName() const override { return "Input"; }
    int getNumAudioIns() const override { return 0; }
    void prepare (double, int) override {}
    void reset() override {}
    void process (const ProcessIO&) override {}
};

class GraphOutputNode : public DSPNode
{
public:
    juce::String getTypeId() const override { return "graph_out"; }
    juce::String getDisplayName() const override { return "Output"; }
    int getNumAudioOuts() const override { return 0; }
    void prepare (double, int) override {}
    void reset() override {}
    void process (const ProcessIO&) override {}
};

// Splitter / Crossover: parallel copies, or 2 / 3 frequency bands (Linkwitz-Riley 24 dB/oct,
// phase-coherent: the bands sum back to a flat response).
class SplitterNode : public DSPNode
{
public:
    SplitterNode()
    {
        pMode = &addParam ("mode", "Mode", 0, 2, 0);              // 0 = copies, 1 = 2 bands, 2 = 3 bands
        pLow = &addParam ("low", "Low X", 40, 1000, 150, "Hz");
        pHigh = &addParam ("high", "High X", 300, 8000, 1200, "Hz");
        pMode->choices = { "Copies", "2 bands", "3 bands" };
        pLow->skewCentre = 200.0f; pHigh->skewCentre = 1500.0f;
    }
    juce::String getTypeId() const override { return "splitter"; }
    juce::String getDisplayName() const override { return "Splitter"; }
    int getNumAudioOuts() const override { return 3; }
    juce::String getAudioOutName (int i) const override { return i == 0 ? "Low / A" : i == 1 ? "Mid / B" : "High / C"; }

    void prepare (double sr, int maxBlock) override
    {
        juce::dsp::ProcessSpec spec { sr, (juce::uint32) maxBlock, 2 };
        for (auto* f : { &lp1, &hp1, &lp2, &hp2, &ap2 }) f->prepare (spec);
        lp1.setType (juce::dsp::LinkwitzRileyFilterType::lowpass);
        hp1.setType (juce::dsp::LinkwitzRileyFilterType::highpass);
        lp2.setType (juce::dsp::LinkwitzRileyFilterType::lowpass);
        hp2.setType (juce::dsp::LinkwitzRileyFilterType::highpass);
        ap2.setType (juce::dsp::LinkwitzRileyFilterType::allpass);
    }
    void reset() override { for (auto* f : { &lp1, &hp1, &lp2, &hp2, &ap2 }) f->reset(); }

    void process (const ProcessIO& io) override
    {
        const int mode = juce::roundToInt (pMode->get());
        const float fLow = pLow->get();
        const float fHigh = juce::jmax (fLow * 1.5f, pHigh->get());
        auto& in = io.audioIn[0];
        auto* o = io.audioOut;
        const int n = io.numSamples;
        if (mode == 0)
        {
            for (int k = 0; k < 3; ++k) { std::copy (in.l, in.l + n, o[k].l); std::copy (in.r, in.r + n, o[k].r); }
            return;
        }
        lp1.setCutoffFrequency (fLow); hp1.setCutoffFrequency (fLow);
        lp2.setCutoffFrequency (fHigh); hp2.setCutoffFrequency (fHigh); ap2.setCutoffFrequency (fHigh);
        for (int ch = 0; ch < 2; ++ch)
        {
            const float* x = ch == 0 ? in.l : in.r;
            float* lo = ch == 0 ? o[0].l : o[0].r;
            float* mi = ch == 0 ? o[1].l : o[1].r;
            float* hi = ch == 0 ? o[2].l : o[2].r;
            for (int i = 0; i < n; ++i)
            {
                const float l = lp1.processSample (ch, x[i]);
                const float rest = hp1.processSample (ch, x[i]);
                if (mode == 1) { lo[i] = l; mi[i] = rest; hi[i] = 0.0f; }
                else
                {
                    lo[i] = ap2.processSample (ch, l); // keeps the low band in phase with the second split
                    mi[i] = lp2.processSample (ch, rest);
                    hi[i] = hp2.processSample (ch, rest);
                }
            }
        }
    }

private:
    NodeParam *pMode, *pLow, *pHigh;
    juce::dsp::LinkwitzRileyFilter<float> lp1, hp1, lp2, hp2, ap2;
};

// Mixer: four stereo inputs with level, pan, phase invert and mute.
class MixerNode : public DSPNode
{
public:
    MixerNode()
    {
        for (int k = 0; k < 4; ++k)
        {
            const juce::String s (k + 1);
            pLevel[k] = &addParam ("level" + s, "Level " + s, -60, 12, 0, "dB");
            pPan[k] = &addParam ("pan" + s, "Pan " + s, -1, 1, 0);
            pPhase[k] = &addParam ("phase" + s, "Phase " + s, 0, 1, 0, {}, true);
            pMute[k] = &addParam ("mute" + s, "Mute " + s, 0, 1, 0, {}, true);
        }
        pMaster = &addParam ("master", "Master", -60, 12, 0, "dB");
    }
    juce::String getTypeId() const override { return "mixer"; }
    juce::String getDisplayName() const override { return "Mixer"; }
    int getNumAudioIns() const override { return 4; }

    void prepare (double sr, int) override { for (auto& g : gl) g.reset (sr, 0.02); for (auto& g : gr) g.reset (sr, 0.02); }
    void reset() override { snap = true; }

    void process (const ProcessIO& io) override
    {
        const int n = io.numSamples;
        auto& out = io.audioOut[0];
        std::fill (out.l, out.l + n, 0.0f); std::fill (out.r, out.r + n, 0.0f);
        const float master = juce::Decibels::decibelsToGain (pMaster->get(), -59.9f);
        for (int k = 0; k < 4; ++k)
        {
            float g = pMute[k]->get() > 0.5f ? 0.0f : juce::Decibels::decibelsToGain (pLevel[k]->get(), -59.9f) * master;
            if (pPhase[k]->get() > 0.5f) g = -g;
            const float pan = pPan[k]->get();
            // Equal-power pan, normalised so that the centre position is unity gain on both sides.
            const float angle = (pan + 1.0f) * juce::MathConstants<float>::pi * 0.25f;
            const float tl = g * std::cos (angle) * juce::MathConstants<float>::sqrt2;
            const float tr = g * std::sin (angle) * juce::MathConstants<float>::sqrt2;
            if (snap) { gl[k].setCurrentAndTargetValue (tl); gr[k].setCurrentAndTargetValue (tr); }
            else { gl[k].setTargetValue (tl); gr[k].setTargetValue (tr); }
            auto& in = io.audioIn[k];
            for (int i = 0; i < n; ++i)
            {
                out.l[i] += in.l[i] * gl[k].getNextValue();
                out.r[i] += in.r[i] * gr[k].getNextValue();
            }
        }
        snap = false;
    }

private:
    NodeParam *pLevel[4], *pPan[4], *pPhase[4], *pMute[4], *pMaster;
    juce::SmoothedValue<float> gl[4], gr[4];
    bool snap = true;
};

// Gain / VCA: volume and pan, with a CV input that modulates the volume (swells, tremolo, gating).
// Gain multiplier = 1 + Depth * CV, limited to 0..2: with nothing connected (CV = 0) the volume is
// unchanged, a CV of -1 closes the VCA, +1 doubles the level (+6 dB).
class GainVCANode : public DSPNode
{
public:
    GainVCANode()
    {
        pGain = &addParam ("gain", "Gain", -60, 12, 0, "dB");
        pPan = &addParam ("pan", "Pan", -1, 1, 0);
        pDepth = &addParam ("depth", "CV Depth", 0, 1, 1);
    }
    juce::String getTypeId() const override { return "gain_vca"; }
    juce::String getDisplayName() const override { return "Gain / VCA"; }
    int getNumCVIns() const override { return 1; }
    juce::String getCVInName (int) const override { return "Gain CV"; }

    void prepare (double sr, int) override { gain.reset (sr, 0.02); panL.reset (sr, 0.02); panR.reset (sr, 0.02); }
    void reset() override { snap = true; }

    void process (const ProcessIO& io) override
    {
        const int n = io.numSamples;
        const float tg = juce::Decibels::decibelsToGain (pGain->get(), -59.9f);
        const float angle = (pPan->get() + 1.0f) * juce::MathConstants<float>::pi * 0.25f;
        const float tl = std::cos (angle) * juce::MathConstants<float>::sqrt2;
        const float tr = std::sin (angle) * juce::MathConstants<float>::sqrt2;
        if (snap) { gain.setCurrentAndTargetValue (tg); panL.setCurrentAndTargetValue (tl); panR.setCurrentAndTargetValue (tr); snap = false; }
        else { gain.setTargetValue (tg); panL.setTargetValue (tl); panR.setTargetValue (tr); }
        const float depth = pDepth->get();
        const float* cv = io.cvIn[0];
        auto& in = io.audioIn[0]; auto& out = io.audioOut[0];
        for (int i = 0; i < n; ++i)
        {
            const float g = gain.getNextValue() * juce::jlimit (0.0f, 2.0f, 1.0f + depth * cv[i]);
            out.l[i] = in.l[i] * g * panL.getNextValue();
            out.r[i] = in.r[i] * g * panR.getNextValue();
        }
    }

private:
    NodeParam *pGain, *pPan, *pDepth;
    juce::SmoothedValue<float> gain, panL, panR;
    bool snap = true;
};

// Feedback: the only way to send sound back to an earlier point of the graph.
// It returns what it received one block earlier (plus a fixed extra delay), with a gain cap and a
// soft limiter, so a loop can never run away.
class FeedbackNode : public DSPNode
{
public:
    FeedbackNode()
    {
        pAmount = &addParam ("amount", "Amount", 0, 0.95f, 0.5f);
        pDelay = &addParam ("delay", "Extra Delay", 0, 500, 0, "ms");
        pTone = &addParam ("tone", "Tone", 200, 12000, 6000, "Hz");
        pTone->skewCentre = 2000.0f; pDelay->skewCentre = 100.0f;
    }
    juce::String getTypeId() const override { return "feedback"; }
    juce::String getDisplayName() const override { return "Feedback"; }
    bool isFeedback() const override { return true; }

    void prepare (double s, int maxBlock) override
    {
        sr = s;
        storeL.assign ((size_t) maxBlock, 0.0f); storeR.assign ((size_t) maxBlock, 0.0f);
        delay.prepare ((int) (sr * 0.5) + 2);
        stored = 0;
    }
    void reset() override { std::fill (storeL.begin(), storeL.end(), 0.0f); std::fill (storeR.begin(), storeR.end(), 0.0f); delay.reset(); toneL.reset(); toneR.reset(); stored = 0; }

    void process (const ProcessIO& io) override
    {
        const int n = io.numSamples;
        const float amt = pAmount->get();
        const int d = (int) (pDelay->get() * 0.001 * sr);
        const float g = SVF::gFor (pTone->get(), sr);
        auto& out = io.audioOut[0];
        for (int i = 0; i < n; ++i)
        {
            float l = i < stored ? storeL[(size_t) i] : 0.0f, r = i < stored ? storeR[(size_t) i] : 0.0f;
            delay.process (l, r, d);
            toneL.process (l, g, 1.414f); toneR.process (r, g, 1.414f);
            out.l[i] = softLimit (toneL.lp * amt, 1.0f);
            out.r[i] = softLimit (toneR.lp * amt, 1.0f);
        }
    }

    void capture (const StereoIn& in, int n) override
    {
        std::copy (in.l, in.l + n, storeL.begin());
        std::copy (in.r, in.r + n, storeR.begin());
        stored = n;
    }

private:
    NodeParam *pAmount, *pDelay, *pTone;
    double sr = 48000.0;
    std::vector<float> storeL, storeR;
    int stored = 0;
    StereoDelay delay;
    SVF toneL, toneR;
};

} // namespace bp
