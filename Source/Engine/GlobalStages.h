#pragma once
// Fixed stages around the graph.
// Input  (pre-graph):  Input Gain -> Noise Gate, plus the Tuner reading the signal after the gain.
// Output (post-graph): Output Level -> Slam (ported from SubNova) -> Soft Limiter at -0.5 dBFS.
#include "DSP/Basics.h"
#include <atomic>

namespace bp
{

class InputStage
{
public:
    void prepare (double s)
    {
        sr = s;
        gain.reset (sr, 0.02);
        env.set (sr, 0.3f, 30.0f);
        tuner.prepare (sr, 20.0f, 1200.0f);   // down to drop F#0 (23.1 Hz)
        tunerEvery = (int) (sr * 0.03);
        reset();
    }
    void reset()
    {
        env.env = 0.0f; gateGain = 1.0f; holdLeft = 0; tunerCount = 0;
        tuner.reset();
        tunerHz.store (0.0f);
        gain.setCurrentAndTargetValue (gain.getTargetValue());
    }

    // thresholdDb <= -96 disables the gate. tunerOn = false: no pitch analysis (saves CPU).
    void process (float* L, float* R, int n, float gainDb, float thresholdDb, float holdMs, float releaseMs, bool tunerOn = true)
    {
        gain.setTargetValue (juce::Decibels::decibelsToGain (gainDb));
        const bool gateOn = thresholdDb > -95.9f;
        const float thr = juce::Decibels::decibelsToGain (thresholdDb);
        const float thrClose = thr * 0.5f;                               // 6 dB hysteresis: no chatter
        const int holdSamples = (int) (holdMs * 0.001f * (float) sr);
        const float openStep = 1.0f / (float) (sr * 0.001);              // 1 ms opening: keeps the attack
        const float relCoef = std::exp (-1.0f / (float) (sr * juce::jmax (1.0f, releaseMs) * 0.001 / 4.6));
        for (int i = 0; i < n; ++i)
        {
            const float g = gain.getNextValue();
            L[i] *= g; R[i] *= g;
            const float mono = 0.5f * (L[i] + R[i]);
            if (tunerOn) tuner.push (mono);

            if (gateOn)
            {
                const float e = env.process (mono);
                if (e > thr) { open = true; holdLeft = holdSamples; }
                else if (e < thrClose) { if (holdLeft > 0) --holdLeft; else open = false; }
                gateGain = open ? juce::jmin (1.0f, gateGain + openStep) : gateGain * relCoef;
                L[i] *= gateGain; R[i] *= gateGain;
            }
            else gateGain = 1.0f;
        }

        if (! tunerOn) { tunerCount = 0; tunerHz.store (0.0f, std::memory_order_relaxed); return; }
        tunerCount += n;
        if (tunerCount >= tunerEvery)
        {
            tunerCount = 0;
            const float period = tuner.estimate();
            tunerHz.store (period > 0.0f ? (float) sr / period : 0.0f, std::memory_order_relaxed);
        }
    }

    std::atomic<float> tunerHz { 0.0f };          // 0 = no clear note (read by the UI)
    float getGateGain() const { return gateGain; }

private:
    double sr = 48000.0;
    juce::SmoothedValue<float> gain { 1.0f };
    EnvFollower env;
    PeriodDetector tuner;
    float gateGain = 1.0f;
    bool open = true;
    int holdLeft = 0, tunerEvery = 1440, tunerCount = 0;
};

class OutputStage
{
public:
    void prepare (double s)
    {
        sr = s;
        at = std::exp (-1.0f / (float) (sr * 0.002));
        rl = std::exp (-1.0f / (float) (sr * 0.060));
        level.reset (sr, 0.02);
        slamAmt.reset (sr, 0.05);
        reset();
    }
    void reset() { env = 0.0f; level.setCurrentAndTargetValue (level.getTargetValue()); slamAmt.setCurrentAndTargetValue (slamAmt.getTargetValue()); }

    // slam01: 0 = off. Peaks never exceed -0.5 dBFS.
    void process (float* L, float* R, int n, float levelDb, float slam01)
    {
        level.setTargetValue (juce::Decibels::decibelsToGain (levelDb, -95.0f));
        slamAmt.setTargetValue (juce::jlimit (0.0f, 1.0f, slam01));
        float peak = 0.0f, minG = 1.0f;
        for (int i = 0; i < n; ++i)
        {
            const float lv = level.getNextValue();
            float l = L[i] * lv, r = R[i] * lv;
            const float amt = slamAmt.getNextValue();
            if (amt > 0.0005f)
            {
                // SubNova Slam: threshold down to -25 dB, ~10:1, 2 ms attack, 60 ms release, makeup.
                const float a = juce::jmax (std::abs (l), std::abs (r));
                env = a > env ? at * env + (1 - at) * a : rl * env + (1 - rl) * a;
                const float thr = -25.0f * amt;
                const float makeup = 25.0f * amt * 0.9f * 0.6f;
                const float over = juce::Decibels::gainToDecibels (env, -100.0f) - thr;
                const float gr = over > 0.0f ? over * 0.9f : 0.0f;
                const float g = juce::Decibels::decibelsToGain (makeup - gr);
                minG = juce::jmin (minG, juce::Decibels::decibelsToGain (-gr));
                l *= g; r *= g;
            }
            else env = 0.0f;
            L[i] = softLimit (l, ceiling);
            R[i] = softLimit (r, ceiling);
            peak = juce::jmax (peak, std::abs (L[i]), std::abs (R[i]));
        }
        outPeak.store (juce::jmax (peak, outPeak.load (std::memory_order_relaxed) * 0.9f), std::memory_order_relaxed);
        slamGR.store (minG, std::memory_order_relaxed);
    }

    static constexpr float ceilingDb = -0.5f;
    const float ceiling = juce::Decibels::decibelsToGain (ceilingDb);
    std::atomic<float> outPeak { 0.0f }, slamGR { 1.0f };   // for the UI meters

private:
    double sr = 48000.0;
    float at = 0.9f, rl = 0.99f, env = 0.0f;
    juce::SmoothedValue<float> level { 1.0f }, slamAmt { 0.0f };
};

// A bass plugged into one input of a stereo interface arrives on one channel only (e.g. a stereo
// track or the standalone app reading inputs 1+2). If one side stays 40 dB below the other, the
// live side is copied across, so the sound comes out of both speakers. Hysteresis (back to stereo
// only when the quiet side rises within 20 dB) and a 20 ms crossfade avoid flapping and clicks.
// Ported from SubNova (autoMonoInput).
struct AutoMonoInput
{
    void prepare (double sampleRate) { step = 1.0f / (float) juce::jmax (1, (int) (sampleRate * 0.02)); reset(); }
    void reset() { rmsL = rmsR = copyL = copyR = 0.0f; side = 0; }

    void process (float* L, float* R, int n)
    {
        float eL = 0.0f, eR = 0.0f;
        for (int i = 0; i < n; ++i) { eL += L[i] * L[i]; eR += R[i] * R[i]; }
        eL = std::sqrt (eL / (float) n); eR = std::sqrt (eR / (float) n);
        constexpr float a = 0.2f, floor = 1.0e-5f;   // block smoothing; ~-100 dBFS = silence
        rmsL += a * (eL - rmsL); rmsR += a * (eR - rmsR);
        if (rmsL > floor || rmsR > floor)
        {
            if (side == 0)
            {
                if (rmsR < rmsL * 0.01f) side = 1;          // only left is live
                else if (rmsL < rmsR * 0.01f) side = 2;     // only right is live
            }
            else if (side == 1 && rmsR > rmsL * 0.1f) side = 0;
            else if (side == 2 && rmsL > rmsR * 0.1f) side = 0;
        }
        const float tL = side == 1 ? 1.0f : 0.0f, tR = side == 2 ? 1.0f : 0.0f;
        for (int i = 0; i < n; ++i)
        {
            copyL += juce::jlimit (-step, step, tL - copyL);
            copyR += juce::jlimit (-step, step, tR - copyR);
            const float l = L[i], r = R[i];
            R[i] = r + copyL * (l - r);
            L[i] = l + copyR * (r - l);
        }
    }

    int getSide() const { return side; }   // 0 stereo, 1 left only, 2 right only

private:
    float rmsL = 0, rmsR = 0, copyL = 0, copyR = 0, step = 0.001f;
    int side = 0;
};

} // namespace bp
