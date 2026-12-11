#pragma once
// Clean DI & Phase Mixer: the clean "anchor" of a parallel rig.
// Level, polarity (phase) invert and a manual time alignment (0..5 ms) so that a clean branch can be
// lined up with a processed branch before they are summed (e.g. an amp/cab path that sounds "thin"
// when blended usually needs the clean side flipped or nudged by a fraction of a millisecond).
// Optional low cut to keep only the solid low end as anchor.
#include "Engine/DSPNode.h"
#include "DSP/Basics.h"

namespace bp
{

class CleanDINode : public DSPNode
{
public:
    CleanDINode()
    {
        pLevel = &addParam ("level", "Level", -60, 12, 0, "dB");
        pPhase = &addParam ("phase", "Phase Invert", 0, 1, 0, {}, true);
        pAlign = &addParam ("align", "Align", 0, 5, 0, "ms");
        pLowCut = &addParam ("lowcut", "Low Cut", 10, 300, 10, "Hz"); // 10 Hz = off
        pHighCut = &addParam ("highcut", "High Cut", 500, 20000, 20000, "Hz"); // 20 kHz = off
        pLowCut->skewCentre = 60.0f; pHighCut->skewCentre = 4000.0f;
    }
    juce::String getTypeId() const override { return "clean_di"; }
    juce::String getDisplayName() const override { return "Clean DI"; }

    void prepare (double s, int) override
    {
        sr = s;
        delay.prepare ((int) std::ceil (sr * 0.005) + 4);
        gain.reset (sr, 0.02);
        alignSm.reset (sr, 0.05);
    }
    void reset() override
    {
        delay.reset();
        for (auto* f : { &hpL, &hpR, &lpL, &lpR }) f->reset();
        snap = true;
    }

    void process (const ProcessIO& io) override
    {
        const int n = io.numSamples;
        float g = juce::Decibels::decibelsToGain (pLevel->get(), -59.9f);
        if (pPhase->get() > 0.5f) g = -g;
        const float alignSamples = pAlign->get() * 0.001f * (float) sr;
        if (snap) { gain.setCurrentAndTargetValue (g); alignSm.setCurrentAndTargetValue (alignSamples); snap = false; }
        else { gain.setTargetValue (g); alignSm.setTargetValue (alignSamples); }

        const float lc = pLowCut->get(), hc = pHighCut->get();
        const bool useLow = lc > 10.5f, useHigh = hc < 19900.0f;
        const float gl = SVF::gFor (lc, sr), gh = SVF::gFor (hc, sr);
        auto& in = io.audioIn[0]; auto& out = io.audioOut[0];
        for (int i = 0; i < n; ++i)
        {
            float l = in.l[i], r = in.r[i];
            // Fractional delay (linear interpolation between two taps) so alignment moves smoothly.
            const float d = alignSm.getNextValue();
            const int di = (int) d; const float fr = d - (float) di;
            float l0 = l, r0 = r;
            delay.process (l0, r0, di);
            float l1 = 0, r1 = 0;
            delay.peek (l1, r1, di + 1);
            l = l0 + fr * (l1 - l0); r = r0 + fr * (r1 - r0);
            if (useLow) { hpL.process (l, gl, 1.414f); hpR.process (r, gl, 1.414f); l = hpL.hp; r = hpR.hp; }
            if (useHigh) { lpL.process (l, gh, 1.414f); lpR.process (r, gh, 1.414f); l = lpL.lp; r = lpR.lp; }
            const float gg = gain.getNextValue();
            out.l[i] = l * gg; out.r[i] = r * gg;
        }
    }

private:
    NodeParam *pLevel, *pPhase, *pAlign, *pLowCut, *pHighCut;
    double sr = 48000.0;
    StereoDelay delay;
    SVF hpL, hpR, lpL, lpR;
    juce::SmoothedValue<float> gain, alignSm;
    bool snap = true;
};

} // namespace bp
