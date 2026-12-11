#pragma once
// 5-Band Bass EQ: Bass (low shelf 90 Hz), Low Mid and High Mid (peaks with movable frequency),
// Treble (high shelf 5 kHz), High Cut (24 dB/oct low-pass, off at 20 kHz) and output Level.
// The frequency/gain values glide and the coefficients are recomputed every 32 samples while a
// knob moves, so sweeping is smooth (no zipper noise) and nothing is allocated.
#include "Engine/DSPNode.h"
#include "DSP/Biquad.h"

namespace bp
{

class BassEQNode : public DSPNode
{
public:
    BassEQNode()
    {
        pBass = &addParam ("bass", "Bass", -12, 12, 0, "dB");
        pLoMid = &addParam ("lomid", "Low Mid", -12, 12, 0, "dB");
        pLoMidF = &addParam ("lomidf", "Lo Mid Freq", 150, 1000, 450, "Hz");
        pHiMid = &addParam ("himid", "High Mid", -12, 12, 0, "dB");
        pHiMidF = &addParam ("himidf", "Hi Mid Freq", 800, 5000, 1800, "Hz");
        pTreble = &addParam ("treble", "Treble", -12, 12, 0, "dB");
        pHighCut = &addParam ("highcut", "High Cut", 2000, 20000, 20000, "Hz");
        pLevel = &addParam ("level", "Level", -12, 12, 0, "dB");
        pLoMidF->skewCentre = 400.0f; pHiMidF->skewCentre = 1800.0f; pHighCut->skewCentre = 6000.0f;
    }
    juce::String getTypeId() const override { return "bass_eq"; }
    juce::String getDisplayName() const override { return "5-Band EQ"; }

    void prepare (double s, int) override
    {
        sr = s;
        glideCoef = 1.0f - std::exp (-32.0f / (float) (sr * 0.03));   // ~30 ms per sub-block step
        level.reset (sr, 0.03);
    }
    void reset() override
    {
        for (auto& b : bands) b.reset();
        for (auto& g : glides) g.snap();
        snap = true;
    }

    void process (const ProcessIO& io) override
    {
        auto& in = io.audioIn[0]; auto& out = io.audioOut[0];
        const float lv = juce::Decibels::decibelsToGain (pLevel->get());
        if (snap) { level.setCurrentAndTargetValue (lv); snap = false; } else level.setTargetValue (lv);
        const float targets[numGlides] = { pBass->get(), pLoMid->get(), pLoMidF->get(), pHiMid->get(), pHiMidF->get(),
                                           pTreble->get(), pHighCut->get() };
        for (int start = 0; start < io.numSamples; start += 32)
        {
            const int n = juce::jmin (32, io.numSamples - start);
            bool changed[numGlides];
            for (int k = 0; k < numGlides; ++k) changed[k] = glides[k].step (targets[k], glideCoef);
            updateCoefficients (changed);
            const bool useCut = glides[6].current < 19900.0f;
            for (int i = start; i < start + n; ++i)
            {
                float l = in.l[i], r = in.r[i];
                for (int b = 0; b < 4; ++b) { l = bands[b].l.process (l); r = bands[b].r.process (r); }
                if (useCut) for (int b = 4; b < 6; ++b) { l = bands[b].l.process (l); r = bands[b].r.process (r); }
                const float g = level.getNextValue();
                out.l[i] = l * g; out.r[i] = r * g;
            }
        }
    }

    // Response of the four tone bands + high cut at frequency f (tests, future UI curve).
    float responseDb (float f) const
    {
        float db = 0.0f;
        for (int b = 0; b < 4; ++b) db += bands[b].l.magnitudeDb (sr, f);
        if (glides[6].current < 19900.0f) for (int b = 4; b < 6; ++b) db += bands[b].l.magnitudeDb (sr, f);
        return db;
    }

private:
    static constexpr int numGlides = 7;

    void updateCoefficients (const bool* c)
    {
        if (c[0]) { bands[0].l.setLowShelf (sr, 90.0f, 0.7f, glides[0].current); bands[0].copyCoefficients(); }
        if (c[1] || c[2]) { bands[1].l.setPeak (sr, glides[2].current, 0.9f, glides[1].current); bands[1].copyCoefficients(); }
        if (c[3] || c[4]) { bands[2].l.setPeak (sr, glides[4].current, 0.9f, glides[3].current); bands[2].copyCoefficients(); }
        if (c[5]) { bands[3].l.setHighShelf (sr, juce::jmin (5000.0f, (float) sr * 0.4f), 0.7f, glides[5].current); bands[3].copyCoefficients(); }
        if (c[6])   // 24 dB/oct Butterworth
        {
            bands[4].l.setLowPass (sr, glides[6].current, 0.5412f); bands[4].copyCoefficients();
            bands[5].l.setLowPass (sr, glides[6].current, 1.3066f); bands[5].copyCoefficients();
        }
    }

    NodeParam *pBass, *pLoMid, *pLoMidF, *pHiMid, *pHiMidF, *pTreble, *pHighCut, *pLevel;
    double sr = 48000.0;
    float glideCoef = 0.5f;
    StereoBiquad bands[6];
    Glide glides[numGlides];
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> level;
    bool snap = true;
};

} // namespace bp
