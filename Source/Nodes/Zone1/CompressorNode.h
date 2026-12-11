#pragma once
// Studio Bass Compressor (ported from SubNova BassCompressor, FX.h).
// One "Squash" control moves threshold and ratio together (gentle 2:1 -> heavy 10:1, soft 6 dB
// knee) with automatic make-up gain; Attack lets the pick transient through; Blend gives
// parallel ("New York") compression. Stereo-linked peak detection, zero latency.
// CV output: gain reduction, 0 = none, 1 = 24 dB or more (e.g. to duck another branch).
#include "Engine/DSPNode.h"

namespace bp
{

class CompressorNode : public DSPNode
{
public:
    CompressorNode()
    {
        pSquash = &addParam ("squash", "Squash", 0, 100, 40, "%");
        pAttack = &addParam ("attack", "Attack", 0.5f, 80, 10, "ms");
        pRelease = &addParam ("release", "Release", 30, 1000, 180, "ms");
        pBlend = &addParam ("blend", "Blend", 0, 100, 100, "%");
        pLevel = &addParam ("level", "Level", -12, 12, 0, "dB");
        pAttack->skewCentre = 10.0f; pRelease->skewCentre = 200.0f;
    }
    juce::String getTypeId() const override { return "compressor"; }
    juce::String getDisplayName() const override { return "Compressor"; }
    int getNumCVOuts() const override { return 1; }
    juce::String getCVOutName (int) const override { return "Gain red."; }

    void prepare (double s, int) override
    {
        sr = s;
        makeup.reset (sr, 0.03); blend.reset (sr, 0.03);
    }
    void reset() override { env = 0.0f; snap = true; }

    // Latest gain reduction in dB (for meters / tests).
    std::atomic<float> gainReductionDb { 0.0f };

    void process (const ProcessIO& io) override
    {
        const float squash = pSquash->get() * 0.01f;
        const float thr = -40.0f * squash;
        const float ratio = 2.0f + 8.0f * squash;
        const float slope = 1.0f - 1.0f / ratio;
        const float knee = 6.0f;
        const float mk = juce::Decibels::decibelsToGain (-thr * slope * 0.4f + pLevel->get());
        const float bl = pBlend->get() * 0.01f;
        if (snap) { makeup.setCurrentAndTargetValue (mk); blend.setCurrentAndTargetValue (bl); snap = false; }
        else { makeup.setTargetValue (mk); blend.setTargetValue (bl); }
        const float att = std::exp (-1.0f / (float) (sr * pAttack->get() * 0.001));
        const float rel = std::exp (-1.0f / (float) (sr * pRelease->get() * 0.001));

        auto& in = io.audioIn[0]; auto& out = io.audioOut[0];
        float* cv = io.cvOut[0];
        for (int i = 0; i < io.numSamples; ++i)
        {
            const float l = in.l[i], r = in.r[i];
            const float xdb = juce::Decibels::gainToDecibels (juce::jmax (std::abs (l), std::abs (r)), -100.0f);
            float over = xdb - thr, gr;
            if (over <= -knee * 0.5f) gr = 0.0f;
            else if (over >= knee * 0.5f) gr = over * slope;
            else { over += knee * 0.5f; gr = slope * over * over / (2.0f * knee); }
            env = gr + (gr > env ? att : rel) * (env - gr);
            const float g = juce::Decibels::decibelsToGain (-env) * makeup.getNextValue();
            const float b = blend.getNextValue();
            const float gg = (1.0f - b) + b * g;
            out.l[i] = l * gg; out.r[i] = r * gg;
            cv[i] = juce::jmin (1.0f, env / 24.0f);
        }
        gainReductionDb.store (env, std::memory_order_relaxed);
    }

private:
    NodeParam *pSquash, *pAttack, *pRelease, *pBlend, *pLevel;
    double sr = 48000.0;
    float env = 0.0f;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> makeup;
    juce::SmoothedValue<float> blend;
    bool snap = true;
};

} // namespace bp
