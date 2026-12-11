#pragma once
// Shared building blocks for the drive / amp nodes:
//  - Oversampler4x: 4x polyphase IIR oversampling (minimum-phase style, a few samples of group
//    delay, reported as 0 latency like SubNova). Each drive node runs its whole signal path,
//    clean blend included, inside the oversampled domain, so the clean and driven parts go
//    through the same filters and stay phase-aligned.
//  - DriveDynamics: the "Dynamics" (attack sensitivity) control every drive has.
//  - Waveshapers and the three mid drive types ported from SubNova (Source/Amp.h, DSP.h).
#include <juce_dsp/juce_dsp.h>
#include "Engine/DSPNode.h"
#include <cmath>
#include <memory>

namespace bp
{

class Oversampler4x
{
public:
    static constexpr int factor = 4;

    void prepare (int maxBlock)
    {
        using OS = juce::dsp::Oversampling<float>;
        os = std::make_unique<OS> (2, 2, OS::filterHalfBandPolyphaseIIR, true, false);
        os->initProcessing ((size_t) maxBlock);
    }
    void reset() { if (os) os->reset(); }

    juce::dsp::AudioBlock<float> up (const StereoIn& in, int n)
    {
        const float* ch[2] = { in.l, in.r };
        return os->processSamplesUp (juce::dsp::AudioBlock<const float> (ch, 2, (size_t) n));
    }
    juce::dsp::AudioBlock<float> up (const float* l, const float* r, int n) { return up (StereoIn { l, r }, n); }

    void down (float* l, float* r, int n)
    {
        float* ch[2] = { l, r };
        juce::dsp::AudioBlock<float> b (ch, 2, (size_t) n);
        os->processSamplesDown (b);
    }

private:
    std::unique_ptr<juce::dsp::Oversampling<float>> os;
};

// Dynamics (attack sensitivity), applied to the signal that feeds a distortion stage:
//   0   = levelled input: soft and hard notes hit the drive the same way (full-on, metal);
//   50  = natural: the drive reacts like a pedal;
//   100 = expanded: soft playing cleans up, digging in distorts much more.
// A stereo-linked envelope (2 ms attack, 120 ms release) drives a gain of (ref / env)^k.
struct DriveDynamics
{
    void prepare (double rate)
    {
        att = std::exp (-1.0f / (float) (rate * 0.002));
        rel = std::exp (-1.0f / (float) (rate * 0.120));
        env = 0.0f;
    }
    void reset() { env = 0.0f; }
    // expansion = exponent at 100: how much a soft touch cleans up (fuzzes need more than drives).
    void setAmount (float dyn01, float expansion = 0.6f)
    {
        k = dyn01 < 0.5f ? 0.8f * (1.0f - 2.0f * dyn01) : -expansion * (2.0f * dyn01 - 1.0f);
    }

    // Returns the gain for this sample frame (call once per frame with the louder channel).
    float gain (float absPeak)
    {
        env = absPeak + (absPeak > env ? att : rel) * (env - absPeak);
        if (std::abs (k) < 1.0e-4f) return 1.0f;
        const float e = juce::jmax (env, floorLevel);
        return juce::jlimit (minGain, maxGain, std::pow (refLevel / e, k));
    }

    static constexpr float refLevel = 0.2f, floorLevel = 0.01f, minGain = 0.03f, maxGain = 8.0f;
    float att = 0.99f, rel = 0.999f, env = 0.0f, k = 0.0f;
};

// One-pole DC/low cut followed by a one-pole top roll-off (SubNova PostFilter).
struct PostFilter
{
    float z = 0.0f, l = 0.0f;
    void reset() { z = l = 0.0f; }
    float process (float y, float ahp, float alp)
    {
        z += ahp * (y - z);
        y -= z;
        l += alp * (y - l);
        return l;
    }
};

inline float onePoleCoef (float fc, double rate) { return 1.0f - std::exp (-2.0f * juce::MathConstants<float>::pi * fc / (float) rate); }

// One-pole DC blocker (asymmetric clipping produces an offset).
struct DCBlock
{
    float z = 0.0f, a = 0.001f;
    void prepare (double rate, float fc = 10.0f) { a = onePoleCoef (fc, rate); z = 0.0f; }
    void reset() { z = 0.0f; }
    float process (float x) { z += a * (x - z); return x - z; }
};

inline float knee4 (float x) { return x / std::pow (1.0f + x * x * x * x, 0.25f); }
inline float softClip (float x) { return x / std::sqrt (1.0f + x * x); }

// High band shaper from SubNova (DSP.h shapeHigh): hard/soft mix, level-compensated.
inline float shapeHigh (float x, float drive)
{
    const float v = drive * x;
    const float hard = juce::jlimit (-1.0f, 1.0f, v * 0.8f);
    const float soft = (2.0f / juce::MathConstants<float>::pi) * std::atan (v * 1.5f);
    return (0.6f * hard + 0.4f * soft) / std::sqrt (1.0f + 0.1f * drive);
}

// Mid band drive (SubNova MidDrive): Tube (3 asymmetric stages), Grind (soft stage into an
// op-amp-style hard knee), Fuzz (asymmetric clipping plus a rectified layer).
// Runs at the oversampled rate.
class MidDrive
{
public:
    enum Type { Tube = 0, Grind = 1, Fuzz = 2 };

    void prepare (double oversampledRate) { osr = oversampledRate; reset(); }
    void reset() { for (auto& c : st) for (auto& f : c) f.reset(); }

    void setup (int type, float drive01)
    {
        t = juce::jlimit (0, 2, type);
        const float dB = drive01 * 45.0f;                      // up to 45 dB of gain
        g3 = juce::Decibels::decibelsToGain (dB / 3.0f);
        g2 = juce::Decibels::decibelsToGain (dB / 2.0f);
        ahp = onePoleCoef (40.0f, osr);
        alp = onePoleCoef (t == Fuzz ? 5000.0f : 7000.0f, osr);
        trim = t == Fuzz ? 0.9f : 1.0f;
    }

    float process (int ch, float v)
    {
        auto& s = st[ch & 1];
        switch (t)
        {
            case Tube:
                v = tube (s[0], v, g3, 0.20f);
                v = tube (s[1], v, g3, 0.15f);
                v = tube (s[2], v, g3, 0.10f);
                break;
            case Grind:
                v = tube (s[0], v, g2, 0.05f);
                v = s[1].process (knee4 (v * g2 * 0.8f), ahp, alp);
                break;
            default:
                v = tube (s[0], v, g2, 0.35f);
                v = juce::jlimit (-0.35f, 1.0f, v * g2);
                v = s[1].process (v + 0.3f * std::abs (v), ahp, alp);
                break;
        }
        return v * trim;
    }

private:
    float tube (PostFilter& f, float x, float g, float bias) const
    {
        return f.process (std::tanh (x * g + bias) - std::tanh (bias), ahp, alp);
    }

    double osr = 192000.0;
    int t = Tube;
    float g3 = 1, g2 = 1, ahp = 0.001f, alp = 0.2f, trim = 1;
    PostFilter st[2][3];
};

// Smoothed gain (linear ramp per block) that starts at its first target, no ramp from 0.
struct BlockGain
{
    float current = 0.0f;
    bool primed = false;
    // Fills nothing: returns the per-sample increment toward target over n samples.
    float begin (float target, int n)
    {
        if (! primed) { current = target; primed = true; }
        const float inc = (target - current) / (float) juce::jmax (1, n);
        return inc;
    }
    void snap() { primed = false; }
};

} // namespace bp
