#pragma once
// Triband Drive: SubNova's signature distortion (ported from SubNova MidDrive + its 3-band split).
// The signal is split in three bands: the lows stay clean (tight, full low end), the mids go
// through the mid drive (Tube / Grind / Fuzz) with Grunt (low-mid shelf) and Attack (presence
// shelf) in front of it, the highs get their own hard/soft shaper and a Fizz low-pass.
// The whole node runs 4x oversampled, split included, so the bands sum back phase-coherent.
// Dynamics controls how much picking strength changes the distortion (see DSP/Drive.h).
#include "Engine/DSPNode.h"
#include "DSP/Biquad.h"
#include "DSP/Drive.h"

namespace bp
{

class TribandDriveNode : public DSPNode
{
public:
    TribandDriveNode()
    {
        pDrive = &addParam ("drive", "Drive", 0, 100, 45, "%");
        pType = &addParam ("type", "Type", 0, 2, 0);
        pDynamics = &addParam ("dynamics", "Dynamics", 0, 100, 50, "%");
        pGrunt = &addParam ("grunt", "Grunt", -9, 9, 0, "dB");
        pAttack = &addParam ("attack", "Attack", -9, 9, 0, "dB");
        pHighDrive = &addParam ("hidrive", "High Drive", 0, 100, 55, "%");
        pFizz = &addParam ("fizz", "Fizz", 2000, 16000, 7000, "Hz");
        pLowX = &addParam ("lowx", "Low X", 60, 400, 150, "Hz");
        pHighX = &addParam ("highx", "High X", 600, 4000, 1500, "Hz");
        pLowLvl = &addParam ("lowlvl", "Low Level", -36, 12, 0, "dB");
        pMidLvl = &addParam ("midlvl", "Mid Level", -36, 12, -8, "dB");
        pHighLvl = &addParam ("highlvl", "High Level", -36, 12, -10, "dB");
        pType->choices = { "Tube", "Grind", "Fuzz" };
        pFizz->skewCentre = 6000.0f; pLowX->skewCentre = 150.0f; pHighX->skewCentre = 1500.0f;
    }
    juce::String getTypeId() const override { return "triband_drive"; }
    juce::String getDisplayName() const override { return "Triband Drive"; }

    void prepare (double s, int maxBlock) override
    {
        sr = s; osr = sr * Oversampler4x::factor;
        os.prepare (maxBlock);
        juce::dsp::ProcessSpec spec { osr, (juce::uint32) (maxBlock * Oversampler4x::factor), 2 };
        for (auto* f : { &lp1, &hp1, &lp2, &hp2, &ap2 }) f->prepare (spec);
        lp1.setType (juce::dsp::LinkwitzRileyFilterType::lowpass);
        hp1.setType (juce::dsp::LinkwitzRileyFilterType::highpass);
        lp2.setType (juce::dsp::LinkwitzRileyFilterType::lowpass);
        hp2.setType (juce::dsp::LinkwitzRileyFilterType::highpass);
        ap2.setType (juce::dsp::LinkwitzRileyFilterType::allpass);
        mid.prepare (osr);
        dyn.prepare (osr);
        for (auto& d : dc) d.prepare (osr, 10.0f);
        glideCoef = 1.0f - std::exp (-32.0f / (float) (sr * 0.03));
    }
    void reset() override
    {
        os.reset();
        for (auto* f : { &lp1, &hp1, &lp2, &hp2, &ap2 }) f->reset();
        mid.reset(); dyn.reset();
        for (auto& d : dc) d.reset();
        for (auto* b : { &grunt, &attack, &fizz }) b->reset();
        for (auto& g : glides) g.snap();
        for (auto& g : levels) g.snap();
    }

    void process (const ProcessIO& io) override
    {
        const int n = io.numSamples;
        auto up = os.up (io.audioIn[0], n);
        const int on = (int) up.getNumSamples();
        float* L = up.getChannelPointer (0);
        float* R = up.getChannelPointer (1);

        const float lowX = pLowX->get();
        const float highX = juce::jmax (lowX * 2.0f, pHighX->get());
        lp1.setCutoffFrequency (lowX); hp1.setCutoffFrequency (lowX);
        lp2.setCutoffFrequency (highX); hp2.setCutoffFrequency (highX); ap2.setCutoffFrequency (highX);

        const float drive01 = pDrive->get() * 0.01f;
        mid.setup (juce::roundToInt (pType->get()), drive01);
        const float hd = pHighDrive->get() * 0.01f;
        const float highDrive = 1.0f + 120.0f * hd * hd;
        dyn.setAmount (pDynamics->get() * 0.01f);

        auto db = [] (NodeParam* p) { return juce::Decibels::decibelsToGain (p->get(), -35.9f); };
        const float incLo = levels[0].begin (db (pLowLvl), on), incMi = levels[1].begin (db (pMidLvl), on),
                    incHi = levels[2].begin (db (pHighLvl), on);
        const float targets[3] = { pGrunt->get(), pAttack->get(), pFizz->get() };

        const int sub = 32 * Oversampler4x::factor;
        for (int start = 0; start < on; start += sub)
        {
            const int m = juce::jmin (sub, on - start);
            if (glides[0].step (targets[0], glideCoef)) { grunt.l.setLowShelf (osr, 150.0f, 0.7071f, glides[0].current); grunt.copyCoefficients(); }
            if (glides[1].step (targets[1], glideCoef)) { attack.l.setHighShelf (osr, 1200.0f, 0.7071f, glides[1].current); attack.copyCoefficients(); }
            if (glides[2].step (targets[2], glideCoef)) { fizz.l.setLowPass (osr, glides[2].current, 0.7071f); fizz.copyCoefficients(); }

            for (int i = start; i < start + m; ++i)
            {
                const float g = dyn.gain (juce::jmax (std::abs (L[i]), std::abs (R[i])));
                levels[0].current += incLo; levels[1].current += incMi; levels[2].current += incHi;
                for (int ch = 0; ch < 2; ++ch)
                {
                    float* x = ch == 0 ? L : R;
                    Biquad& gr = ch == 0 ? grunt.l : grunt.r;
                    Biquad& at = ch == 0 ? attack.l : attack.r;
                    Biquad& fz = ch == 0 ? fizz.l : fizz.r;
                    const float v = x[i];
                    const float lo = ap2.processSample (ch, lp1.processSample (ch, v));
                    const float rest = hp1.processSample (ch, v);
                    float mi = lp2.processSample (ch, rest);
                    float hi = hp2.processSample (ch, rest);
                    mi = dc[ch].process (mid.process (ch, at.process (gr.process (mi)) * g));
                    hi = dc[2 + ch].process (fz.process (shapeHigh (hi * g, highDrive)));
                    x[i] = lo * levels[0].current + mi * levels[1].current + hi * levels[2].current;
                }
            }
        }
        os.down (io.audioOut[0].l, io.audioOut[0].r, n);
    }

private:
    NodeParam *pDrive, *pType, *pDynamics, *pGrunt, *pAttack, *pHighDrive, *pFizz, *pLowX, *pHighX, *pLowLvl, *pMidLvl, *pHighLvl;
    double sr = 48000.0, osr = 192000.0;
    Oversampler4x os;
    juce::dsp::LinkwitzRileyFilter<float> lp1, hp1, lp2, hp2, ap2;
    MidDrive mid;
    DriveDynamics dyn;
    DCBlock dc[4];
    StereoBiquad grunt, attack, fizz;
    Glide glides[3];
    BlockGain levels[3];
    float glideCoef = 0.5f;
};

} // namespace bp
