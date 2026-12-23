#pragma once

#include <algorithm>
#include <cmath>
#include <limits>

namespace solstice::synth::detail
{
inline constexpr double pi = 3.14159265358979323846;

/**
 * Returns zero for a NaN, an infinity, or a denormal-range value, and returns other values unchanged.
 * Any thread, including the audio thread, can call it without failure.
 */
inline double cleanSample (double value) noexcept
{
    // Use plain compares. On some builds std::isfinite is an out-of-line CRT call,
    // and the audio filters call this function many times for each frame. A NaN fails both compares.
    const double magnitude = std::abs (value);
    return magnitude >= 1.0e-30 && magnitude <= std::numeric_limits<double>::max() ? value : 0.0;
}

/**
 * Returns the same result as std::isfinite for a float or a double.
 * Any thread, including the audio thread, can call it without failure.
 */
template <typename Value>
[[nodiscard]] inline bool isFinite (Value value) noexcept
{
    // MSVC compiles std::isfinite to a runtime-library call. The audio thread makes this test
    // for each route and frame, and each call is slow when the x64 build runs on ARM64.
    return std::abs (value) <= std::numeric_limits<Value>::max();
}

/**
 * Returns a bounded digital frequency angle. The caller owns the values.
 * The control thread can call it without failure.
 */
inline double frequencyAngle (double frequencyHz, double sampleRate) noexcept
{
    return 2.0 * pi * std::min (frequencyHz / sampleRate, 0.45);
}

/** Biquad responses shared by source filters and effect processors. Any thread can copy them without failure. */
enum class BiquadResponse
{
    Lowpass,
    Bandpass,
    Highpass,
    Notch,
    Peaking,
    LowShelf,
    HighShelf
};

/**
 * One set of biquad coefficients. It owns no resources.
 * Any thread can copy it without failure. History belongs to the audio channel that uses it.
 */
struct Biquad
{
    struct History
    {
        double z1 = 0.0;
        double z2 = 0.0;
    };

    Biquad() = default;

    // The control thread compiles finite coefficients. The call cannot fail.
    Biquad (BiquadResponse response, double w, double q, double gainDb = 0.0) noexcept
    {
        const double boundedQ = std::max (0.1, q);
        const double cosine = std::cos (w);
        const double sine = std::sin (w);
        const double gain = gainDb == 0.0 ? 1.0 : std::pow (10.0, gainDb / 40.0);
        const double alpha = sine / (2.0 * boundedQ);
        double a0 = 1.0;
        switch (response)
        {
            case BiquadResponse::Lowpass:
                b0 = (1.0 - cosine) * 0.5;
                b1 = 1.0 - cosine;
                b2 = b0;
                a0 = 1.0 + alpha;
                a1 = -2.0 * cosine;
                a2 = 1.0 - alpha;
                break;
            case BiquadResponse::Bandpass:
                b0 = alpha;
                b1 = 0.0;
                b2 = -alpha;
                a0 = 1.0 + alpha;
                a1 = -2.0 * cosine;
                a2 = 1.0 - alpha;
                break;
            case BiquadResponse::Highpass:
                b0 = (1.0 + cosine) * 0.5;
                b1 = -(1.0 + cosine);
                b2 = b0;
                a0 = 1.0 + alpha;
                a1 = -2.0 * cosine;
                a2 = 1.0 - alpha;
                break;
            case BiquadResponse::Notch:
                b0 = 1.0;
                b1 = -2.0 * cosine;
                b2 = 1.0;
                a0 = 1.0 + alpha;
                a1 = -2.0 * cosine;
                a2 = 1.0 - alpha;
                break;
            case BiquadResponse::Peaking:
                b0 = 1.0 + alpha * gain;
                b1 = -2.0 * cosine;
                b2 = 1.0 - alpha * gain;
                a0 = 1.0 + alpha / gain;
                a1 = -2.0 * cosine;
                a2 = 1.0 - alpha / gain;
                break;
            case BiquadResponse::LowShelf:
            {
                const double root = 2.0 * std::sqrt (gain) * alpha;
                b0 = gain * ((gain + 1.0) - (gain - 1.0) * cosine + root);
                b1 = 2.0 * gain * ((gain - 1.0) - (gain + 1.0) * cosine);
                b2 = gain * ((gain + 1.0) - (gain - 1.0) * cosine - root);
                a0 = (gain + 1.0) + (gain - 1.0) * cosine + root;
                a1 = -2.0 * ((gain - 1.0) + (gain + 1.0) * cosine);
                a2 = (gain + 1.0) + (gain - 1.0) * cosine - root;
                break;
            }
            case BiquadResponse::HighShelf:
            {
                const double root = 2.0 * std::sqrt (gain) * alpha;
                b0 = gain * ((gain + 1.0) + (gain - 1.0) * cosine + root);
                b1 = -2.0 * gain * ((gain - 1.0) + (gain + 1.0) * cosine);
                b2 = gain * ((gain + 1.0) + (gain - 1.0) * cosine - root);
                a0 = (gain + 1.0) - (gain - 1.0) * cosine + root;
                a1 = 2.0 * ((gain - 1.0) - (gain + 1.0) * cosine);
                a2 = (gain + 1.0) - (gain - 1.0) * cosine - root;
                break;
            }
        }
        const double scale = 1.0 / a0;
        b0 *= scale;
        b1 *= scale;
        b2 *= scale;
        a1 *= scale;
        a2 *= scale;
    }

    // The audio thread updates only channel history. It cannot fail or allocate.
    double process (double input, History& history) const noexcept
    {
        const double output = b0 * input + history.z1;
        history.z1 = clean (b1 * input - a1 * output + history.z2);
        history.z2 = clean (b2 * input - a2 * output);
        return output;
    }

    double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;

private:
    static double clean (double value) noexcept
    {
        return cleanSample (value);
    }
};
} // namespace solstice::synth::detail
