#pragma once
// Supa Fuzz (ported from SubNova SupaFuzz, FX.h): two clipping stages and a passive LP/HP tone
// stack with a mid scoop, in the spirit of three-transistor vintage fuzzes. Blend keeps the clean
// low end under the fuzz. New in Bipolar:
//  - Bias: starves the second stage. Low = smooth and full; high = gated, sputtering, notes
//    break up as they decay (the "dying battery" character), useful for doom / industrial.
//  - Dynamics: attack sensitivity (see DSP/Drive.h).
// Runs 4x oversampled (clean blend included).
#include "Engine/DSPNode.h"
#include "DSP/Drive.h"

namespace bp
{

class SupaFuzzNode : public DSPNode
{
public:
    SupaFuzzNode()
    {
        pSustain = &addParam ("sustain", "Sustain", 0, 100, 60, "%");
        pTone = &addParam ("tone", "Tone", 0, 100, 50, "%");
        pBias = &addParam ("bias", "Bias", 0, 100, 0, "%");
        pDynamics = &addParam ("dynamics", "Dynamics", 0, 100, 50, "%");
        pBlend = &addParam ("blend", "Blend", 0, 100, 70, "%");
        pLevel = &addParam ("level", "Level", -24, 12, 0, "dB");
    }
    juce::String getTypeId() const override { return "supa_fuzz"; }
    juce::String getDisplayName() const override { return "Supa Fuzz"; }

    void prepare (double s, int maxBlock) override
    {
        sr = s; osr = sr * Oversampler4x::factor;
        os.prepare (maxBlock);
        dyn.prepare (osr);
        aHpIn = onePoleCoef (90.0f, osr); aLp1 = onePoleCoef (4500.0f, osr); aLp2 = onePoleCoef (3800.0f, osr);
        aHp2 = onePoleCoef (120.0f, osr); aTlp = onePoleCoef (420.0f, osr); aThp = onePoleCoef (1150.0f, osr);
        aDc = onePoleCoef (15.0f, osr);
    }
    void reset() override
    {
        os.reset(); dyn.reset();
        for (auto& c : st) c = {};
        for (auto& g : smooth) g.snap();
    }

    void process (const ProcessIO& io) override
    {
        const int n = io.numSamples;
        auto up = os.up (io.audioIn[0], n);
        const int on = (int) up.getNumSamples();

        dyn.setAmount (pDynamics->get() * 0.01f, 1.5f);
        const float tone = pTone->get() * 0.01f;
        const float bias = pBias->get() * 0.01f;
        // the scooped tone stack loses ~8 dB; mid tone loses most, compensate a little
        const float makeup = 0.55f * (1.0f + 0.6f * (1.0f - std::abs (2.0f * tone - 1.0f)));
        const float off1 = 0.05f + 0.45f * bias;                  // stage 1 asymmetry
        const float dead = 0.35f * bias * bias;                   // stage 2 starvation (gating)
        const float biasMakeup = 1.0f + 1.5f * bias * bias;
        const float c1 = softClip (off1), c2 = softClip (-0.03f);

        const float incG1 = smooth[0].begin (juce::Decibels::decibelsToGain (8.0f + 34.0f * pSustain->get() * 0.01f), on);
        const float incBl = smooth[1].begin (pBlend->get() * 0.01f, on);
        const float incLv = smooth[2].begin (juce::Decibels::decibelsToGain (pLevel->get()) * makeup * biasMakeup, on);
        const float g2 = juce::Decibels::decibelsToGain (18.0f);

        float* x[2] = { up.getChannelPointer (0), up.getChannelPointer (1) };
        for (int i = 0; i < on; ++i)
        {
            const float g = dyn.gain (juce::jmax (std::abs (x[0][i]), std::abs (x[1][i])));
            smooth[0].current += incG1; smooth[1].current += incBl; smooth[2].current += incLv;
            const float g1 = smooth[0].current * g, blend = smooth[1].current, level = smooth[2].current;
            for (int c = 0; c < 2; ++c)
            {
                auto& s = st[c];
                const float dry = x[c][i];
                float v = dry - s.hpIn.process (dry, aHpIn);                  // input coupling
                v = softClip (v * g1 + off1) - c1;                             // stage 1
                v = s.lp1.process (v, aLp1);
                v = v - s.hp2.process (v, aHp2);
                if (dead > 0.0f) v = v > dead ? v - dead : (v < -dead ? v + dead : 0.0f);
                v = softClip (v * g2 - 0.03f) - c2;                            // stage 2
                v = s.lp2.process (v, aLp2);
                const float lo = s.toneLp.process (v, aTlp);                   // tone stack
                const float hi = v - s.toneHp.process (v, aThp);
                float wet = (1.0f - tone) * lo * 1.6f + tone * hi * 5.5f;
                wet = wet - s.dc.process (wet, aDc);
                x[c][i] = dry * (1.0f - blend) + wet * level * blend;
            }
        }
        os.down (io.audioOut[0].l, io.audioOut[0].r, n);
    }

private:
    struct LP { float z = 0.0f; float process (float v, float a) { z += a * (v - z); return z; } };
    struct State { LP hpIn, lp1, hp2, lp2, toneLp, toneHp, dc; };

    NodeParam *pSustain, *pTone, *pBias, *pDynamics, *pBlend, *pLevel;
    double sr = 48000.0, osr = 192000.0;
    Oversampler4x os;
    DriveDynamics dyn;
    State st[2];
    BlockGain smooth[3];
    float aHpIn = 0, aLp1 = 0, aLp2 = 0, aHp2 = 0, aTlp = 0, aThp = 0, aDc = 0;
};

} // namespace bp
