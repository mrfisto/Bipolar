#pragma once
// Alpha·Omega: modern bass distortion with two characters blended by one control.
//   Alpha = smooth and compressed: a mid-forward pre-emphasis into two asymmetric soft stages,
//           thick and "round" even at high gain.
//   Omega = aggressive and open: a brighter pre-emphasis into a hard knee with a rectified layer,
//           more upper harmonics and attack.
// In front of both: a tight low cut (the distortion never gets the deep lows, so it stays
// defined on low tunings), Growl (low shelf) and Bite (upper-mid peak) to shape what distorts.
// Blend mixes the full clean bass back in; Bass / Mid / Treble shape the final sound.
// The distortion runs 4x oversampled (clean blend included); the tone controls run after it.
#include "Engine/DSPNode.h"
#include "DSP/Biquad.h"
#include "DSP/Drive.h"

namespace bp
{

class AlphaOmegaNode : public DSPNode
{
public:
    AlphaOmegaNode()
    {
        pDrive = &addParam ("drive", "Drive", 0, 100, 50, "%");
        pChar = &addParam ("character", "Alpha/Omega", 0, 100, 50, "%");
        pDynamics = &addParam ("dynamics", "Dynamics", 0, 100, 50, "%");
        pGrowl = &addParam ("growl", "Growl", -12, 12, 0, "dB");
        pBite = &addParam ("bite", "Bite", -12, 12, 0, "dB");
        pBlend = &addParam ("blend", "Blend", 0, 100, 60, "%");
        pBass = &addParam ("bass", "Bass", -12, 12, 0, "dB");
        pMid = &addParam ("mid", "Mid", -12, 12, 0, "dB");
        pMidF = &addParam ("midf", "Mid Freq", 250, 3000, 800, "Hz");
        pTreble = &addParam ("treble", "Treble", -12, 12, 0, "dB");
        pLevel = &addParam ("level", "Level", -24, 12, 0, "dB");
        pMidF->skewCentre = 800.0f;
    }
    juce::String getTypeId() const override { return "alpha_omega"; }
    juce::String getDisplayName() const override { return juce::String (juce::CharPointer_UTF8 ("Alpha\xc2\xb7Omega")); }

    void prepare (double s, int maxBlock) override
    {
        sr = s; osr = sr * Oversampler4x::factor;
        os.prepare (maxBlock);
        dyn.prepare (osr);
        tight.l.setHighPass (osr, 70.0f, 0.7071f); tight.copyCoefficients();
        alphaEmph.l.setPeak (osr, 700.0f, 0.7f, 5.0f); alphaEmph.copyCoefficients();
        omegaEmph.l.setHighShelf (osr, 1500.0f, 0.7f, 6.0f); omegaEmph.copyCoefficients();
        alphaLp.l.setLowPass (osr, 6000.0f, 0.7071f); alphaLp.copyCoefficients();
        omegaLp.l.setLowPass (osr, 9500.0f, 0.7071f); omegaLp.copyCoefficients();
        for (auto& d : dc) d.prepare (osr, 15.0f);
        osGlide = 1.0f - std::exp (-32.0f / (float) (sr * 0.03));
    }
    void reset() override
    {
        os.reset(); dyn.reset();
        for (auto* b : { &tight, &alphaEmph, &omegaEmph, &alphaLp, &omegaLp, &growl, &bite, &bass, &mid, &treble }) b->reset();
        for (auto& d : dc) d.reset();
        for (auto& g : glides) g.snap();
        for (auto& g : smooth) g.snap();
    }

    void process (const ProcessIO& io) override
    {
        const int n = io.numSamples;
        auto up = os.up (io.audioIn[0], n);
        const int on = (int) up.getNumSamples();
        float* x[2] = { up.getChannelPointer (0), up.getChannelPointer (1) };

        dyn.setAmount (pDynamics->get() * 0.01f);
        const float d = pDrive->get() * 0.01f;
        const float incDrive = smooth[0].begin (juce::Decibels::decibelsToGain (40.0f * d), on);
        const float incChar = smooth[1].begin (pChar->get() * 0.01f, on);
        const float incBlend = smooth[2].begin (pBlend->get() * 0.01f, on);
        const float incLevel = smooth[3].begin (juce::Decibels::decibelsToGain (pLevel->get()) * 0.7f, on);
        const float t1 = std::tanh (0.15f), t2 = std::tanh (0.1f);

        // --- distortion, oversampled ---
        const float preTargets[2] = { pGrowl->get(), pBite->get() };
        const int sub = 32 * Oversampler4x::factor;
        for (int start = 0; start < on; start += sub)
        {
            const int m = juce::jmin (sub, on - start);
            if (glides[0].step (preTargets[0], osGlide)) { growl.l.setLowShelf (osr, 120.0f, 0.7071f, glides[0].current); growl.copyCoefficients(); }
            if (glides[1].step (preTargets[1], osGlide)) { bite.l.setPeak (osr, 1600.0f, 0.8f, glides[1].current); bite.copyCoefficients(); }
            for (int i = start; i < start + m; ++i)
            {
                const float g = dyn.gain (juce::jmax (std::abs (x[0][i]), std::abs (x[1][i])));
                smooth[0].current += incDrive; smooth[1].current += incChar;
                smooth[2].current += incBlend; smooth[3].current += incLevel;
                const float drive = smooth[0].current * g, ch = smooth[1].current;
                const float blend = smooth[2].current, level = smooth[3].current;
                for (int c = 0; c < 2; ++c)
                {
                    auto pick = [c] (StereoBiquad& b) -> Biquad& { return c == 0 ? b.l : b.r; };
                    const float dry = x[c][i];
                    const float pre = pick (bite).process (pick (growl).process (pick (tight).process (dry))) * drive;
                    // Alpha: two asymmetric soft stages, mid-forward
                    float a = pick (alphaEmph).process (pre);
                    a = std::tanh (a + 0.15f) - t1;
                    a = std::tanh (1.6f * a + 0.1f) - t2;
                    a = pick (alphaLp).process (a);
                    // Omega: bright hard knee with a rectified layer
                    float o = pick (omegaEmph).process (pre);
                    o = knee4 (1.8f * o);
                    o = juce::jlimit (-0.9f, 0.9f, o + 0.12f * std::abs (o));
                    o = pick (omegaLp).process (o);
                    const float wet = dc[c].process ((1.0f - ch) * a * 1.15f + ch * o);
                    x[c][i] = dry * (1.0f - blend) + wet * level * blend;
                }
            }
        }
        auto& out = io.audioOut[0];
        os.down (out.l, out.r, n);

        // --- tone controls, base rate ---
        const float toneTargets[4] = { pBass->get(), pMid->get(), pMidF->get(), pTreble->get() };
        for (int start = 0; start < n; start += 32)
        {
            const int m = juce::jmin (32, n - start);
            bool c[4];
            for (int k = 0; k < 4; ++k) c[k] = glides[2 + k].step (toneTargets[k], osGlide);
            if (c[0]) { bass.l.setLowShelf (sr, 100.0f, 0.7f, glides[2].current); bass.copyCoefficients(); }
            if (c[1] || c[2]) { mid.l.setPeak (sr, glides[4].current, 0.8f, glides[3].current); mid.copyCoefficients(); }
            if (c[3]) { treble.l.setHighShelf (sr, juce::jmin (3500.0f, (float) sr * 0.4f), 0.7f, glides[5].current); treble.copyCoefficients(); }
            for (int i = start; i < start + m; ++i)
            {
                out.l[i] = treble.l.process (mid.l.process (bass.l.process (out.l[i])));
                out.r[i] = treble.r.process (mid.r.process (bass.r.process (out.r[i])));
            }
        }
    }

private:
    NodeParam *pDrive, *pChar, *pDynamics, *pGrowl, *pBite, *pBlend, *pBass, *pMid, *pMidF, *pTreble, *pLevel;
    double sr = 48000.0, osr = 192000.0;
    Oversampler4x os;
    DriveDynamics dyn;
    StereoBiquad tight, alphaEmph, omegaEmph, alphaLp, omegaLp, growl, bite, bass, mid, treble;
    DCBlock dc[2];
    Glide glides[6];
    BlockGain smooth[4];
    float osGlide = 0.5f;
};

} // namespace bp
