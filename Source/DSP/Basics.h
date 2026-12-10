#pragma once
// Shared DSP building blocks. Several are ported from SubNova (mrfisto/SubNova, Source/FX.h, DSP.h).
#include <juce_dsp/juce_dsp.h>
#include <cmath>
#include <vector>

namespace bp
{

// One-pole envelope follower with separate attack / release.
struct EnvFollower
{
    float att = 0.9f, rel = 0.999f, env = 0.0f;
    void set (double sr, float attackMs, float releaseMs)
    {
        att = std::exp (-1.0f / (float) (sr * attackMs * 0.001));
        rel = std::exp (-1.0f / (float) (sr * releaseMs * 0.001));
    }
    float process (float x)
    {
        x = std::abs (x);
        env = x + (x > env ? att : rel) * (env - x);
        return env;
    }
};

// Zero-delay-feedback state-variable filter (lowpass / bandpass / highpass outputs).
struct SVF
{
    float ic1 = 0, ic2 = 0, lp = 0, bp = 0, hp = 0;
    void reset() { ic1 = ic2 = 0; }
    void process (float x, float g, float k)
    {
        const float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
        const float v3 = x - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        lp = v2; bp = v1; hp = x - k * v1 - v2;
    }
    static float gFor (float fc, double sr) { return std::tan (juce::MathConstants<float>::pi * juce::jmin (fc, (float) sr * 0.45f) / (float) sr); }
};

// Stereo ring-buffer delay with a fixed maximum, allocated in prepare() only.
class StereoDelay
{
public:
    void prepare (int maxDelaySamples)
    {
        size = 1;
        while (size < maxDelaySamples + 2) size <<= 1;
        l.assign ((size_t) size, 0.0f);
        r.assign ((size_t) size, 0.0f);
        w = 0;
    }
    void reset() { std::fill (l.begin(), l.end(), 0.0f); std::fill (r.begin(), r.end(), 0.0f); w = 0; }

    // Writes x and returns the sample written 'delay' samples ago (delay < size).
    void process (float& xl, float& xr, int delay)
    {
        l[(size_t) w] = xl; r[(size_t) w] = xr;
        const int rp = (w - delay) & (size - 1);
        xl = l[(size_t) rp]; xr = r[(size_t) rp];
        w = (w + 1) & (size - 1);
    }

    // Reads the sample written 'delay' samples before the last process() call (delay >= 1), no write.
    void peek (float& xl, float& xr, int delay) const
    {
        const int rp = (w - 1 - delay) & (size - 1);
        xl = l[(size_t) rp]; xr = r[(size_t) rp];
    }

private:
    std::vector<float> l, r;
    int size = 1, w = 0;
};

// Soft-knee ceiling: linear up to 60 % of the ceiling, then a tanh knee that never exceeds it.
inline float softLimit (float x, float ceiling)
{
    const float t = 0.6f * ceiling;
    const float a = std::abs (x);
    if (a <= t) return x;
    const float y = t + (ceiling - t) * std::tanh ((a - t) / (ceiling - t));
    return x < 0.0f ? -y : y;
}

// ---------------------------------------------------------------------------
// Period detector for single notes (from SubNova): YIN on a low-passed,
// decimated (~12 kHz) mono copy. push() every sample; estimate() on demand.
// Returns the period in samples at the full rate, or -1 when unclear.
// ---------------------------------------------------------------------------
class PeriodDetector
{
public:
    void prepare (double sr, float minHz = 28.0f, float maxHz = 1200.0f)
    {
        dec = juce::jmax (1, (int) std::round (sr / 12000.0));
        const double dsr = sr / dec;
        maxTau = (int) (dsr / minHz);
        minTau = juce::jmax (2, (int) (dsr / maxHz));
        win = maxTau;
        size = 1; while (size < win + maxTau + 8) size <<= 1;
        buf.assign ((size_t) size, 0.0f);
        d.assign ((size_t) maxTau + 2, 0.0f);
        a = 1.0f - std::exp (-2.0f * juce::MathConstants<float>::pi * 1200.0f / (float) sr);
        reset();
    }

    void reset()
    {
        std::fill (buf.begin(), buf.end(), 0.0f);
        w = 0; count = 0; lp1 = lp2 = 0.0f;
    }

    void push (float x)
    {
        lp1 += a * (x - lp1);
        lp2 += a * (lp1 - lp2);
        if (++count >= dec)
        {
            count = 0;
            buf[(size_t) w] = lp2;
            w = (w + 1) & (size - 1);
        }
    }

    float estimate()
    {
        auto at = [this] (int back) { return buf[(size_t) ((w - 1 - back) & (size - 1))]; };
        float energy = 0.0f;
        for (int j = 0; j < win; ++j) energy += at (j) * at (j);
        if (energy < 1.0e-6f) return -1.0f;

        float running = 0.0f;
        int found = -1;
        d[0] = 1.0f;
        for (int tau = 1; tau <= maxTau; ++tau)
        {
            float sum = 0.0f;
            for (int j = 0; j < win; ++j) { const float v = at (j) - at (j + tau); sum += v * v; }
            running += sum;
            d[(size_t) tau] = running > 0.0f ? sum * (float) tau / running : 1.0f;
            if (found < 0 && tau > minTau + 1 && d[(size_t) tau - 1] < 0.2f && d[(size_t) tau - 1] <= d[(size_t) tau])
                found = tau - 1;
            if (found >= 0 && tau > found + 1) break;
        }
        if (found < 1 || found >= maxTau) return -1.0f;
        const float p = d[(size_t) found - 1], q = d[(size_t) found], r = d[(size_t) found + 1];
        const float den = p - 2.0f * q + r;
        const float t = (float) found + (std::abs (den) > 1.0e-9f ? 0.5f * (p - r) / den : 0.0f);
        return t * (float) dec;
    }

private:
    std::vector<float> buf, d;
    int dec = 4, size = 1024, w = 0, count = 0, maxTau = 430, minTau = 10, win = 430;
    float a = 0.15f, lp1 = 0.0f, lp2 = 0.0f;
};

} // namespace bp
