#pragma once
// Biquad filter with RBJ "Audio EQ Cookbook" designs. Plain floats, no allocation, so the
// coefficients can be recomputed on the audio thread while a knob moves.
#include <juce_core/juce_core.h>
#include <cmath>
#include <complex>

namespace bp
{

struct Biquad
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;   // normalised (a0 = 1)
    float z1 = 0, z2 = 0;

    void reset() { z1 = z2 = 0; }

    float process (float x)
    {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }

    // --- designs (fc is clamped below Nyquist) ---
    void setLowPass (double sr, float fc, float q)  { design (sr, fc, q, 0, Type::lp); }
    void setHighPass (double sr, float fc, float q) { design (sr, fc, q, 0, Type::hp); }
    void setPeak (double sr, float fc, float q, float gainDb)      { design (sr, fc, q, gainDb, Type::peak); }
    void setLowShelf (double sr, float fc, float q, float gainDb)  { design (sr, fc, q, gainDb, Type::lowShelf); }
    void setHighShelf (double sr, float fc, float q, float gainDb) { design (sr, fc, q, gainDb, Type::highShelf); }
    void setIdentity() { b0 = 1; b1 = b2 = a1 = a2 = 0; }

    // Magnitude response in dB at frequency f (used by tests and, later, by the UI curves).
    float magnitudeDb (double sr, float f) const
    {
        const double w = juce::MathConstants<double>::twoPi * f / sr;
        const std::complex<double> z1c = std::polar (1.0, -w), z2c = std::polar (1.0, -2.0 * w);
        const auto num = (double) b0 + (double) b1 * z1c + (double) b2 * z2c;
        const auto den = 1.0 + (double) a1 * z1c + (double) a2 * z2c;
        return (float) (20.0 * std::log10 (std::abs (num / den) + 1.0e-12));
    }

private:
    enum class Type { lp, hp, peak, lowShelf, highShelf };

    void design (double sr, float fc, float q, float gainDb, Type t)
    {
        fc = juce::jlimit (5.0f, (float) sr * 0.45f, fc);
        const double w0 = juce::MathConstants<double>::twoPi * fc / sr;
        const double cw = std::cos (w0), sw = std::sin (w0);
        const double alpha = sw / (2.0 * (double) q);
        const double A = std::pow (10.0, gainDb / 40.0);
        double B0 = 1, B1 = 0, B2 = 0, A0 = 1, A1 = 0, A2 = 0;
        switch (t)
        {
            case Type::lp:   B0 = (1 - cw) / 2; B1 = 1 - cw; B2 = B0; A0 = 1 + alpha; A1 = -2 * cw; A2 = 1 - alpha; break;
            case Type::hp:   B0 = (1 + cw) / 2; B1 = -(1 + cw); B2 = B0; A0 = 1 + alpha; A1 = -2 * cw; A2 = 1 - alpha; break;
            case Type::peak: B0 = 1 + alpha * A; B1 = -2 * cw; B2 = 1 - alpha * A; A0 = 1 + alpha / A; A1 = -2 * cw; A2 = 1 - alpha / A; break;
            case Type::lowShelf:
            {
                const double s = 2 * std::sqrt (A) * alpha;
                B0 = A * ((A + 1) - (A - 1) * cw + s); B1 = 2 * A * ((A - 1) - (A + 1) * cw); B2 = A * ((A + 1) - (A - 1) * cw - s);
                A0 = (A + 1) + (A - 1) * cw + s; A1 = -2 * ((A - 1) + (A + 1) * cw); A2 = (A + 1) + (A - 1) * cw - s;
                break;
            }
            case Type::highShelf:
            {
                const double s = 2 * std::sqrt (A) * alpha;
                B0 = A * ((A + 1) + (A - 1) * cw + s); B1 = -2 * A * ((A - 1) + (A + 1) * cw); B2 = A * ((A + 1) + (A - 1) * cw - s);
                A0 = (A + 1) - (A - 1) * cw + s; A1 = 2 * ((A - 1) - (A + 1) * cw); A2 = (A + 1) - (A - 1) * cw - s;
                break;
            }
        }
        b0 = (float) (B0 / A0); b1 = (float) (B1 / A0); b2 = (float) (B2 / A0);
        a1 = (float) (A1 / A0); a2 = (float) (A2 / A0);
    }
};

// Stereo pair of biquads sharing the same coefficients.
struct StereoBiquad
{
    Biquad l, r;
    void reset() { l.reset(); r.reset(); }
    void copyCoefficients() { r.b0 = l.b0; r.b1 = l.b1; r.b2 = l.b2; r.a1 = l.a1; r.a2 = l.a2; }
};

// A value that glides toward its target (one-pole), evaluated once per sub-block. Used to move
// filter frequencies/gains smoothly: the coefficients are recomputed only while it is moving.
struct Glide
{
    float current = 0, target = 0;
    bool primed = false;

    // Returns true if the value changed (coefficients must be recomputed).
    bool step (float newTarget, float coef)
    {
        target = newTarget;
        if (! primed) { current = target; primed = true; return true; }
        if (juce::exactlyEqual (current, target)) return false;
        current += coef * (target - current);
        if (std::abs (target - current) <= 1.0e-4f * (1.0f + std::abs (target))) current = target;
        return true;
    }
    void snap() { primed = false; }
};

} // namespace bp
