#include "EffectRack.h"
#include "Biquad.h"
#include "Modulation.h"
#include "RuntimePreset.h"

#include <juce_dsp/juce_dsp.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#include <random>
#include <vector>

namespace solstice::synth
{
namespace
{
constexpr double butterworth = 0.70710678118654752;

double finiteValue (double value) noexcept
{
    return detail::isFinite (value) ? value : 0.0;
}

float finiteSample (double value) noexcept
{
    const double limit = static_cast<double> (std::numeric_limits<float>::max());
    return static_cast<float> (std::clamp (finiteValue (value), -limit, limit));
}

float finiteAdd (float left, float right) noexcept
{
    return finiteSample (static_cast<double> (left) + right);
}

double unit (double value, double fallback) noexcept
{
    return std::isfinite (value) ? std::clamp (value, 0.0, 1.0) : fallback;
}

double frequency (double normalized) noexcept
{
    return 20.0 * std::pow (750.0, normalized);
}

double sampleRateOrDefault (double sampleRate) noexcept
{
    return std::isfinite (sampleRate) && sampleRate >= 1.0 && sampleRate <= maximumEffectSampleRate
        ? sampleRate : 48000.0;
}

double fold (double input) noexcept
{
    const double phase = std::fmod (input + 1.0, 4.0);
    return 1.0 - std::abs ((phase < 0.0 ? phase + 4.0 : phase) - 2.0);
}

std::size_t nextPowerOfTwo (std::size_t value) noexcept
{
    std::size_t result = 1;
    while (result < value)
        result <<= 1U;
    return result;
}

std::size_t flangerRingFrames (double sampleRate) noexcept
{
    const auto rate = static_cast<float> (sampleRateOrDefault (sampleRate));
    const auto maximum = std::max (2.0F, rate * 0.01F);
    return nextPowerOfTwo (
        1U + static_cast<std::size_t> (std::floor (maximum + maximum + 4.0F)));
}

float panGain (float angle) noexcept
{
    const float squared = angle * angle;
    return 1.0F - squared * (0.510187924F - 0.0425156616F * squared);
}

float fastPow2 (float exponent) noexcept
{
    const auto fraction = exponent - std::trunc (exponent) + (exponent < 0.0F);
    const auto value =
        27.728023529052734F / (4.842525482177734F - fraction)
        + (exponent + 121.27405548095703F)
        - fraction * 1.4901291131973267F;
    const auto bits = static_cast<std::uint32_t> (value * 8388608.0F);
    float result;
    std::memcpy (&result, &bits, sizeof result);
    return result;
}

float reductionRate (float reduce) noexcept
{
    if (reduce <= 0.0F)
        return 1.0F;

    // The phase accumulates the error of this single-precision power approximation.
    std::uint32_t bits;
    std::memcpy (&bits, &reduce, sizeof bits);
    const auto fraction = (bits & 0x7fffffU) | 0x3f000000U;
    float mantissa;
    std::memcpy (&mantissa, &fraction, sizeof mantissa);
    const float logarithm = static_cast<float> (bits) / 8388608.0F - 124.22551727294922F
        - 1.4980303049087524F * mantissa
        - 1.7258800268173218F / (0.35208871960639954F + mantissa);
    return 1.0F - 0.999F * fastPow2 (0.1F * logarithm);
}

struct BitcrusherState
{
    // tropic: Tone runs from 200 Hz to 15 kHz in even ratios, and its filter's step stops at 1.261367, as in the plain
    // state-variable filters; it was up to a fifth too small near the top (fixes.py, "the bitcrusher's tone")
    static double toneCoefficient (double tone, double rate) noexcept
    {
        const double w = std::min (1.42, 2.0 * detail::pi * 200.0 * std::pow (75.0, tone) / rate);
        return std::min (1.261367, w * (0.94374872 + w * (0.06500696 + w * (-0.0909565
            + w * (0.04596245 + w * (-0.02832556 + w * 0.00691689))))));
    }

    explicit BitcrusherState (const BitcrusherConfig& config, double sampleRate)
        : sampleRate (sampleRate)
    {
        constexpr auto halfPi = static_cast<float> (detail::pi / 2.0);
        const auto mix = static_cast<float> (unit (config.dryWet, 1.0));
        const auto levelAfterMix = mixerGain (static_cast<float> (unit (config.level, 1.0)));   // tropic: fixes.py, "the bitcrusher's level"
        dryGain = mix == 1.0F ? 0.0F : panGain (halfPi * mix) * levelAfterMix;
        wetGain = mix == 0.0F ? 0.0F : panGain (halfPi * (1.0F - mix)) * levelAfterMix;
        rate = reductionRate (static_cast<float> (unit (config.reduce, 0.0)));
        resolution = std::exp2 (16.0 - 15.9 * unit (config.crush, 0.0));
        driveTarget = std::pow (10.0, 2.65 * unit (config.drive, 0.0));
        driveTicks = std::max (1, static_cast<int> (0.005 * sampleRate));
        driveStep = (driveTarget - initialDrive) / driveTicks;
        coefficient = toneCoefficient (unit (config.tone, 1.0), sampleRate);
        reset();
    }

    void set (const std::array<float, 6>& values) noexcept
    {
        constexpr auto halfPi = static_cast<float> (detail::pi / 2.0);
        const auto mix = static_cast<float> (unit (values[4], 1.0));
        const auto levelAfterMix = mixerGain (static_cast<float> (unit (values[5], 1.0)));   // tropic: as above
        dryGain = mix == 1.0F ? 0.0F : panGain (halfPi * mix) * levelAfterMix;
        wetGain = mix == 0.0F ? 0.0F : panGain (halfPi * (1.0F - mix)) * levelAfterMix;
        rate = reductionRate (static_cast<float> (unit (values[2], 0.0)));
        resolution = std::exp2 (16.0 - 15.9 * unit (values[1], 0.0));
        drive = driveTarget = std::pow (
            10.0, 2.65 * unit (values[0], 0.0));
        driveTicks = std::max (
            1, static_cast<int> (0.005 * sampleRate));
        driveStep = 0.0;
        remaining = 0;
        coefficient = toneCoefficient (unit (values[3], 1.0), sampleRate);
    }

    void process (float& left, float& right) noexcept
    {
        // The drive ramp and tone filter run on the reduced clock, before the hold.
        phase += rate;
        if (phase >= 1.0F)
        {
            phase -= 1.0F;
            if (remaining > 0)
                drive = --remaining == 0 ? driveTarget : drive + driveStep;
            tick (finiteValue (left), 0);
            tick (finiteValue (right), 1);
        }
        left = finiteSample (dryGain * finiteValue (left) + wetGain * low[0]);
        right = finiteSample (dryGain * finiteValue (right) + wetGain * low[1]);
    }

    void tick (double input, std::size_t channel) noexcept
    {
        constexpr double limit = 35.0 / 16.0;
        const double value = std::clamp (input * drive, -limit, limit);
        const double square = value * value / (limit * limit);
        const double clipped = value * (1.0 + square * (-1.0 + square * (0.6 - square / 7.0)));
        const double crushed = std::floor (clipped * resolution + 0.1) / resolution;
        low[channel] += coefficient * band[channel];
        band[channel] += coefficient * (crushed - low[channel] - 0.67 * band[channel]);
    }

    void reset() noexcept
    {
        low = band = {};
        phase = 0.0F;
        drive = initialDrive;
        remaining = driveTicks;
    }

    static constexpr double initialDrive = 21.1348904; // 26.5 dB at the centre of the drive range.
    double sampleRate;
    int driveTicks, remaining;
    float phase, rate, wetGain, dryGain;
    double drive, driveStep, driveTarget, resolution, coefficient;
    std::array<double, 2> low {}, band {};
};

struct SimpleDistortionState
{
    struct History
    {
        detail::Biquad::History input, bass, bite, shelf, peak;
        double envelope = 0.0, low = 0.0, band = 0.0;
        std::array<double, 5> samples {};
        std::array<double, 33> clipped {};
    };

    // Drive and Tone interpolate between 64 logarithmically spaced control values.
    static double exponential (double range, double control) noexcept
    {
        const double index = control * 63.0;
        const double step = std::floor (index);
        return std::pow (range, step / 63.0)
            * (1.0 + (index - step) * (std::pow (range, 1.0 / 63.0) - 1.0));
    }

    SimpleDistortionState (const SimpleDistortionConfig& config, double sampleRate)
        : sampleRate (sampleRate),
          drive (exponential (10000.0, unit (config.drive, 0.2))),
          bassGain (1.0 + 4.0 * unit (config.bass, 0.5)),
          biteGain (std::pow (10.0, 1.2) * unit (config.bite, 0.2)),
          fuzz (2.5 * unit (config.fuzz, 0.75)),
          attack (1.0 - std::exp (-1.0 / (0.057 * sampleRate))),
          release (1.0 - std::exp (-1.0 / (0.0095 * sampleRate))),
          inputFilter (detail::BiquadResponse::Lowpass,
              detail::frequencyAngle (875.51, sampleRate), std::pow (10.0, 0.475)),
          bass (detail::BiquadResponse::Bandpass,
              detail::frequencyAngle (93.69, sampleRate), 0.478),
          bite (detail::BiquadResponse::Bandpass,
              detail::frequencyAngle (861.24, sampleRate), 0.947),
          shelf (detail::BiquadResponse::LowShelf,
              detail::frequencyAngle (484.56, sampleRate), 0.70709346, 19.2),
          peak (detail::BiquadResponse::Peaking,
              detail::frequencyAngle (1958.6, sampleRate), 0.34430507, 15.3)
    {
        constexpr auto halfPi = static_cast<float> (detail::pi / 2.0);
        const auto mix = static_cast<float> (unit (config.dryWet, 1.0));
        const auto level = mixerGain (static_cast<float> (unit (config.level, 0.4)));
        dryGain = mix == 1.0F ? 0.0 : level * panGain (halfPi * mix);
        wetGain = mix == 0.0F ? 0.0 : level * panGain (halfPi * (1.0F - mix))
            * std::pow (10.0, -0.9);
        const auto cutoff = 200.0 * exponential (75.0, unit (config.tone, 1.0));
        tone = 2.0 * panGain (halfPi - static_cast<float> (
            detail::pi * std::min (0.22, cutoff / sampleRate)));
        damping = std::min (2.0 - tone, 2.0 - 1.9 * 0.45);
    }

    void set (const std::array<float, 7>& values) noexcept
    {
        constexpr auto halfPi = static_cast<float> (detail::pi / 2.0);
        drive = exponential (10000.0, unit (values[0], 0.2));
        bassGain = 1.0 + 4.0 * unit (values[1], 0.5);
        biteGain = std::pow (10.0, 1.2) * unit (values[4], 0.2);
        fuzz = 2.5 * unit (values[3], 0.75);
        const auto mix = static_cast<float> (unit (values[5], 1.0));
        const auto level = mixerGain (
            static_cast<float> (unit (values[6], 0.4)));
        dryGain = mix == 1.0F ? 0.0F : level * panGain (halfPi * mix);
        wetGain = mix == 0.0F ? 0.0F
            : level * panGain (halfPi * (1.0F - mix))
                * std::pow (10.0, -0.9);
        const auto cutoff = 200.0 * exponential (
            75.0, unit (values[2], 1.0));
        tone = 2.0 * panGain (
            halfPi - static_cast<float> (
                detail::pi * std::min (
                    0.22, cutoff / sampleRate)));
        damping = std::min (2.0 - tone, 2.0 - 1.9 * 0.45);
    }

    static double clip (double input, History& history) noexcept
    {
        // Five-point Lagrange interpolation starts two input frames behind the newest sample.
        static constexpr auto weights = []
        {
            std::array<std::array<double, 5>, 8> table {};
            for (int phase = 0; phase < 8; ++phase)
                for (int i = 0; i < 5; ++i)
                {
                    double weight = 1.0;
                    for (int j = 0; j < 5; ++j)
                        if (i != j)
                            weight *= (2.0 + phase / 8.0 - j) / (i - j);
                    table[phase][i] = weight;
                }
            return table;
        }();

        auto& samples = history.samples;
        std::move (samples.begin() + 1, samples.end(), samples.begin());
        samples.back() = input;
        auto& clipped = history.clipped;
        std::move (clipped.begin() + 8, clipped.end(), clipped.begin());
        for (std::size_t phase = 0; phase < weights.size(); ++phase)
        {
            double value = 0.0;
            for (std::size_t i = 0; i < samples.size(); ++i)
                value += weights[phase][i] * samples[i];
            const double x = std::clamp (value * (8.0 / 15.0), -1.0, 1.0);
            clipped[clipped.size() - 8 + phase] = x * (1.875 + x * x * (-1.25 + 0.375 * x * x));
        }

        // Combine three 30 dB Kaiser filters (8, 5, 5 taps) at 0.275, 0.5 and 0.5 of each Nyquist rate.
        // The nonzero taps span delays 6 to 25 at the first phase of each frame.
        constexpr std::array taps {0.00029530204, 0.00476288713, 0.01267153750, 0.02705309203,
            0.04195462220, 0.06028972423, 0.07541086229, 0.09311483502, 0.10648504306, 0.11529540947};
        double result = 0.0;
        for (std::size_t i = 0; i < taps.size(); ++i)
            result += taps[i] * (clipped[i] + clipped[2 * taps.size() - 1 - i]);
        return result;
    }

    float process (float input, std::size_t channel) noexcept
    {
        const double dry = finiteValue (input);
        auto& history = histories[channel];
        double wet = inputFilter.process (dry, history.input);
        wet -= bassGain * bass.process (wet, history.bass);
        wet -= biteGain * bite.process (wet, history.bite);
        const double delta = std::abs (wet) - history.envelope;
        history.envelope += delta * (delta > 0.0 ? attack : release);
        wet = clip (drive * (wet + fuzz * history.envelope), history);
        wet = shelf.process (wet, history.shelf);
        wet = peak.process (wet, history.peak);
        history.low += tone * history.band;
        history.band += tone * (wet - history.low - damping * history.band);
        return finiteSample (dryGain * dry + wetGain * history.low);
    }

    void reset() noexcept { histories = {}; }

    double sampleRate, drive, bassGain, biteGain, fuzz, attack, release;
    double dryGain, wetGain, tone, damping;
    detail::Biquad inputFilter, bass, bite, shelf, peak;
    std::array<History, 2> histories {};
};

struct EqualizerState
{
    EqualizerState (const EqualizerConfig& config, double sampleRate) : rate (sampleRate)
    {
        for (std::size_t band = 0; band < bands.size(); ++band)
        {
            const auto& source = config.bands[band];
            // Equator2 keeps the type token but uses a peak for all three settings.
            const double q = 0.1 + 9.9 * unit (source.q, 0.2);
            const double gainDb = 24.0 * std::clamp (
                static_cast<double> (source.gain), -1.0, 1.0);
            gains[band] = gainDb / 24.0;
            bands[band] = detail::Biquad (
                detail::BiquadResponse::Peaking,
                detail::frequencyAngle (
                    frequency (unit (source.frequency, (band + 1.0) / 6.0)), sampleRate),
                q, gainDb);
            angles[band] = detail::frequencyAngle (
                frequency (unit (
                    source.frequency, (band + 1.0) / 6.0)),
                sampleRate);
            qs[band] = q;
        }
    }

    void setGain (std::size_t band, float gain) noexcept
    {
        if (band >= bands.size())
            return;
        gains[band] = std::clamp (static_cast<double> (gain), -1.0, 1.0);
        bands[band] = detail::Biquad (
            detail::BiquadResponse::Peaking,
            angles[band], qs[band],
            24.0 * gains[band]);
    }

    void setBand (std::size_t band, std::size_t control, float value) noexcept
    {
        if (band >= bands.size())
            return;
        if (control == 1)
        {
            setGain (band, value);
            return;
        }
        if (control == 0)
            angles[band] = detail::frequencyAngle (
                frequency (unit (value, (band + 1.0) / 6.0)), rate);
        else
            qs[band] = 0.1 + 9.9 * unit (value, 0.2);
        bands[band] = detail::Biquad (
            detail::BiquadResponse::Peaking, angles[band], qs[band], 24.0 * gains[band]);
    }

    float process (float input, std::size_t channel) noexcept
    {
        double output = finiteValue (input);
        for (std::size_t band = 0; band < bands.size(); ++band)
            output = bands[band].process (output, histories[channel][band]);
        return finiteSample (output);
    }

    void reset() noexcept { histories = {}; }

    std::array<detail::Biquad, 5> bands {};
    std::array<double, 5> angles {}, qs {}, gains {};
    double rate = 48000.0;
    std::array<std::array<detail::Biquad::History, 5>, 2> histories {};
};

struct CompressorState
{
    CompressorState (const CompressorConfig& config, const double rate)
        : sampleRate (rate)
    {
        set ({
            config.attack, config.release, config.threshold, config.ratio,
            config.inGain, config.outGain, config.dryWet});
        reset();
    }

    void set (const std::array<float, 7>& values) noexcept
    {
        const CompressorConfig defaults;
        const auto rate = sampleRate;
        const auto pole = [rate] (double value, double low, double high)
        {
            const auto seconds = low + (high - low) * value * value * value;
            return static_cast<float> (std::exp2 (-1.0 / (rate * seconds)));
        };
        attack = pole (unit (values[0], defaults.attack), 0.0001, 0.1);
        release = pole (unit (values[1], defaults.release), 0.01, 2.0);
        threshold = std::pow (10.0, 3.0 * (
            unit (values[2], defaults.threshold) - 1.0));
        const auto ratio = 1.0 + std::pow (
            50.0, unit (values[3], defaults.ratio));
        exponent = 1.0 - 1.0 / ratio;
        // The detector reads the original stereo average, so both gains act on the wet signal.
        const auto gains = unit (values[4], defaults.inGain)
            + unit (values[5], defaults.outGain);
        gain = std::pow (10.0, (70.0 * gains - 40.0) / 20.0);
        mix = unit (values[6], defaults.dryWet);
    }

    void reset() noexcept { envelope = std::max (0.25, threshold); }

    void process (float& left, float& right) noexcept
    {
        const double l = finiteValue (left), r = finiteValue (right);
        const auto level = std::max (threshold, std::abs (0.5 * (l + r)));
        envelope += (level - envelope) * (1.0 - (level > envelope ? attack : release));
        const auto scale = gain * std::pow (threshold / envelope, exponent);
        const auto blend = [this, scale] (double dry)
        {
            // The measured soft clip reaches a flat peak at twice its output ceiling.
            constexpr double ceiling = 0.9999843;
            const auto x = std::clamp (dry * scale / (2.0 * ceiling), -1.0, 1.0);
            const auto wet = 2.0 * ceiling * x * (1.0 - x * x * (1.0 - 0.5 * std::abs (x)));
            return finiteSample (dry + mix * (wet - dry));
        };
        left = blend (l);
        right = blend (r);
    }

    double sampleRate = 48000.0;
    double attack, release, threshold, exponent, gain, mix, envelope;
};

struct PhaserState
{
    explicit PhaserState (const PhaserConfig& config, double sampleRate)
        : sampleRate (sampleRate),
          pitch (unit (config.pitch, 0.5663233399391174)),
          resonance (unit (config.resonance, 0.3)),
          depth (unit (config.depth, 0.5208333134651184)),
          rate (unit (config.rate, 0.36)),
          phaseOffset (twoPi * unit (config.phaseOffset, 0.0)),
          dryWet (unit (config.dryWet, 0.5)),
          sync (config.sync),
          feedbackSign (config.feedback ? -1.0F : 1.0F),
          stageCount (stageCounts[static_cast<std::size_t> (
              std::clamp (config.stages, 0, 3))])
    {
    }

    void prepareTempo (double bpm) noexcept
    {
        if (! sync)
        {
            std::uint32_t bits = 0;
            const auto rateValue = static_cast<float> (rate);
            std::memcpy (&bits, &rateValue, sizeof bits);
            const auto mantissaBits = (bits & 0x007FFFFFU) | 0x3F000000U;
            float mantissa;
            std::memcpy (&mantissa, &mantissaBits, sizeof mantissa);
            const auto exponent =
                (static_cast<float> (bits) * 1.1920928955078125e-7F - 124.22551727294922F
                 - mantissa * 1.4980303049087524F
                 - 1.7258800268173218F
                       / (mantissa + 0.35208871960639954F)) * 5.0F;
            phaseAdvanceHz = 0.03F + 63.97F * fastPow2 (
                std::max (-126.0F, exponent));
            return;
        }
        constexpr std::array<float, 3> divisions {1.0F, 4.0F / 3.0F, 1.5F};
        const auto validBpm = std::isfinite (bpm) && bpm > 0.0 ? bpm : 120.0;
        const auto index = static_cast<int> (std::nearbyint (28.0F * static_cast<float> (rate)));
        if (index == 0)
        {
            phaseAdvanceHz = 0.03F;
            return;
        }
        const auto selection = 28 - std::clamp (index, 1, 28);
        const auto fraction = static_cast<float> (
            std::exp2 (std::floor (selection / 3.0F) - 7.0F))
            * divisions[selection % 3];
        const auto seconds = static_cast<float> ((60.0 / validBpm) * 4.0 * fraction);
        phaseAdvanceHz = std::clamp (1.0F / seconds, 0.03F, 64.0F);
    }

    void processBlock (float* left, float* right, std::size_t frames) noexcept
    {
        for (std::size_t frame = 0; frame < frames; ++frame)
        {
            const auto dryLeft = left[frame], dryRight = right[frame];
            for (std::size_t channel = 0; channel < coefficient.size(); ++channel)
                if (remaining[channel] > 0)
                {
                    --remaining[channel];
                    if (remaining[channel] > 0)
                        coefficient[channel] += coefficientStep[channel];
                    else
                        coefficient[channel] = coefficientTarget[channel];
                }
            random = (random * 0x5DEECE66DULL + 11ULL) & 0x0000FFFFFFFFFFFFULL;
            const auto uniform = std::min (
                static_cast<float> (random >> 16) * 2.3283064365386963e-10F,
                0.99999988079071045F);
            const auto noise = (2.0F * uniform - 1.0F) * 1.0e-10F;
            const auto wetLeft = process (dryLeft, 0, noise);
            const auto wetRight = process (dryLeft, 1, noise);
            left[frame] = finiteSample ((1.0 - dryWet) * dryLeft + dryWet * wetLeft);
            right[frame] = finiteSample ((1.0 - dryWet) * dryRight + dryWet * wetRight);
            if (++chunkFrame == 64)
            {
                chunkFrame = 0;
                phase += phaseAdvanceHz * 64.0F / static_cast<float> (sampleRate);
                phase -= std::floor (phase);
                updateCoefficients();
            }
        }
    }

    void reset() noexcept
    {
        phase = 0.0F;
        chunkFrame = 0;
        coefficient = {};
        coefficientStep = {};
        coefficientTarget = {};
        remaining = {};
        low = {};
        feedback = {};
        histories = {};
        random = 1;
    }

    void setMix (float mix) noexcept
    {
        dryWet = unit (mix, 0.5);
    }

    void setControl (std::size_t index, float value) noexcept
    {
        switch (index)
        {
        case 104: pitch = unit (value, 0.56632334); break;
        case 105: resonance = unit (value, 0.3); break;
        case 106: depth = unit (value, 0.52083331); break;
        case 107: rate = unit (value, 0.36); break;
        case 108: phaseOffset = twoPi * unit (value, 0.0); break;
        default: return;
        }
        if (index == 104 || index == 106 || index == 108)
            updateCoefficients();
    }

    static constexpr double twoPi = 6.28318530717958647692;
    static constexpr std::array<std::size_t, 4> stageCounts {4, 6, 8, 12};

private:
    float process (float input, std::size_t channel, float noise) noexcept
    {
        float signal = feedbackSign * static_cast<float> (input)
            + feedbackSign * static_cast<float> (resonance) * feedback[channel];
        const auto square = signal * signal;
        if (signal < -3.0F)
            signal = -1.0F;
        else if (signal > 3.0F)
            signal = 1.0F;
        else
            signal = ((square + 27.0F) * signal) / (9.0F * square + 27.0F);
        for (std::size_t stage = 0; stage < stageCount; ++stage)
        {
            auto& history = histories[channel][stage];
            history.delta = (((noise - signal) - history.input) - history.delta)
                * static_cast<float> (coefficient[channel]) + history.delta;
            history.input = signal;
            signal += history.delta;
        }
        feedback[channel] = signal - low[channel];
        low[channel] += (0.1F * static_cast<float> (coefficient[channel]))
            * feedback[channel];
        return finiteSample (signal);
    }

    void updateCoefficients() noexcept
    {
        for (std::size_t channel = 0; channel < 2; ++channel)
        {
            const auto target = targetCoefficient (channel);
            coefficientTarget[channel] = target;
            coefficientStep[channel] =
                (target - coefficient[channel]) / coefficientRampFrames;
            remaining[channel] = coefficientRampFrames;
        }
    }

    [[nodiscard]] float targetCoefficient (std::size_t channel) const noexcept
    {
        const auto phasePosition = phase + (channel == 1 ? static_cast<float> (phaseOffset / twoPi) : 0.0F);
        const auto wrapped = phasePosition - std::floor (phasePosition);
        const auto triangle = wrapped < 0.5 ? 4.0 * wrapped - 1.0
                                            : 3.0 - 4.0 * wrapped;
        const auto octave = static_cast<float> (triangle)
            * (48.0F * static_cast<float> (depth) - 24.0F);
        const auto approximation = fastPow2 (static_cast<float> (octave));
        const auto pitchHz = 20.0 * std::pow (1000.0, pitch);
        return 1.0F - std::exp (
            -static_cast<float> (twoPi) * static_cast<float> (pitchHz)
            * approximation / static_cast<float> (sampleRate));
    }

    struct AllpassHistory
    {
        float input = 0.0F, delta = 0.0F;
    };

    double sampleRate, pitch, resonance, depth, rate, phaseOffset, dryWet;
    bool sync;
    float feedbackSign;
    std::size_t stageCount;
    float phase = 0.0F, phaseAdvanceHz = 0.0F;
    std::size_t chunkFrame = 0;
    std::size_t coefficientRampFrames = std::max<std::size_t> (
        1, static_cast<std::size_t> (std::floor (
            static_cast<double> (64.0F / static_cast<float> (sampleRate))
            * static_cast<double> (static_cast<float> (sampleRate)))));
    std::array<float, 2> coefficient {}, coefficientTarget {}, coefficientStep {};
    std::array<std::size_t, 2> remaining {};
    std::array<float, 2> low {}, feedback {};
    std::uint64_t random = 1;
    std::array<std::array<AllpassHistory, 12>, 2> histories {};
};

struct NoiseGateState
{
    NoiseGateState (const NoiseGateConfig& config, double sampleRate)
        : rate (sampleRate),
          attack (pole (unit (config.attack, 0.045), sampleRate)),
          release (pole (unit (config.release, 0.315), sampleRate)),
          opening (std::pow (10.0, 3.0 * (unit (config.threshold, 0.5) - 1.0))),
          closing (opening * std::pow (
              10.0, 0.6 * (unit (config.hysteresis, 0.0) - 1.0))),
          dryWet (unit (config.dryWet, 0.5)),
          lowPass (filterPole (unit (config.lowPass, 1.0), sampleRate)),
          highPass (filterPole (unit (config.highPass, 0.0), sampleRate)),
          hold (roundNearestEven (sampleRate * time (unit (config.hold, 0.0))))
    {
        threshold = unit (config.threshold, 0.5);
        hysteresis = unit (config.hysteresis, 0.0);
    }

    void process (float& left, float& right) noexcept
    {
        const std::array<double, 2> input {finiteValue (left), finiteValue (right)};
        double detector = 0.0;
        for (std::size_t channel = 0; channel < input.size(); ++channel)
        {
            low[channel] += lowPass * (input[channel] - low[channel]);
            const auto difference = low[channel] - high[channel];
            high[channel] += highPass * difference;
            detector = std::max (detector, std::abs ((1.0 - highPass) * difference));
        }
        peak = std::max (detector, (1.0 - release) * peak);

        const auto previous = counter - 1;
        if (detector > opening || (peak > closing && previous > 0))
            counter = hold;
        else if (counter >= 0)
            counter = std::max (std::int64_t {-1}, previous - 1);

        if (counter >= 0)
            gain += attack * (1.0 - gain);
        else
            gain *= 1.0 - release;
        left = finiteSample (input[0] * (1.0 + dryWet * (gain - 1.0)));
        right = finiteSample (input[1] * (1.0 + dryWet * (gain - 1.0)));
    }

    void reset() noexcept
    {
        low = {};
        high = {};
        peak = gain = 0.0;
        counter = -1;
    }

    void setControl (std::size_t index, float value) noexcept
    {
        switch (index)
        {
        case 110: attack = pole (unit (value, 0.045), rate); break;
        case 111: hold = roundNearestEven (rate * time (unit (value, 0.0))); break;
        case 112: release = pole (unit (value, 0.315), rate); break;
        case 113:
        case 114:
            if (index == 113) threshold = unit (value, 0.5);
            else hysteresis = unit (value, 0.0);
            opening = std::pow (10.0, 3.0 * (threshold - 1.0));
            closing = opening * std::pow (10.0, 0.6 * (hysteresis - 1.0));
            break;
        case 115: dryWet = unit (value, 0.5); break;
        case 116: lowPass = filterPole (unit (value, 1.0), rate); break;
        case 117: highPass = filterPole (unit (value, 0.0), rate); break;
        default: break;
        }
    }

    static double time (double value) noexcept
    {
        return 0.0001 + 4.9999 * value * value;
    }

    static double pole (double value, double sampleRate) noexcept
    {
        return -std::expm1 (
            -twoPi / std::max (1.0, sampleRate * time (value)));
    }

    static double filterPole (double value, double sampleRate) noexcept
    {
        return -std::expm1 (
            -twoPi * 20.0 * std::pow (1000.0, value) / sampleRate);
    }

    static std::int64_t roundNearestEven (double value) noexcept
    {
        const auto lower = std::floor (value);
        const auto upper = std::ceil (value);
        if (value - lower < 0.5)
            return static_cast<std::int64_t> (lower);
        if (value - lower > 0.5)
            return static_cast<std::int64_t> (upper);
        return static_cast<std::int64_t> (
            std::fmod (lower, 2.0) == 0.0 ? lower : upper);
    }

    double rate, attack, release, opening, closing, dryWet, lowPass, highPass;
    double threshold = 0.5, hysteresis = 0.0;
    std::int64_t hold;
    std::array<double, 2> low {}, high {};
    double peak = 0.0, gain = 0.0;
    std::int64_t counter = -1;

private:
    static constexpr double twoPi = 6.28318530717958647692;
};

struct ModelDistortionState
{
    explicit ModelDistortionState (const ModelDistortionConfig& config, double rate)
        : sampleRate (rate),
          driveControl (unit (config.drive, 0.2)),
          kind (std::clamp (config.kind, 0, 24)),
          dryWet (unit (config.dryWet, 1.0)),
          inputTarget (gainValue (unit (config.inputGain, 0.3))),
          outputTarget (gainValue (unit (config.outputGain, 0.9))),
          oversampling (2, 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR,
                        false, false)
    {
        oversampling.initProcessing (512);
        const juce::dsp::ProcessSpec spec {
            sampleRate * oversamplingFactor, 512 * oversamplingFactor, 2};
        lowPass.prepare (spec);
        highPass.prepare (spec);
        lowPass.setMode (juce::dsp::LadderFilterMode::LPF24);
        highPass.setMode (juce::dsp::LadderFilterMode::HPF24);
        lowPass.setResonance (0.15F);
        highPass.setResonance (0.15F);
        lowPass.setDrive (1.2F);
        highPass.setDrive (1.2F);
        lowPass.setCutoffFrequencyHz (static_cast<float> (
            20.0 + 21980.0 * std::pow (unit (config.lowCut, 1.0), 4.0)));
        highPass.setCutoffFrequencyHz (static_cast<float> (
            20.0 + 21980.0 * std::pow (unit (config.highCut, 0.0), 4.0)));
        lowPass.reset();
        highPass.reset();
        dcCoefficient = static_cast<float> (
            1.0 - std::exp (-62.831855773925781 / (sampleRate * oversamplingFactor)));
        buildTable();
        if (kind == 6)
            warmTube();
    }

    void processBlock (float* left, float* right, std::size_t frames) noexcept
    {
        if (dryWet == 0.0)
            return;
        while (frames > 0)
        {
            const auto count = std::min<std::size_t> (frames, 512);
            processChunk (left, right, count);
            left += count;
            right += count;
            frames -= count;
        }
    }

    void reset() noexcept
    {
        oversampling.reset();
        lowPass.reset();
        highPass.reset();
        dc = 0.0F;
        held = {};
        reduceCounter = 0.0F;
        inputGain = 1.0F;
        outputGain = 1.0F;
        drive = 0.0F;
        rampRemaining = 512 * oversamplingFactor;
        tube = initialTube;
    }

    void setMix (float value) noexcept { dryWet = unit (value, 1.0); }

    void setControl (std::size_t index, float value) noexcept
    {
        switch (index)
        {
        case 75: driveControl = unit (value, 0.2); break;
        case 76: lowPass.setCutoffFrequencyHz (static_cast<float> (
            20.0 + 21980.0 * std::pow (unit (value, 1.0), 4.0))); break;
        case 77: highPass.setCutoffFrequencyHz (static_cast<float> (
            20.0 + 21980.0 * std::pow (unit (value, 0.0), 4.0))); break;
        case 78: inputTarget = gainValue (unit (value, 0.3)); break;
        case 79: outputTarget = gainValue (unit (value, 0.9)); break;
        case 80: setMix (value); break;
        default: break;
        }
    }

private:
    void processChunk (float* left, float* right, std::size_t frames) noexcept
    {
        const std::array<float*, 2> channels {left, right};
        juce::dsp::AudioBlock<float> input (
            channels.data(), channels.size(), 0, frames);
        auto upsampled = oversampling.processSamplesUp (input);
        const auto upFrames = upsampled.getNumSamples();
        if (upFrames == 0)
            return;
        auto* upLeft = upsampled.getChannelPointer (0);
        auto* upRight = upsampled.getChannelPointer (1);
        for (std::size_t frame = 0; frame < upFrames; ++frame)
        {
            advanceRamp (inputGain, inputTarget);
            advanceRamp (outputGain, outputTarget);
            advanceRamp (drive, static_cast<float> (driveControl));
            if (rampRemaining != 0)
                --rampRemaining;
            outputGainFrames[frame] = outputGain;
            const auto dryLeft = upLeft[frame], dryRight = upRight[frame];
            dry[0][frame] = dryLeft;
            dry[1][frame] = dryRight;
            float shapedLeft, shapedRight;
            if (kind == 6)
            {
                tubeProcess (inputGain * dryLeft, inputGain * dryRight, drive);
                shapedLeft = tube.output[0];
                shapedRight = tube.output[1];
            }
            else
            {
                shapedLeft = shape (inputGain * dryLeft, drive);
                shapedRight = shape (inputGain * dryRight, drive);
            }
            shapedLeft -= dc;
            dc += dcCoefficient * shapedLeft;
            shapedRight -= dc;
            dc += dcCoefficient * shapedRight;
            upLeft[frame] = shapedLeft;
            upRight[frame] = shapedRight;
            if (kind == 24)
            {
                reduceCounter += 0.01F + 0.99F * std::pow (1.0F - drive, 3.0F);
                if (reduceCounter >= 1.0F)
                {
                    reduceCounter -= 1.0F;
                    held = {upLeft[frame], upRight[frame]};
                }
                upLeft[frame] = held[0];
                upRight[frame] = held[1];
            }
        }
        juce::dsp::ProcessContextReplacing<float> context (upsampled);
        lowPass.process (context);
        highPass.process (context);
        for (std::size_t frame = 0; frame < upFrames; ++frame)
        {
            const auto wetLeft = outputGainFrames[frame] * upLeft[frame];
            const auto wetRight = outputGainFrames[frame] * upRight[frame];
            upLeft[frame] = finiteSample (
                (1.0 - dryWet) * dry[0][frame] + dryWet * wetLeft);
            upRight[frame] = finiteSample (
                (1.0 - dryWet) * dry[1][frame] + dryWet * wetRight);
        }
        oversampling.processSamplesDown (input);
    }

    static constexpr std::size_t oversamplingFactor = 4;
    static constexpr std::size_t tableSize = 2049;

    [[nodiscard]] static float gainValue (double normalized) noexcept
    {
        const auto value = 1.5835F * static_cast<float> (normalized);
        return 2.0F * value * value * value;
    }

    void advanceRamp (float& current, float target) noexcept
    {
        if (rampRemaining == 0)
        {
            current = target;
            return;
        }
        current += (target - current) / static_cast<float> (rampRemaining);
    }

    [[nodiscard]] static float clip (float value) noexcept
    {
        const auto x = 0.5F * (std::abs (value + 2.0F) - std::abs (value - 2.0F));
        return (((std::abs (x) * 0.0625F - 0.25F) * x * x) + 1.0F) * x;
    }

    [[nodiscard]] static float diodeCurrent (
        float input, float thermal, float saturation) noexcept
    {
        float current = 1.0e-12F;
        for (std::size_t iteration = 0; iteration < 5; ++iteration)
        {
            const auto next = std::max (0.0F, current
                - (((thermal * std::log (current + saturation)
                     + current * diodeResistance)
                    - thermal * std::log (saturation)) - input)
                    / (thermal / (current + saturation) + diodeResistance));
            if (std::abs (next - current) < 0.001F * next)
            {
                current = next;
                break;
            }
            current = next;
        }
        return current;
    }

    [[nodiscard]] static float diodeShape (float value, int model) noexcept
    {
        constexpr float resistance = diodeResistance;
        constexpr float scale = diodeScale;
        if (model == 1)
        {
            const auto positive = value >= 0.0F;
            const auto scaled = std::abs (value) * scale;
            const auto current = diodeCurrent (
                scaled, positive ? 0.05F : 0.049F,
                positive ? 5.09e-9F : 3.07e-9F);
            const auto shaped = (scaled - current * resistance) / scale;
            return positive ? shaped : -shaped;
        }
        if (model == 3)
        {
            const auto input = std::min (value, 2.0F);
            const auto scaled = -(input - 0.25F * input * input) * scale;
            return -(scaled - resistance * diodeCurrent (
                scaled - 4.0F, 0.049F, 3.07e-9F)) / scale;
        }
        const auto scaled = value * scale;
        return (scaled - resistance * diodeCurrent (
            scaled, 0.15F, 5.09e-9F)) / scale;
    }

    [[nodiscard]] static float base10Gain (float exponent) noexcept
    {
        return std::pow (10.0F, exponent);
    }

    void buildTable()
    {
        if (kind >= 1 && kind <= 5)
            for (std::size_t index = 0; index < table.size(); ++index)
            {
                const auto input = static_cast<float> (
                    static_cast<int> (index) - 1024) / 32.0F;
                if (kind == 2 || kind == 5)
                {
                    const auto t = input / 3.3F;
                    const auto a = kind == 2 ? 0.7407407760620117F
                                             : 0.9098918437957764F;
                    const auto b = kind == 2 ? 1.2592593431472778F
                                             : 1.0901081562042236F;
                    const auto difference =
                        1.0F / (a * std::exp (-2.0F * t) + b)
                        - 1.0F / (b * std::exp (2.0F * t) + a);
                    table[index] = kind == 2
                        ? 3.3F * difference : 32.0F * 3.3F * difference;
                }
                else
                    table[index] = diodeShape (input, kind);
            }
        else if (kind == 6)
            buildTubeTable();
    }

    void buildTubeTable()
    {
        constexpr float resistance = 500000.0F;
        constexpr float thermal = 0.16051363945F;
        constexpr float saturation = 0.00010000002F;
        tubeTable.resize (1999);
        for (std::size_t index = 0; index < tubeTable.size(); ++index)
        {
            const auto voltage = static_cast<float> (
                static_cast<int> (index) - 1000) / 100.0F;
            float current = 1.0e-12F;
            for (std::size_t iteration = 0; iteration < 12; ++iteration)
            {
                const auto next = std::max (1.0e-11F, current - (
                    ((std::log (current) * thermal + current * resistance)
                     - std::log (saturation) * thermal) - voltage)
                    / (thermal / current + resistance));
                if (std::abs (next - current) < next * 0.0001F)
                {
                    current = next;
                    break;
                }
                current = next;
            }
            const auto output = std::clamp (
                voltage - resistance * current, -4.0F, 1.0F);
            const auto square = output * output;
            tubeTable[index] = 0.321F * square * square
                + 2.7351F * output * square - 1.5452F * square
                - 61.7825F * output + 121.3769F;
        }
    }

    [[nodiscard]] float tableSample (float position) const noexcept
    {
        const auto index = std::clamp (
            static_cast<int> (position), 0, static_cast<int> (table.size() - 2));
        const auto fraction = std::clamp (
            position - static_cast<float> (index), 0.0F, 1.0F);
        return table[index] + (table[index + 1] - table[index]) * fraction;
    }

    [[nodiscard]] float tubeSample (float input) const noexcept
    {
        const auto position = std::clamp (
            1000.0F + input * 100.0F, 0.0F,
            static_cast<float> (tubeTable.size() - 2));
        const auto index = static_cast<std::size_t> (position);
        const auto fraction = position - static_cast<float> (index);
        return tubeTable[index]
            + (tubeTable[index + 1] - tubeTable[index]) * fraction;
    }

    void warmTube()
    {
        const auto frames = static_cast<std::size_t> (std::nearbyint (
            static_cast<float> (sampleRate) * oversamplingFactor));
        const auto step = 1.0F / static_cast<float> (frames - 1);
        float warmDrive = 0.0F;
        for (auto& value : tube.inLow) value += 1.0e-8F;
        for (auto& value : tube.outLow) value += 1.0e-8F;
        for (auto& value : tube.servo) value += 1.0e-8F;
        for (std::size_t frame = 0; frame < frames; ++frame)
        {
            warmDrive += step;
            tubeProcess (0.0F, 0.0F, warmDrive);
        }
        for (auto& value : tube.inLow) value -= 1.0e-8F;
        for (auto& value : tube.outLow) value -= 1.0e-8F;
        for (auto& value : tube.servo) value -= 1.0e-8F;
        initialTube = tube;
    }

    void tubeProcess (float left, float right, float currentDrive) noexcept
    {
        constexpr float resistance = 500000.0F;
        constexpr float h = 3500.0018F;
        const auto f = static_cast<float> (sampleRate) * oversamplingFactor;
        const auto inputPole = 1.0F - std::exp (-1.0F / (
            resistance * 1.7e-12F * f * 60.0F));
        const auto servoPole = std::exp (-1.0F / (
            (1.0F / (std::pow (2.0F, 2.3219280243F)
             * (1.0F / (1.0F / h + 0.00066666666F) * 6.28318548F)))
            * h * f));
        const auto outputPole = 1.0F - std::exp (-1.0F / (
            (1.0F / (std::pow (2.0F, 6.965784073F) * 3141592.75F))
            * 500000.0F * f));
        const auto gain = currentDrive * 1.6902757883F + 0.46415886283F;
        tube.inLow[0] += inputPole * (left * gain - tube.inLow[0]);
        tube.inLow[1] += inputPole * (right * gain - tube.inLow[1]);
        const auto oldServoLeft = tube.servo[0];
        const std::array<float, 2> shaped {
            tubeSample (tube.inLow[0] - oldServoLeft),
            tubeSample (tube.inLow[1] - oldServoLeft)};
        for (std::size_t channel = 0; channel < 2; ++channel)
        {
            tube.servo[channel] = servoPole * tube.servo[channel]
                - shaped[channel] * 1.0e-5F * h * (1.0F - servoPole);
            tube.outLow[channel] += outputPole
                * (shaped[channel] - tube.outLow[channel]);
            tube.output[channel] = shaped[channel] - tube.outLow[channel];
        }
    }

    [[nodiscard]] float shape (float input, float currentDrive) noexcept
    {
        const auto driveSquared = currentDrive * currentDrive;
        switch (kind)
        {
            case 0:
                return clip (input * (1.0F + 39.0F * driveSquared));
            case 1:
            case 2:
            case 3:
            case 4:
            case 5:
            {
                constexpr std::array<float, 5> driveScale {4.0F, 4.0F, 3.0F, 4.0F, 4.0F};
                const auto position = 1024.0F + 32.0F * input
                    * (1.0F + driveScale[kind - 1] * driveSquared);
                if (position <= 0.0F) return table.front();
                if (position >= tableSize - 1) return table.back();
                return tableSample (position);
            }
            case 6:
                return input;
            case 7:
            case 8:
            {
                const auto scaled = input * (1.0F + 19.0F * currentDrive
                    * currentDrive * currentDrive) * 20.1F;
                const auto low = kind == 7 ? -19.0F : -1.0F;
                if (scaled > 19.0F)
                    return (clip (scaled - 19.0F) + 19.0F) / 20.1F;
                if (scaled < low)
                    return (clip (scaled - low) + low) / 20.1F;
                return scaled / 20.1F;
            }
            case 9:
            case 10:
            {
                const auto scaled = input * base10Gain (
                    (59.0F * currentDrive + 1.0F) / 20.0F);
                if (kind == 9)
                {
                    const auto compressed = scaled * 16.0F;
                    const auto result = compressed > 2.0F
                        ? 3.0F - 1.0F / (compressed - 1.0F)
                        : compressed < -15.0F
                            ? -16.0F - 1.0F / (compressed + 14.0F)
                            : compressed;
                    return result / 16.0F;
                }
                return scaled >= 0.0F
                    ? 1.0F - 1.0F / (scaled + 1.0F)
                    : -1.0F - 1.0F / (scaled - 1.0F);
            }
            case 11:
                return std::clamp (clip (input * std::pow (
                    1.0F + driveSquared * 0.4F * 5.8129210472F, 3.0F)),
                    -1.0F, 1.0F);
            case 12:
            {
                const auto gain = std::pow (
                    1.0F + driveSquared * 0.5F * 5.8129210472F, 3.0F);
                const auto scaled = input * gain;
                return clip ((scaled - 3.0F * (scaled - clip (scaled)))
                             / clip (gain));
            }
            case 13:
            case 15:
            case 16:
            {
                const auto scale = kind == 15 ? 9.0F : 19.0F;
                const auto scaled = input * (1.0F + scale
                    * currentDrive * currentDrive * currentDrive);
                const auto lower = kind == 16 ? 0.0F : -1.0F;
                return std::clamp (scaled, lower, 1.0F);
            }
            case 14:
            {
                const auto scaled = std::clamp (input * base10Gain (
                    (1.0F + 59.0F * driveSquared) / 60.0F),
                    -1.5F, 1.5F);
                return scaled - 0.14814814925F * scaled * scaled * scaled;
            }
            case 17:
            case 18:
            {
                const auto gain = base10Gain (
                    (1.0F + 11.0F * currentDrive) / 12.0F);
                const auto width = std::pow (1.0F - gain / 30.0F, 2.0F);
                const auto scaled = input * gain;
                if (kind == 17)
                    return std::clamp (scaled, -width, 1.0F);
                const auto clipped = std::clamp (scaled, -1.0F, 1.0F);
                return clipped * width + std::abs (clipped) * (1.0F - width);
            }
            case 19:
            case 20:
            case 21:
            case 22:
            {
                const auto scale = kind == 19 ? 1.5F
                    : kind == 20 ? 3.0F
                    : 2.5F;
                const auto scaled = input * (1.0F + scale * driveSquared) + 1.0e-8F;
                if (kind == 19)
                    return scaled * scaled * std::sin (1.0F / (0.5F * scaled));
                if (kind == 20)
                    return 0.5F * scaled
                        + 0.5F * scaled * std::sin (1.0F / (0.5F * scaled));
                if (kind == 21)
                    return 0.8F * scaled + 0.2F * scaled * std::sin (20.0F * scaled);
                return 0.8F * scaled
                    + 0.2F * scaled * std::sin (40.0F * scaled * scaled * scaled);
            }
            case 23:
            {
                const auto release = 1.0F - currentDrive;
                const auto quantize = std::pow (
                    2.0F, 2.0F + 16.0F * std::pow (release, 2.5F));
                return std::floor (input * quantize) / quantize;
            }
            default:
                return input;
        }
    }

    static constexpr float diodeResistance = 4077.669921875F;
    static constexpr float diodeScale = 0.7281553149223328F;
    double sampleRate, driveControl, dryWet;
    int kind;
    float inputTarget, outputTarget, inputGain = 1.0F, outputGain = 1.0F;
    float drive = 0.0F, dc = 0.0F, dcCoefficient = 0.0F, reduceCounter = 0.0F;
    std::size_t rampRemaining = 512 * oversamplingFactor;
    std::array<float, 2> held {};
    std::array<std::array<float, 512 * oversamplingFactor>, 2> dry {};
    std::array<float, 512 * oversamplingFactor> outputGainFrames {};
    std::array<float, tableSize> table {};
    struct TubeState
    {
        std::array<float, 2> inLow {}, servo {}, outLow {}, output {};
    } tube, initialTube;
    std::vector<float> tubeTable;
    juce::dsp::Oversampling<float> oversampling;
    juce::dsp::LadderFilter<float> lowPass, highPass;
};

struct ChorusState
{
    void setWidth (float width) noexcept
    {
        const auto w = unit (width, 0.5);
        const auto offset = twoPi / 6.0 * w * w;
        rightSin = std::sin (offset);
        rightCos = std::cos (offset);
    }

    void setSpeed (float speed) noexcept
    {
        advance = twoPi * (0.1 + 0.9 * unit (speed, 0.3)) / rate;
    }

    void setDepth (float depth) noexcept
    {
        excursion = delayRate * (0.001 + 0.004 * unit (depth, 0.3));
    }

    ChorusState (const ChorusConfig& config, double sampleRate)
        : rate (sampleRate), delayRate (sampleRate / 1.02), centerFrames (0.015 * delayRate),
          delaySmoothing (-std::expm1 (-1.0 / (0.1 * sampleRate))),
          gains (mixGains (unit (config.dryWet, 0.25))),
          highPass (detail::BiquadResponse::Highpass, detail::frequencyAngle (72.0, sampleRate), 0.684),
          lowPass (detail::BiquadResponse::Lowpass, detail::frequencyAngle (2092.0, sampleRate), 1.33),
          delay (static_cast<std::size_t> (std::ceil (centerFrames + 0.005 * sampleRate)) + 2)
    {
        setDepth (config.depth);
        setSpeed (config.speed);
        setWidth (config.stereoWidth);
        settled = config.settled;
        settle();
    }

    // tropic: fixes.py, "Equator 1's chorus starts settled": it has run since the preset came, so no note hears its line fill
    bool settled = false;
    void settle() noexcept
    {
        center = settled ? centerFrames : 0.0;
        sine = settled ? std::sin (phase) : 0.0;
        cosine = settled ? std::cos (phase) : 0.0;
    }

    void processBlock (float* left, float* right, std::size_t frames) noexcept
    {
        // tropic: no early return at mix 0. Studio's chorus runs on, its delay line filled and its sweep moving, so a
        // mix turned up later finds it where Studio's is (fixes.py, "the chorus runs with its mix at 0")
        for (std::size_t i = 0; i < frames; ++i)
        {
            // Smooth the shared oscillator so live Width edits keep the delay history.
            center += delaySmoothing * (centerFrames - center);
            sine += delaySmoothing * (std::sin (phase) - sine);
            cosine += delaySmoothing * (std::cos (phase) - cosine);
            left[i] = process (left[i], 0, sine, cosine);
            right[i] = process (right[i], 1, sine * rightCos + cosine * rightSin,
                                cosine * rightCos - sine * rightSin);
            if (++write == delay.size())
                write = 0;
            phase += advance;
            if (phase >= twoPi)
                phase -= twoPi;
        }
    }

    void reset() noexcept
    {
        std::fill (delay.begin(), delay.end(), std::array<float, 2> {});
        write = 0;
        phase = 0.0;
        settle();
        previousInput = {};
        histories = {};
    }

    float process (float input, std::size_t channel, double s, double c) noexcept
    {
        constexpr double direct = 0.300365;
        constexpr double directHighShelf = 0.025;
        constexpr double delayed = 0.9524;
        const double dry = finiteValue (input);
        const double directInput =
            dry - directHighShelf * (dry - previousInput[channel]);
        previousInput[channel] = dry;
        auto& history = histories[channel];
        const double filtered = lowPass.process (highPass.process (dry, history[0]), history[1]);
        delay[write][channel] = finiteSample (filtered);
        if (gains[1] == 0.0)
            return finiteSample (gains[0] * dry);   // tropic: at mix 0 the line is filled, its taps not read (the same sound)
        double tap = 0.0;
        // Three reads of the same delay line, 120 degrees apart.
        constexpr double sin120 = 0.8660254037844386;
        for (const double modulation : {s, -0.5 * s + sin120 * c, -0.5 * s - sin120 * c})
        {
            const double frames = center + excursion * modulation;
            const auto offset = static_cast<std::size_t> (frames);
            const auto a = write >= offset ? write - offset : write + delay.size() - offset;
            const auto b = a == 0 ? delay.size() - 1 : a - 1;
            const double fraction = frames - static_cast<double> (offset);
            tap += (1.0 - fraction) * delay[a][channel] + fraction * delay[b][channel];
        }
        return finiteSample (
            gains[0] * dry + gains[1] * (direct * directInput + delayed * tap));
    }

    static std::array<double, 2> mixGains (double mix) noexcept
    {
        // A fully wet reference still has a direct path. These gains blend the two measured endpoints.
        constexpr std::array stops {0.0, 0.125, 0.25, 0.5, 0.75, 0.875, 1.0};
        constexpr std::array dry {1.0, 0.939963, 0.855100, 0.621729, 0.325794, 0.164320, 0.0};
        constexpr std::array wet {0.0, 0.158058, 0.316152, 0.610870, 0.847538, 0.935520, 1.0};   // tropic: Studio's wet end (fit 1.003)
        const auto high = static_cast<std::size_t> (std::lower_bound (
            stops.begin() + 1, stops.end(), mix) - stops.begin());
        const auto low = high - 1;
        const double t = (mix - stops[low]) / (stops[high] - stops[low]);
        // tropic: Studio's chorus mixes by this table alone, with no gain over it (fixes.py, "the chorus's mix as Studio's")
        return {
            dry[low] + t * (dry[high] - dry[low]),
            wet[low] + t * (wet[high] - wet[low])
        };
    }

    static constexpr double twoPi = 6.28318530717958647692;
    double rate, delayRate, centerFrames, excursion, advance, rightSin, rightCos, delaySmoothing;
    std::array<double, 2> gains;
    detail::Biquad highPass, lowPass;
    std::array<std::array<detail::Biquad::History, 2>, 2> histories {};
    std::vector<std::array<float, 2>> delay;
    std::size_t write = 0;
    double phase = 0.0, center = 0.0, sine = 0.0, cosine = 0.0;
    std::array<double, 2> previousInput {};
};

constexpr double minimumTempo = 30.0;
// tropic: fixes.py, "a synced delay's note lengths", in both Equators: 29 from nothing to 16 beats, a half going to the
// even one
double delayBeats (double raw) noexcept
{
    const auto step = static_cast<int> (std::nearbyint (28.0 * raw));
    constexpr double third[] {1.0, 4.0 / 3.0, 1.5};
    const auto stop = 28 - step;   // counted from the longest, as the synced LFO's are
    return step == 0 ? 0.0 : 16.0 * std::exp2 (-std::ceil (stop / 3.0)) * third[(3 - stop % 3) % 3];
}

double modelSeconds (double seconds, int model) noexcept
{
    // Use the median tape offset instead of a different starting phase on each reset.
    if (model == 2)
        return std::clamp (seconds + 0.00125, 0.005, 4.0);
    return std::max (0.005, seconds);
}

// Keep the synth's 512-frame history origin when a caller splits a render block.
constexpr int grainBlockFrames = 512;

struct GrainTiming
{
    float seconds, hz, duration;
};

GrainTiming grainTiming (const GrainDelayConfig& settings, bool sync, double bpm) noexcept
{
    const auto time = static_cast<float> (unit (settings.time, 0.1157894730567932));
    const auto rate = static_cast<float> (unit (settings.rate, 0.2));
    float seconds = 0.1F + 1.9F * time;
    float hz = 50.0F * rate;
    if (sync)
    {
        // Each octave has a straight, triplet and dotted division. Rate runs in reverse.
        const auto division = [bpm] (int index)
        {
            constexpr std::array factors {1.0F, 4.0F / 3.0F, 1.5F};
            return (240.0F / static_cast<float> (bpm))
                * std::ldexp (factors[index % 3], index / 3 - 7);
        };
        const int timeIndex = static_cast<int> (std::nearbyint (28.0F * time));
        const int rateIndex = static_cast<int> (std::nearbyint (28.0F * rate));
        seconds = timeIndex == 0 ? 0.1F : std::max (0.1F, division (timeIndex - 1));
        hz = rateIndex == 0 ? 0.0F : std::min (50.0F, 1.0F / division (28 - rateIndex));
    }
    const auto intervals = 0.1F + 3.9F * static_cast<float> (unit (settings.density, 0.6));
    return {seconds, hz, intervals / std::max (1.0F, hz)};
}

std::size_t delayFramesAt (const EffectSlotConfig& config, double rate) noexcept
{
    if (config.type == EffectType::Flanger)
        return flangerRingFrames (rate);
    if (config.type == EffectType::GrainDelay)
    {
        // Bound the reverse speed by five samples per frame, plus one for the write head.
        // Both envelope stages have a 1 ms minimum and an extra endpoint sample.
        const auto timing = grainTiming (config.grainDelay, config.delay.sync, minimumTempo);
        const auto span = std::min (timing.seconds, timing.duration) + 0.002;
        return static_cast<std::size_t> (std::ceil (rate * timing.seconds + 6.0 * (rate * span + 2)))
            + grainBlockFrames + 3;
    }
    auto frames = 1.0;
    for (std::size_t channel = 0; channel < 2; ++channel)
    {
        const auto raw = unit (config.delay.length[
            (config.type == EffectType::SimpleDelay && ! config.delay.legacy) || config.delay.link ? 1 : channel], 0.25);
        auto seconds = config.delay.sync ? delayBeats (raw) * 60.0 / minimumTempo : 2.0 * raw;
        if (config.type == EffectType::ModelDelay)
            seconds = modelSeconds (seconds, config.modelDelay.model);
        frames = std::max (frames, rate * seconds);
    }
    return static_cast<std::size_t> (std::ceil (frames)) + 3;
}

// tropic: room for the time as set, and for as far as its routes turn it, up to a quarter of the longest delay there is
// (fixes.py, "a delay has room for its routes")
std::size_t delayStorageFrames (const EffectSlotConfig& config, double rate) noexcept
{
    const auto set = delayFramesAt (config, rate);
    if (config.delayReach <= 0.0 || config.type == EffectType::Flanger)
        return set;
    auto far = config;
    far.grainDelay.time = std::max (unit (config.grainDelay.time, 0.1157894730567932), config.delayReach);
    for (auto& length : far.delay.length)
        length = std::max (unit (length, 0.25), config.delayReach);
    return std::max (set, std::min (delayFramesAt (far, rate), maximumSimpleDelayRingFrames / 4));
}
} // namespace

SimpleDelayStoragePlan planSimpleDelayStorage (
    const RuntimeEffectChain& config, double sampleRate) noexcept
{
    const auto rate = sampleRateOrDefault (sampleRate);
    SimpleDelayStoragePlan plan;
    for (std::size_t slot = 0; slot < config.slots.size(); ++slot)
    {
        const auto& effect = config.slots[slot];
        if (! effect.enabled
            || (effect.type != EffectType::SimpleDelay
                && effect.type != EffectType::ModelDelay
                && effect.type != EffectType::GrainDelay
                && effect.type != EffectType::Flanger))
            continue;
        const auto frames = delayStorageFrames (effect, rate);
        if (frames > maximumSimpleDelayRingFrames
            || frames > maximumSimpleDelayRackFrames - plan.totalFrames)
        {
            plan.exceededSlot = slot + 1;
            return plan;
        }
        plan.totalFrames += frames;
    }
    for (std::size_t row = 0; row < config.performance.size(); ++row)
    {
        const auto& effect = config.performance[row];
        if (! effect.enabled || (effect.type != EffectType::SimpleDelay && effect.type != EffectType::ModelDelay
            && effect.type != EffectType::GrainDelay && effect.type != EffectType::Flanger))
            continue;
        const auto frames = delayStorageFrames (effect, rate);
        if (frames > maximumSimpleDelayRingFrames
            || frames > maximumSimpleDelayRackFrames - plan.totalFrames)
        {
            plan.exceededSlot = config.slots.size() + row + 1;
            return plan;
        }
        plan.totalFrames += frames;
    }
    plan.valid = true;
    return plan;
}

namespace
{

struct DelayLine
{
    explicit DelayLine (std::size_t frames)
        : history (std::max<std::size_t> (frames, 3))
    {
    }

    double read (std::size_t channel, double frames, std::size_t currentBlockFrames = 0,
                 bool cubic = false) const noexcept
    {
        const auto size = history.size();
        frames = std::clamp (frames, 1.0, static_cast<double> (size - 2));
        const auto offset = static_cast<std::size_t> (frames);
        const auto fraction = frames - static_cast<double> (offset);
        const auto index = head >= offset ? head - offset : head + size - offset;
        const auto next = (index == 0 ? size : index) - 1;
        // Model taps read the preceding blocks. Check both sides of a fractional tap.
        const double a = offset <= valid && offset > currentBlockFrames ? history[index][channel] : 0.0;
        const double b = offset < valid && offset >= currentBlockFrames ? history[next][channel] : 0.0;
        const auto linear = a + fraction * (b - a);
        if (! cubic || fraction == 0.0)
            return linear;
        // Four-point Lagrange interpolation preserves the highs as the tape head moves.
        const double before = offset - 1 <= valid && offset - 1 > currentBlockFrames
            ? history[(index + 1) % size][channel] : 0.0;
        const double after = offset + 2 <= valid && offset + 2 > currentBlockFrames
            ? history[(next == 0 ? size : next) - 1][channel] : 0.0;
        return linear + fraction * (fraction - 1.0) / 6.0
            * ((2.0 - fraction) * (before - 2.0 * a + b) + (1.0 + fraction) * (a - 2.0 * b + after));
    }

    void write (double left, double right) noexcept
    {
        history[head] = {finiteSample (left), finiteSample (right)};
        const auto size = history.size();
        if (++head == size)
            head = 0;
        if (valid < size)
            ++valid;
    }

    void reset() noexcept { head = valid = 0; }

    std::vector<std::array<float, 2>> history;
    std::size_t head = 0, valid = 0;
};

struct GrainDelayState
{
    struct Grain
    {
        double position;
        float step, left, right;
        int age, peak, end;
    };

    GrainDelayState (const EffectSlotConfig& config, double rate)
        : line (delayStorageFrames (config, rate)), settings (config.grainDelay),
          sync (config.delay.sync), sampleRate (static_cast<float> (rate)),
          dcPole (std::exp (-100.0F * static_cast<float> (detail::pi) / sampleRate))
    {
        dry = mixerGain (static_cast<float> (unit (settings.dry, 1.0)));
        wet = mixerGain (static_cast<float> (unit (settings.wet, 0.4)));
        feedback = static_cast<float> (unit (settings.feedback, 0.15));
        tilt = static_cast<float> (unit (settings.tilt, 0.5));
        width = static_cast<float> (unit (settings.width, 0.4));
        detune = 1.0F + static_cast<float> (unit (settings.detune, 0.0));
        const auto semitones = 24.0F * static_cast<float> (unit (settings.pitch, 1.0)) - 12.0F;
        // The pitch curve approximates exp(x) with six squarings. Exact octaves drift from it.
        const auto x = (semitones / 12.0F) * std::log (2.0F);
        pitch = (128.0F + x) / (128.0F - x);
        for (int i = 0; i < 6; ++i)
            pitch *= pitch;
        pitch *= 440.0F;
        prepareTempo (120.0);
    }

    void prepareTempo (double bpm) noexcept
    {
        bpm = std::isfinite (bpm) && bpm > 0.0 ? std::max (minimumTempo, bpm) : 120.0;
        if (tempo == bpm || (tempo != 0.0 && ! sync))
            return;
        tempo = bpm;
        const auto [seconds, hz, length] = grainTiming (settings, sync, bpm);
        // tropic: a new time is reached along a straight line of 0.1 s (fixes.py, "the grain delay's time slides")
        const auto next = seconds * sampleRate;
        if (target < 0.0F)
            delay = next;
        else if (next != target)
        {
            slideLeft = std::max (1, static_cast<int> (0.1F * sampleRate));
            slideStep = (next - delay) / static_cast<float> (slideLeft);
        }
        target = next;
        period = hz > 0.0F ? std::max (1.0, std::floor (static_cast<double> (sampleRate / hz)) - 1.0)
                           : 0.0;
        countdown = std::min (countdown, period);
        gain = hz > 0.0F ? std::min (1.0F, (2.0F / hz) * (1.0F / length)) : 0.0F;
        const auto frames = std::floor (target);   // tropic: a new grain starts by the new time
        const auto duration = std::min (frames / sampleRate, length);
        const auto attack = std::max (0.001F, duration * tilt);
        peak = 1 + static_cast<int> (attack * sampleRate);
        end = peak + 1 + static_cast<int> (std::max (0.001F, duration - attack) * sampleRate);
        start = std::min (frames - 0.001F * frames, sampleRate * length);
        range = frames - start;
        spread = frames > 0.0F ? (0.5F * seconds / (frames / sampleRate))
            * static_cast<float> (unit (settings.spread, 0.5)) : 0.0F;
    }

    float random() noexcept
    {
        return std::min (1.0F - std::numeric_limits<float>::epsilon(),
                         static_cast<float> (generator() >> 16) * 0x1p-32F);
    }

    void launch() noexcept
    {
        // Each pair shares one start jitter. Each grain draws its own position, speed and pan.
        const auto jitter = 0.001F * random();
        const auto low = 1.0F / detune;
        constexpr auto halfPi = static_cast<float> (detail::pi / 2.0);
        const auto panGain = [this] (float angle)
        {
            // Normalize the fourth-order cosine so the opposite channel reaches zero.
            constexpr auto scale = 1.0 / ((detail::pi * detail::pi / 4.0)
                * (1.0 - detail::pi * detail::pi / 48.0));
            const auto square = angle * angle;
            return gain * (1.0F - square * (static_cast<float> (scale)
                - static_cast<float> (scale / 12.0) * square));
        };
        for (int side = 0; side < 2; ++side)
        {
            const auto position = start + range * std::min (1.0F, jitter + 0.999F * spread * random());
            // Convert the detuned frequency to the read step at the delay line's sample rate.
            const auto speed = pitch * (low + (detune - low) * random())
                * (sampleRate / (440.0F * sampleRate));
            const auto pan = width * random();
            const auto angle = halfPi * (side == 0 ? pan : 1.0F - pan);
            if (active < grains.size())
                grains[active++] = {position, speed, panGain (angle), panGain (halfPi - angle),
                                    0, peak, end};
        }
    }

    void process (float& left, float& right) noexcept
    {
        if (period > 0.0 && countdown == 0.0)
        {
            launch();
            countdown = period;
        }
        if (countdown > 0.0)
            --countdown;
        std::array<float, 2> output {};
        for (std::size_t i = 0; i < active;)
        {
            auto& grain = grains[i];
            const float window = grain.age < grain.peak
                ? static_cast<float> (grain.age) / grain.peak
                : static_cast<float> (grain.end - grain.age) / (grain.end - grain.peak);
            // Positions refer to the last written sample before this render block.
            const float offset = delay - static_cast<float> (grain.position);
            if (offset >= 0.0F)
            {
                const auto tap = blockOffset + 1.0 + offset;
                output[0] += (2.0F * window * grain.left) * static_cast<float> (line.read (0, tap));
                output[1] += (2.0F * window * grain.right) * static_cast<float> (line.read (1, tap));
            }
            grain.position -= grain.step;
            if (++grain.age == grain.end)
                grain = grains[--active];
            else
                ++i;
        }
        if (slideLeft > 0)   // tropic: as above
            delay = --slideLeft > 0 ? delay + slideStep : target;
        if (++blockOffset == grainBlockFrames)
        {
            blockOffset = 0;
            for (std::size_t i = 0; i < active; ++i)
                grains[i].position -= grainBlockFrames;
        }
        const std::array<float, 2> input {finiteSample (left), finiteSample (right)};
        std::array<float, 2> nextInput {};
        for (std::size_t ch = 0; ch < 2; ++ch)
        {
            const auto sum = input[ch] + feedback * output[ch];
            const auto filtered = finiteSample (sum - previousInput[ch] + dcPole * previousOutput[ch]);
            previousInput[ch] = sum;
            previousOutput[ch] = filtered;
            // This soft clip has unit slope at zero and a flat slope at both limits.
            const auto x = std::clamp (filtered * (8.0F / 15.0F), -1.0F, 1.0F);
            const auto square = x * x;
            nextInput[ch] = x * (1.875F + square * (-1.25F + 0.375F * square));
        }
        line.write (nextInput[0], nextInput[1]);
        left = finiteSample (dry * input[0] + wet * output[0]);
        right = finiteSample (dry * input[1] + wet * output[1]);
    }

    void set (const std::array<float, 11>& values) noexcept
    {
        settings.time = unit (values[0], 0.1157894730567932);
        settings.rate = unit (values[1], 0.2);
        settings.density = unit (values[2], 0.6);
        settings.tilt = unit (values[3], 0.5);
        settings.spread = unit (values[4], 0.5);
        settings.detune = unit (values[5], 0.0);
        settings.pitch = unit (values[6], 1.0);
        settings.width = unit (values[7], 0.4);
        settings.dry = unit (values[8], 1.0);
        settings.wet = unit (values[9], 0.4);
        settings.feedback = unit (values[10], 0.15);
        dry = mixerGain (static_cast<float> (settings.dry));
        wet = mixerGain (static_cast<float> (settings.wet));
        feedback = static_cast<float> (settings.feedback);
        tilt = static_cast<float> (settings.tilt);
        width = static_cast<float> (settings.width);
        detune = 1.0F + static_cast<float> (settings.detune);
        const auto semitones =
            24.0F * static_cast<float> (settings.pitch) - 12.0F;
        const auto x = (semitones / 12.0F) * std::log (2.0F);
        pitch = (128.0F + x) / (128.0F - x);
        for (int index = 0; index < 6; ++index)
            pitch *= pitch;
        pitch *= 440.0F;
        tempo = 0.0;
    }

    void reset() noexcept
    {
        line.reset();
        generator.seed (1);
        slideLeft = 0;   // tropic: as above
        delay = target;
        active = 0;
        countdown = 0.0;
        blockOffset = 0;
        previousInput = previousOutput = {};
    }

    DelayLine line;
    GrainDelayConfig settings;
    bool sync;
    float sampleRate, dcPole;
    double tempo = 0.0, period = 0.0, countdown = 0.0;
    float dry, wet, feedback, width, tilt, detune, pitch;
    float delay = 0.0F, gain, start, range, spread;
    float target = -1.0F, slideStep = 0.0F;   // tropic: as above
    int slideLeft = 0;
    int peak, end, blockOffset = 0;
    std::array<float, 2> previousInput {}, previousOutput {};
    std::linear_congruential_engine<std::uint64_t, 0x5deece66dULL, 11, 1ULL << 48> generator {1};
    std::array<Grain, 100> grains {};
    std::size_t active = 0;
};

struct FlangerState
{
    explicit FlangerState (const FlangerConfig& config, double rate)
        : sampleRate (static_cast<float> (rate)),
          maximumDelay (std::max (2.0F, sampleRate * 0.01F)),
          baseDelay (std::clamp (
              sampleRate * (static_cast<float> (unit (config.position, 0.3)) * 0.01F),
              0.0F, maximumDelay)),
          delaySpan (maximumDelay * static_cast<float> (unit (config.depth, 0.25))),
          feedback (std::sqrt (static_cast<float> (unit (config.feedback, 0.65)))),
          inputGain (std::sqrt (1.0F - 0.95F * feedback)),
          highPass (std::min (1.0F, 251.32742309570312F / sampleRate)),
          sign (config.mode ? -1.0F : 1.0F),
          cross (0.5F - 0.5F * static_cast<float> (unit (config.stereoWidth, 1.0))),
          mix (static_cast<float> (unit (config.dryWet, 0.5))),
          phaseOffset (static_cast<float> (unit (config.phase, 0.0))),
          ringSize (flangerRingFrames (rate))
    {
        for (auto& channel : ring)
            channel.resize (ringSize);
        ringMask = ringSize - 1;
        const auto exponent = static_cast<float> (
            std::log (5.0F / 0.1F) / std::log (2.0F));
        const auto hz = std::pow (
            std::pow (2.0F, exponent),
            static_cast<float> (unit (config.rate, 0.4099999964237213)))
            * std::pow (
                2.0F, static_cast<float> (std::log (0.1F) / std::log (2.0F)));
        phaseIncrement = std::clamp (hz / sampleRate, 0.0F, 1.0F);
        delaySlew = std::min (1.0F, 8.0F * phaseIncrement);
    }

    void processBlock (float* left, float* right, std::size_t frames) noexcept
    {
        for (std::size_t frame = 0; frame < frames; ++frame)
        {
            write = (write + 1U) & ringMask;
            phase = std::fmod (phase + phaseIncrement, 1.0F);
            const auto rightSweep = std::fmod (phase + phaseOffset, 1.0F);
            delay[0] += (target (phase) - delay[0]) * delaySlew;
            delay[1] += (target (rightSweep) - delay[1]) * delaySlew;

            const auto tapLeft = tap (0);
            const auto tapRight = tap (1);
            const auto fixedLeft = ring[0][(write - 2U) & ringMask];
            const auto fixedRight = ring[1][(write - 2U) & ringMask];
            const auto same = 1.0F - cross;
            const auto inputLeft = left[frame], inputRight = right[frame];
            left[frame] = finiteSample (
                inputLeft * (1.0F - mix)
                + ((tapRight * cross + tapLeft * same) + fixedLeft) * (0.5F * mix));
            right[frame] = finiteSample (
                inputRight * (1.0F - mix)
                + ((tapRight * same + tapLeft * cross) + fixedRight) * (0.5F * mix));
            ring[0][write] = feedbackSample (
                inputLeft * inputGain + feedback * tapLeft, 0);
            ring[1][write] = feedbackSample (
                inputRight * inputGain + feedback * tapRight, 1);
        }
    }

    void reset() noexcept
    {
        for (auto& channel : ring)
            std::fill (channel.begin(), channel.end(), 0.0F);
        write = 0;
        phase = 0.0F;
        delay = {};
        dc = {};
    }

    void setMix (float value) noexcept
    {
        mix = static_cast<float> (unit (value, 0.5));
    }

    void setControl (std::size_t index, float value) noexcept
    {
        switch (index)
        {
        case 96:
        {
            const auto hz = 0.1F * std::pow (50.0F, static_cast<float> (unit (value, 0.41)));
            phaseIncrement = std::clamp (hz / sampleRate, 0.0F, 1.0F);
            delaySlew = std::min (1.0F, 8.0F * phaseIncrement);
            break;
        }
        case 97: delaySpan = maximumDelay * static_cast<float> (unit (value, 0.25)); break;
        case 98: baseDelay = std::min (maximumDelay, sampleRate * 0.01F
            * static_cast<float> (unit (value, 0.3))); break;
        case 99:
            feedback = std::sqrt (static_cast<float> (unit (value, 0.65)));
            inputGain = std::sqrt (1.0F - 0.95F * feedback);
            break;
        case 100: cross = 0.5F - 0.5F * static_cast<float> (unit (value, 1.0)); break;
        case 101: phaseOffset = static_cast<float> (unit (value, 0.0)); break;
        default: break;
        }
    }

private:
    [[nodiscard]] float wave (float phaseValue) const noexcept
    {
        auto angle = std::abs (phaseValue * 6.2831854820251465F);
        angle = std::clamp (
            angle - std::trunc (angle * 0.15915493667125702F) * 6.2831854820251465F,
            0.0F, 6.2831850051879883F);
        const auto quadrant = std::min (
            3, static_cast<int> (std::trunc (angle * 0.63661974668502808F)));
        const auto triangle = quadrant == 0 ? angle
            : quadrant == 1 ? 3.1415927410125732F - angle
            : quadrant == 2 ? angle - 3.1415927410125732F
                            : 6.2831850051879883F - angle;
        return (1.0F - triangle * triangle * 0.40528473258018494F)
            * (quadrant == 0 || quadrant == 3 ? 1.0F : -1.0F);
    }

    [[nodiscard]] float target (float phaseValue) const noexcept
    {
        return (0.5F * (wave (phaseValue) + 1.0F)) * delaySpan + baseDelay;
    }

    [[nodiscard]] float read (std::size_t channel, int index) const noexcept
    {
        return ring[channel][static_cast<std::size_t> (index) & ringMask];
    }

    [[nodiscard]] float tap (std::size_t channel) const noexcept
    {
        const auto position =
            static_cast<float> (write) - delay[channel] - 2.0F;
        const auto index = static_cast<int> (std::floor (position));
        const auto fraction = position - static_cast<float> (index);
        const auto a = read (channel, index - 1);
        const auto b = read (channel, index);
        const auto c = read (channel, index + 1);
        const auto d = read (channel, index + 2);
        constexpr auto oneThird = 0.3333333432674408F;
        constexpr auto oneSixth = 0.1666666716337204F;
        const auto A = 0.5F * (b - c) + (d - a) * oneSixth;
        const auto B = 0.5F * (c + a) - b;
        const auto C = (c - a * oneThird) - b * 0.5F - d * oneSixth;
        return sign * (((A * fraction + B) * fraction + C) * fraction + b);
    }

    [[nodiscard]] float feedbackSample (float input, std::size_t channel) noexcept
    {
        const auto clipped = 0.5F * (std::abs (input + 2.0F)
                                     - std::abs (input - 2.0F));
        const auto shaped = ((std::abs (clipped) * 0.0625F - 0.25F)
                             * (clipped * clipped) + 1.0F) * clipped;
        const auto filtered = shaped - dc[channel];
        dc[channel] += highPass * filtered;
        return filtered;
    }

    float sampleRate = 48000.0F;
    float maximumDelay = 480.0F, baseDelay = 0.0F, delaySpan = 0.0F;
    float feedback = 0.0F, inputGain = 1.0F, highPass = 0.0F;
    float sign = 1.0F, cross = 0.0F, mix = 0.5F, phaseOffset = 0.0F;
    std::size_t ringSize = 0, ringMask = 0, write = 0;
    float phase = 0.0F, phaseIncrement = 0.0F, delaySlew = 0.0F;
    std::array<float, 2> delay {}, dc {};
    std::array<std::vector<float>, 2> ring {};
};

double loopGain (double raw, double fallback) noexcept
{
    return std::min (0.999, unit (raw, fallback));
}

constexpr double modelPingPongFeedbackGain = 0.8;
constexpr double modelPassQ = 1.212;

// tropic: how soon the tape gives way; it was 2, and a driven echo came out 6 dB too soft (fixes.py, "how soon the tape saturates")
constexpr double tapeKnee = 0.75;

struct DelayState
{
    DelayState (const EffectSlotConfig& config, double sampleRate)
        : line (delayStorageFrames (config, sampleRate)),
          kind (config.type), timing (config.delay), rate (sampleRate)
    {
        if (kind == EffectType::SimpleDelay)
            for (std::size_t ch = 0; ch < 2; ++ch)
            {
                dry[ch] = 1.0;
                const auto side = timing.legacy && ! timing.link ? ch : 1;   // tropic: Equator 1 has one for each side
                wet[ch] = unit (config.simpleDelay.wet[side], 0.6);
                feedback[ch] = unit (config.simpleDelay.feedback[side], 0.1);
            }
        else if (kind == EffectType::ModelDelay)
        {
            const auto& model = config.modelDelay;
            wet.fill (unit (model.wet, 0.5));
            dry.fill (1.0 - wet[0]);
            feedback.fill (loopGain (model.feedback, 0.1));
            pingPong = model.pingPong;
            modelType = std::clamp (model.model, 0, 2);
            // tropic: full Crossover sends the channel average back to both lines in all three models; 1 and 2 swapped the sides
            // (fixes.py, "the delay's crossover is the same in all its models")
            cross = 0.5 * unit (model.crossover, 0.0);
            width = unit (model.width, 1.0);
            driveGain = std::pow (10.0, unit (model.drive, 0.0));
            inputGain = std::pow (modelType == 2 ? 10.3 : 10.0, unit (model.inputGain, 0.0));
            const auto slew = unit (model.slew, 0.5);
            const auto filterAngle = [this] (double raw) { return detail::frequencyAngle (frequency (raw), rate); };
            highPass = detail::Biquad (detail::BiquadResponse::Highpass,
                filterAngle (unit (model.highPass, 0.0)), modelPassQ);
            lowPass = detail::Biquad (detail::BiquadResponse::Lowpass,
                filterAngle (unit (model.lowPass, 1.0)), modelPassQ);
            modelDcCoefficient = 1.0 - std::exp (-2.0 * detail::pi * 10.0 / rate);
            if (modelType != 2)
            {
                // At 48 kHz the Model 1 glide changes in steps of 16 frames.
                const auto slewFrames = modelType == 0 ? 1229.0 : 81.0 + 16.0 * std::floor (624.0 * slew);
                tapSpeed = std::min (1.0, 48000.0 / (rate * slewFrames));
                if (modelType == 1)
                    holdShare = 1.0 / (1.0 + 15.0 * unit (model.tone, 1.0));
                else
                    wordSteps = wordStepsAt (unit (model.tone, 1.0));
                const auto angle = modelType == 1 ? detail::frequencyAngle (10000.0, rate) : 0.8 * detail::pi;
                tone = detail::Biquad (detail::BiquadResponse::Lowpass, angle, butterworth);
                driveSlope = std::hypot (0.3, 0.6 * driveGain);
            }
            else
            {
                const auto speed = [this, slew] (double span)
                {
                    const auto ms = std::floor (3.0 + span * slew);
                    return 1.0 / std::max (32.0, rate * ms * 0.001);
                };
                tapSpeed = speed (997.0);
                reverseSpeed = speed (1997.0);
                const auto cutoff = 1000.0 + 6500.0 * unit (model.tone, 1.0);
                tone = detail::Biquad (detail::BiquadResponse::Lowpass,
                    detail::frequencyAngle (cutoff, rate), butterworth);
                const auto shelf = detail::frequencyAngle (500.0, rate);
                emphasis = detail::Biquad (detail::BiquadResponse::HighShelf, shelf, 0.5, 6.0);
                deEmphasis = detail::Biquad (detail::BiquadResponse::HighShelf, shelf, 0.5, -6.0);
            }
        }
        prepareTempo (120.0);
    }

    void prepareTempo (double bpm) noexcept
    {
        bpm = std::isfinite (bpm) && bpm > 0.0 ? std::max (minimumTempo, bpm) : 120.0;
        if (tempo == bpm || (tempo != 0.0 && ! timing.sync))
            return;
        tempo = bpm;
        for (std::size_t ch = 0; ch < 2; ++ch)
        {
            const auto raw = unit (
                timing.length[(kind == EffectType::SimpleDelay && ! timing.legacy) || timing.link ? 1 : ch], 0.25);
            const auto seconds = timing.sync ? delayBeats (raw) * 60.0 / bpm : 2.0 * raw;
            if (kind == EffectType::ModelDelay)
            {
                target[ch] = rate * modelSeconds (seconds, modelType);
                // tropic: the digital delay holds each value the longer the longer the delay is, 64 samples for each second of
                // the right side's time at any rate; none passes it as it is (fixes.py, "how long the digital delay holds")
                holdFrames = static_cast<int> (64.0 * seconds * holdShare + 1e-9);
            }
            else
                target[ch] = 1.0 + rate * seconds;
        }
        if (line.valid == 0 && kind != EffectType::ModelDelay)
            tap = target;
    }

    // The two channels share one DC state.
    // This removes only mid-channel DC and leaks low frequencies to the other side.
    void blockSharedDc (std::array<double, 2>& value, double& state) const noexcept
    {
        for (auto& sample : value)
        {
            sample -= state;
            state += modelDcCoefficient * sample;
        }
    }

    // tropic: Tone is how many bits model 0 keeps, 8 at 0 and 24 at 1 (fixes.py, "how many bits the first delay keeps")
    static double wordStepsAt (double tone) noexcept { return std::exp2 (7.0 + 16.0 * std::pow (tone, 1.5)); }

    void cutWords (std::array<double, 2>& value) const noexcept
    {
        // Halfway between two steps, so the least sound is half a step; none stays none.
        for (auto& sample : value)
            if (sample != 0.0)
                sample = (std::floor (sample * wordSteps) + 0.5) / wordSteps;
    }

    void clockInput (std::array<double, 2>& value) noexcept
    {
        if (++holdPhase >= holdFrames)
        {
            previous = held;
            held = value;
            holdPhase = 0;
        }
        // The input blends a held sample with a ramp from the previous sample.
        const double mix = 0.5 * (1.0 - static_cast<double> (holdPhase) / holdFrames);
        for (std::size_t ch = 0; ch < 2; ++ch)
            value[ch] = held[ch] + mix * (previous[ch] - held[ch]);
    }

    double filter (double signal, std::size_t ch) noexcept
    {
        signal = highPass.process (signal, highHistory[ch]);
        signal = lowPass.process (signal, lowHistory[ch]);
        return tone.process (signal, toneHistory[ch]);
    }

    void process (float& left, float& right, std::size_t frame) noexcept
    {
        if (kind == EffectType::SimpleDelay)
        {
            const std::array<double, 2> input {finiteValue (left), finiteValue (right)};
            std::array<double, 2> delayed {};
            for (std::size_t ch = 0; ch < 2; ++ch)
            {
                tap[ch] = target[ch];
                delayed[ch] = line.read (ch, tap[ch]);
            }
            line.write (
                input[0] + feedback[0] * delayed[0],
                input[1] + feedback[1] * delayed[1]);
            left = finiteSample (input[0] + wet[0] * delayed[0]);
            right = finiteSample (input[1] + wet[1] * delayed[1]);
            return;
        }

        const std::array<double, 2> input {finiteValue (left), finiteValue (right)};
        std::array<double, 2> delayed {};
        for (std::size_t ch = 0; ch < 2; ++ch)
        {
            const auto distance = target[ch] - tap[ch];
            // Tape holds the speed between 32-frame updates and refreshes it at block entry.
            if (modelType != 2 || tapeFrame == 0 || (tapeFrame + 1) % 32 == 0)
            {
                const auto speed = modelType == 2 && distance < 0.0 ? reverseSpeed : tapSpeed;
                step[ch] = std::ceil (std::abs (distance) * speed * 1000.0) / 1000.0;
            }
            tap[ch] += std::copysign (std::min (step[ch], std::abs (distance)), distance);
            const auto raw = line.read (ch, tap[ch], frame % StereoBlock::frames, modelType == 2);
            const auto filtered = filter (raw, ch);
            delayed[ch] = modelType == 2 ? deEmphasis.process (filtered, deEmphasisHistory[ch])
                                         : (driveGain / driveSlope) * std::tanh (driveSlope * filtered);
        }
        if (modelType == 2)
            tapeFrame = (tapeFrame + 1) % StereoBlock::frames;

        std::array<double, 2> next = input;
        if (kind == EffectType::ModelDelay)
        {
            // Ping Pong sends the left return to the right line before DC removal.
            const auto leftTap = delayed[0];
            if (modelType == 0)
                blockSharedDc (next, modelInputDcState);
            blockSharedDc (delayed, modelOutputDcState);
            const auto mono = 0.5 * (next[0] + next[1]);
            for (std::size_t ch = 0; ch < 2; ++ch)
            {
                next[ch] = pingPong
                    ? (ch == 0 ? inputGain * mono
                                     + modelPingPongFeedbackGain * feedback[0] * delayed[1]
                               : leftTap)
                    : inputGain * next[ch] + feedback[ch]
                        * ((1.0 - cross) * delayed[ch] + cross * delayed[1 - ch]);
            }
            if (modelType == 0)
                cutWords (next);
            else if (modelType == 1)
            {
                if (holdFrames > 0)
                    clockInput (next);
                // tropic: in ping pong what is taken out is the left line's alone; with both lines' it leaked twice as much
                // from ear to ear (fixes.py, "the digital delay's leak in ping pong")
                const auto right = next[1];
                if (pingPong)
                    next[1] = next[0];
                blockSharedDc (next, modelInputDcState);
                if (pingPong)
                    next[1] = right;
            }
            // tropic: the tape brightens all that is written to it, the echo that comes round again too. Only what came in was,
            // so an echo lost 6 dB more above 500 Hz each time (fixes.py, "the tape delay's echo keeps its treble")
            if (modelType == 2)
                for (std::size_t ch = 0; ch < 2; ++ch)
                    next[ch] = emphasis.process (next[ch], emphasisHistory[ch]);
            for (std::size_t ch = 0; ch < 2; ++ch)
                next[ch] = modelType == 2 ? std::tanh (next[ch] * driveGain * tapeKnee) / tapeKnee
                                          : std::tanh (0.8 * next[ch]) / 0.8;
        }
        line.write (next[0], next[1]);
        // tropic: Width brings the two sides together in ping pong too (fixes.py, "the delay's width in ping pong")
        if (kind == EffectType::ModelDelay)
        {
            const auto mid = 0.5 * (delayed[0] + delayed[1]);
            const auto side = 0.5 * width * (delayed[0] - delayed[1]);
            delayed = {mid + side, mid - side};
        }
        left = finiteSample (dry[0] * input[0] + wet[0] * delayed[0]);
        right = finiteSample (dry[1] * input[1] + wet[1] * delayed[1]);
    }

    void setModel (const std::array<float, 10>& values) noexcept
    {
        const auto filterAngle = [this] (double raw)
        {
            return detail::frequencyAngle (frequency (raw), rate);
        };
        lowPass = detail::Biquad (
            detail::BiquadResponse::Lowpass,
            filterAngle (unit (values[0], 1.0)), modelPassQ);
        highPass = detail::Biquad (
            detail::BiquadResponse::Highpass,
            filterAngle (unit (values[1], 0.0)), modelPassQ);
        inputGain = std::pow (
            modelType == 2 ? 10.3 : 10.0, unit (values[2], 0.0));
        const auto slew = unit (values[3], 0.5);
        if (modelType != 2)
        {
            const auto slewFrames = modelType == 0
                ? 1229.0
                : 81.0 + 16.0 * std::floor (624.0 * slew);
            tapSpeed = std::min (
                1.0, 48000.0 / (rate * slewFrames));
        }
        feedback.fill (loopGain (values[4], 0.1));
        cross = 0.5 * unit (values[5], 0.0);   // tropic: the delay's crossover, as above
        if (modelType == 1)
            holdShare = 1.0 / (1.0 + 15.0 * unit (values[6], 1.0));
        else if (modelType == 0)
            wordSteps = wordStepsAt (unit (values[6], 1.0));
        tone = detail::Biquad (
            detail::BiquadResponse::Lowpass,
            detail::frequencyAngle (
                1000.0 + 6500.0 * unit (values[6], 1.0), rate),
            butterworth);
        width = unit (values[7], 1.0);
        wet.fill (unit (values[8], 0.5));
        dry.fill (1.0 - wet[0]);
        driveGain = std::pow (10.0, unit (values[9], 0.0));
        driveSlope = std::hypot (0.3, 0.6 * driveGain);
    }

    void reset() noexcept
    {
        line.reset();
        tap = target;
        if (kind == EffectType::ModelDelay)
            tap = {};
        tapeFrame = 0;
        held = previous = {};
        holdPhase = 0;
        lowHistory = highHistory = toneHistory = {};
        emphasisHistory = deEmphasisHistory = {};
        modelInputDcState = modelOutputDcState = 0.0;
    }

    DelayLine line;
    EffectType kind;
    DelayTimingConfig timing;
    double rate, tempo = 0.0, tapSpeed = 1.0, reverseSpeed = 1.0;
    std::array<double, 2> dry {}, wet {}, feedback {}, target {}, tap {}, step {};
    std::size_t tapeFrame = 0;
    double cross = 0.0, width = 1.0, driveGain = 1.0;
    double holdShare = 1.0, wordSteps = 8388608.0;
    int holdFrames = 1, holdPhase = 0;
    std::array<double, 2> previous {}, held {};
    double inputGain = 1.0, driveSlope = 1.0;
    bool pingPong = false;
    int modelType = 0;
    detail::Biquad lowPass, highPass, tone;
    std::array<detail::Biquad::History, 2> lowHistory {}, highHistory {}, toneHistory {};
    detail::Biquad emphasis, deEmphasis;
    std::array<detail::Biquad::History, 2> emphasisHistory {}, deEmphasisHistory {};
    double modelDcCoefficient = 0.0, modelInputDcState = 0.0, modelOutputDcState = 0.0;
};

struct ReverbDelayLine
{
    explicit ReverbDelayLine (std::size_t delayFrames)
        : data (std::max<std::size_t> (1, delayFrames)), delay (delayFrames)
    {
    }

    float process (float input) noexcept
    {
        if (delay == 0)
            return input;
        const auto output = data[(index + data.size() - delay) % data.size()];
        data[index] = input;
        if (++index >= data.size())
            index = 0;
        return output;
    }

    void setDelay (std::size_t frames) noexcept
    {
        delay = std::min (frames, data.size());
    }

    float tap (std::size_t offset) const noexcept
    {
        if (delay == 0)
            return 0.0F;
        const auto distance = std::min (offset, delay - 1);
        const auto read = index + data.size() - distance - 1;
        return data[read % data.size()];
    }

    void reset() noexcept
    {
        std::fill (data.begin(), data.end(), 0.0F);
        index = 0;
    }

    std::vector<float> data;
    std::size_t delay, index = 0;
};

struct DampedComb
{
    DampedComb (std::size_t size, double feedback, double damping)
        : delay (size), feedbackGain (feedback), dampingGain (damping)
    {
    }

    float process (float input) noexcept
    {
        const auto output = delay.data[delay.index];
        last = dampingGain * last + (1.0 - dampingGain) * output;
        delay.data[delay.index] = finiteSample (
            static_cast<double> (input) + feedbackGain * last);
        if (++delay.index >= delay.data.size())
            delay.index = 0;
        return output;
    }

    void reset() noexcept
    {
        delay.reset();
        last = 0.0;
    }

    ReverbDelayLine delay;
    double feedbackGain, dampingGain, last = 0.0;
};

struct Allpass
{
    Allpass (std::size_t size, double gain, double feedforwardGain = 1.0)
        : delay (size), gain (gain), feedforwardGain (feedforwardGain)
    {
    }

    float process (float input) noexcept
    {
        const auto output = delay.data[delay.index];
        delay.data[delay.index] = input + static_cast<float> (gain) * output;
        if (++delay.index >= delay.data.size())
            delay.index = 0;
        return finiteSample (output - feedforwardGain * static_cast<double> (input));
    }

    void reset() noexcept { delay.reset(); }

    ReverbDelayLine delay;
    double gain, feedforwardGain;
};

struct RoomReverbState
{
    RoomReverbState (double sampleRate, double roomSize, double damping,
                     double dryWet, double delaySeconds)
        : dryWet (unit (dryWet, 0.25)),
          rate (sampleRate),
          preDelayLeft (delaySize (0.1, sampleRate) + 1),
          preDelayRight (delaySize (0.1, sampleRate) + 1)
    {
        preDelayLeft.setDelay (delaySize (delaySeconds, sampleRate) + 1);
        preDelayRight.setDelay (delaySize (delaySeconds, sampleRate) + 1);
        constexpr std::array<double, 8> combBases {
            1116.0, 1188.0, 1277.0, 1356.0,
            1422.0, 1491.0, 1557.0, 1617.0
        };
        constexpr std::array<double, 4> allpassBases {
            556.0, 441.0, 341.0, 225.0
        };
        const auto size = unit (roomSize, 0.1);
        const auto feedback = 0.7 + 0.28 * size;
        const auto damp = 0.4 * std::clamp (damping, 0.0, 1.0);
        for (std::size_t channel = 0; channel < 2; ++channel)
        {
            const auto spread = channel == 0 ? 0.0 : 23.0;
            for (std::size_t comb = 0; comb < combs[channel].size(); ++comb)
                combs[channel][comb] = std::make_unique<DampedComb> (
                    static_cast<std::size_t> (
                        sampleRate * (combBases[comb] + spread) / 44100.0),
                    feedback, damp);
            for (std::size_t allpass = 0; allpass < allpasses[channel].size(); ++allpass)
                allpasses[channel][allpass] = std::make_unique<Allpass> (
                    static_cast<std::size_t> (
                        sampleRate * (allpassBases[allpass] + spread) / 44100.0),
                    0.5);
        }
    }

    void process (float* left, float* right, std::size_t frames) noexcept
    {
        for (std::size_t frame = 0; frame < frames; ++frame)
        {
            const auto dryLeft = left[frame], dryRight = right[frame];
            const auto delayedLeft = preDelayLeft.process (dryLeft);
            const auto delayedRight = preDelayRight.process (dryRight);
            const auto input = static_cast<float> (
                (static_cast<double> (delayedLeft) + delayedRight) * 0.015);
            double wetLeft = 0.0, wetRight = 0.0;
            for (std::size_t comb = 0; comb < combs[0].size(); ++comb)
            {
                wetLeft += combs[0][comb]->process (input);
                wetRight += combs[1][comb]->process (input);
            }
            for (std::size_t allpass = 0; allpass < allpasses[0].size(); ++allpass)
            {
                wetLeft = allpasses[0][allpass]->process (static_cast<float> (wetLeft));
                wetRight = allpasses[1][allpass]->process (static_cast<float> (wetRight));
            }
            const auto mid = 0.5 * (wetLeft + wetRight);
            const auto side = 0.5 * (wetLeft - wetRight);
            wetLeft = mid + side;
            wetRight = mid - side;
            left[frame] = finiteSample (dryLeft + 3.0 * dryWet * wetLeft);
            right[frame] = finiteSample (dryRight + 3.0 * dryWet * wetRight);
        }
    }

    void reset() noexcept
    {
        preDelayLeft.reset();
        preDelayRight.reset();
        for (auto& channel : combs)
            for (auto& comb : channel)
                comb->reset();
        for (auto& channel : allpasses)
            for (auto& allpass : channel)
                allpass->reset();
    }

    void setControl (std::size_t index, float value) noexcept
    {
        if (index == 44)
        {
            const auto frames = delaySize (0.1 * unit (value, 0.15), rate) + 1;
            preDelayLeft.setDelay (frames);
            preDelayRight.setDelay (frames);
        }
        else if (index == 45 || index == 46)
        {
            const auto next = unit (value, index == 45 ? 0.1 : 0.7);
            for (auto& channel : combs)
                for (auto& comb : channel)
                    if (index == 45) comb->feedbackGain = 0.7 + 0.28 * next;
                    else comb->dampingGain = 0.4 * next;
        }
        else if (index == 47)
            dryWet = unit (value, 0.25);
    }

    static std::size_t delaySize (double seconds, double sampleRate) noexcept
    {
        return static_cast<std::size_t> (std::max (
            0.0, std::clamp (seconds, 0.0, 1.0) * sampleRate));
    }

    double dryWet, rate;
    ReverbDelayLine preDelayLeft, preDelayRight;
    std::array<std::array<std::unique_ptr<DampedComb>, 8>, 2> combs {};
    std::array<std::array<std::unique_ptr<Allpass>, 4>, 2> allpasses {};
};

struct ReverbDiffuser
{
    static constexpr int interval = 512;

    void prepare (float frames, float phaseStep, float maximumFrames)
    {
        length = std::max (2.0F, frames);
        step = phaseStep;
        std::size_t capacity = 4;
        while (capacity < static_cast<std::size_t> (1.6F * maximumFrames) + 2)
            capacity *= 2;
        history.resize (capacity);
        for (int i = 0; i < interval; ++i)
            advance();
        initialPhase = phase;
        updateTargets();
        delays = targets;
    }

    void setLength (float frames) noexcept
    {
        length = std::max (2.0F, frames);
        updateTargets();
    }

    void advance() noexcept
    {
        phase += step;
        if (phase >= 1.0F)
            phase -= 1.0F;
    }

    void updateTargets() noexcept
    {
        const auto angle = phase * static_cast<float> (2.0 * detail::pi);
        targets[0] = length * (1.0F + 0.01F * std::sin (angle));
        targets[1] = length * 1.3F * (1.0F + 0.01F * std::cos (angle));
    }

    float process (float input, float gain, std::uint16_t head) noexcept
    {
        const auto mask = history.size() - 1;
        const auto read = [&] (std::size_t line, float delay)
        {
            // The 16-bit clock sets the fractional tap precision before the ring wraps.
            auto position = static_cast<float> (head) - delay;
            if (position < 0.0F)
                position += 65536.0F;
            const auto index = static_cast<std::size_t> (position);
            const auto fraction = position - static_cast<float> (index);
            const auto first = history[index & mask][line];
            return first + fraction * (history[(index + 1) & mask][line] - first);
        };
        auto& write = history[head & mask];
        for (std::size_t i = 0; i < delays.size(); ++i)
        {
            delays[i] += (targets[i] - delays[i]) / 64.0F;
            const auto output = read (i, delays[i]) - gain * input;
            write[i] = input + gain * output;
            input = output;
        }
        write[2] = input;
        // Each interval uses its end phase. Host block boundaries do not restart the clock.
        advance();
        if (head % interval == interval - 1)
            updateTargets();
        return read (2, length * 1.6F);
    }

    void reset() noexcept
    {
        std::fill (history.begin(), history.end(), std::array<float, 3> {});
        phase = initialPhase;
        updateTargets();
        delays = targets;
    }

    std::vector<std::array<float, 3>> history;
    std::array<float, 2> targets {}, delays {};
    float phase = 0.0F, initialPhase = 0.0F, step = 0.0F, length = 0.0F;
};

struct BigReverbState
{
    struct Reflection
    {
        std::size_t left, right;
        double gain;
    };

    BigReverbState (double rate, const BigReverbConfig& config)
        : dryWet (unit (config.dryWet, 0.4)),
          width (unit (config.stereoWidth, 0.6)),
          earlyGain (1.5 * unit (config.earlyGain, 0.75)),
          decay (unit (config.decay, 0.7)),
          reflectionDecay (decay),
          baseLateGain (unit (config.lateGain, 0.75)),
          sampleRate (rate),
          room (unit (config.roomSize, 0.5)),
          preDelay (unit (config.preDelay, 0.33)),
          dampingGain (unit (config.dampingGain, 0.8)),
          diffusion (static_cast<float> (0.3 + 0.4 * unit (config.density, 0.14))),
          earlyLeft (static_cast<std::size_t> ((0.12 + 486.4 / 882.0) * rate) + 1),
          earlyRight (earlyLeft.delay),
          lowShelf (detail::BiquadResponse::LowShelf,
                    detail::frequencyAngle (30.0, rate), butterworth, -2.0)
    {
        setReflections();
        const auto damping = unit (config.dampingFrequency, 0.78);
        dampingAngle = detail::frequencyAngle (
            500.0 + 19500.0 * damping * damping, rate);
        highShelf = detail::Biquad (
            detail::BiquadResponse::HighShelf, dampingAngle, butterworth, -24.0 + 22.0 * dampingGain);
        const auto scale = 0.5 * (1.0 + diffusion * diffusion);
        lateGain = baseLateGain * scale * scale;
        constexpr std::array<float, 4> lengths {5.5F, 8.0F, 6.0F, 7.5F};
        constexpr std::array<float, 4> ratesHz {0.9F, 0.90059114F, 0.92497855F, 1.00598563F};
        for (std::size_t i = 0; i < stages.size(); ++i)
            stages[i].prepare (roomLength() * lengths[i], ratesHz[i] * static_cast<float> (1.0 / rate),
                               300.0F * lengths[i] * static_cast<float> (rate / 44100.0));
    }

    float roomLength() const noexcept
    {
        return static_cast<float> (30.0 + 270.0 * room) * static_cast<float> (sampleRate / 44100.0);
    }

    void setReflections() noexcept
    {
        // The two taps in each pair share a gain based on the left travel time.
        constexpr std::array<double, 16> distances {
            200, 316, 350, 386, 400, 430, 436, 448, 455, 456, 464, 468, 469, 476, 483, 486.4
        };
        constexpr std::array<int, 16> offsets {
            16, -16, 16, -16, 16, 16, -16, 16, 16, -16, 16, -16, 16, -16, -16, -16
        };
        const auto start = 0.0001 + 0.1199 * preDelay * preDelay;
        const auto travel = (0.05 + 0.95 * room) / 882.0;
        for (std::size_t i = 0; i < reflections.size(); ++i)
        {
            const auto time = start + distances[i] * travel;
            reflections[i] = {static_cast<std::size_t> (time * sampleRate),
                              static_cast<std::size_t> ((time + offsets[i] * travel) * sampleRate),
                              (1.0 + decay - time) / 48.0};
        }
    }

    float feedback (float input, std::size_t path) noexcept
    {
        const auto low = lowShelf.process (input, lowHistory[path]);
        return finiteSample (decay * decay * highShelf.process (low, highHistory[path]));
    }

    void setDensity (float density) noexcept
    {
        diffusion = static_cast<float> (
            0.3 + 0.4 * unit (density, 0.14));
        const auto scale = 0.5 * (1.0 + diffusion * diffusion);
        lateGain = baseLateGain * scale * scale;
    }

    void setDecay (float value) noexcept
    {
        const auto next = unit (value, 0.7);
        if (next == reflectionDecay)
            return;
        for (auto& reflection : reflections)
            reflection.gain += (next - reflectionDecay) / 48.0;
        reflectionDecay = decay = next;
    }

    void setDampingGain (float gain) noexcept
    {
        dampingGain = unit (gain, 0.8);
        highShelf = detail::Biquad (
            detail::BiquadResponse::HighShelf, dampingAngle,
            butterworth, -24.0 + 22.0 * dampingGain);
    }

    void setControl (std::size_t index, float value) noexcept
    {
        if (index == 48)
        {
            room = unit (value, 0.5);
            setReflections();
            constexpr std::array<float, 4> lengths {5.5F, 8.0F, 6.0F, 7.5F};
            for (std::size_t i = 0; i < stages.size(); ++i)
                stages[i].setLength (roomLength() * lengths[i]);
        }
        else if (index == 52)
        {
            const auto damping = unit (value, 0.78);
            dampingAngle = detail::frequencyAngle (500.0 + 19500.0 * damping * damping, sampleRate);
            setDampingGain (static_cast<float> (dampingGain));
        }
        else if (index == 53)
        {
            preDelay = unit (value, 0.33);
            setReflections();
        }
        else if (index == 54) earlyGain = 1.5 * unit (value, 0.75);
        else if (index == 55)
        {
            baseLateGain = unit (value, 0.75);
            const auto scale = 0.5 * (1.0 + diffusion * diffusion);
            lateGain = baseLateGain * scale * scale;
        }
        else if (index == 56) width = unit (value, 0.6);
    }

    void process (float* left, float* right, std::size_t frames) noexcept
    {
        for (std::size_t i = 0; i < frames; ++i)
        {
            const auto dryLeft = left[i], dryRight = right[i];
            earlyLeft.process (finiteAdd (dryLeft, returnLeft));
            earlyRight.process (finiteAdd (dryRight, returnRight));
            double reflectedLeft = 0.0, reflectedRight = 0.0;
            for (const auto& reflection : reflections)
            {
                reflectedLeft += reflection.gain * earlyLeft.tap (reflection.left);
                reflectedRight += reflection.gain * earlyRight.tap (reflection.right);
            }
            returnLeft = finiteSample (decay * (0.6 * reflectedLeft + 0.15 * reflectedRight));
            returnRight = finiteSample (decay * (0.6 * reflectedRight + 0.15 * reflectedLeft));

            // The first pair feeds the second in this frame. The loop closes one frame later.
            const auto mid = 0.5F * (dryLeft + dryRight);
            const auto a = stages[0].process (mid + lateReturn, diffusion, head);
            const auto b = stages[1].process (a, diffusion, head);
            const auto c = stages[2].process (mid + feedback (b, 0), diffusion, head);
            const auto d = stages[3].process (c, diffusion, head);
            lateReturn = feedback (d, 1);
            ++head;

            const auto center = 0.5 * earlyGain * (reflectedLeft + reflectedRight)
                + lateGain * (mid + a + c + 0.5 * (b + d));
            const auto side = width * (0.6 * earlyGain * (reflectedLeft - reflectedRight)
                + lateGain * (dryLeft - dryRight + b - d));
            left[i] = finiteSample ((1.0 - dryWet) * dryLeft + dryWet * (center + side));
            right[i] = finiteSample ((1.0 - dryWet) * dryRight + dryWet * (center - side));
        }
    }

    void reset() noexcept
    {
        earlyLeft.reset();
        earlyRight.reset();
        returnLeft = returnRight = lateReturn = 0.0F;
        head = 0;
        lowHistory = {};
        highHistory = {};
        for (auto& stage : stages)
            stage.reset();
    }

    double dryWet, width, earlyGain, decay, reflectionDecay, baseLateGain, lateGain, dampingAngle = 0.0;
    double sampleRate, room, preDelay, dampingGain;
    float diffusion, returnLeft = 0.0F, returnRight = 0.0F, lateReturn = 0.0F;
    ReverbDelayLine earlyLeft, earlyRight;
    std::array<Reflection, 16> reflections {};
    std::array<ReverbDiffuser, 4> stages;
    std::uint16_t head = 0;
    detail::Biquad lowShelf, highShelf;
    std::array<detail::Biquad::History, 2> lowHistory {}, highHistory {};
};

struct FloatRamp
{
    void select (float value) noexcept
    {
        current = target = value;
        step = 0.0F;
        remaining = 0;
    }

    void retarget (float value, std::size_t frames) noexcept
    {
        if (target == value)
            return;
        target = value;
        step = frames == 0 ? 0.0F : (target - current) / static_cast<float> (frames);
        remaining = frames;
        if (frames == 0)
            current = target;
    }

    void advance() noexcept
    {
        if (remaining == 0)
            return;
        current += step;
        if (--remaining == 0)
            current = target;
    }

    float current = 0.0F, target = 0.0F, step = 0.0F;
    std::size_t remaining = 0;
};

struct UtilityGainState
{
    void configure (const EffectSlotConfig& config, double sampleRate) noexcept
    {
        rampFrames = static_cast<std::size_t> (
            std::floor (static_cast<double> (static_cast<float> (0.01))
                        * static_cast<double> (static_cast<float> (sampleRate))));
        gain.select (config.utilityGain);
        angle.select (config.utilityPanAngle);
        side.select (config.utilitySide);
        for (std::size_t output = 0; output < outputMatrix.size(); ++output)
            for (std::size_t input = 0; input < outputMatrix[output].size(); ++input)
                outputMatrix[output][input].select (config.utilityOutput[output][input]);
        phaseLeft = config.utilityPhaseLeft;
        phaseRight = config.utilityPhaseRight;
    }

    void adoptFrom (const UtilityGainState& previous) noexcept
    {
        const auto nextGain = gain.target;
        const auto nextAngle = angle.target;
        const auto nextSide = side.target;
        const auto nextMatrix = [&]
        {
            std::array<std::array<float, 2>, 2> result {};
            for (std::size_t output = 0; output < outputMatrix.size(); ++output)
                for (std::size_t input = 0; input < outputMatrix[output].size(); ++input)
                    result[output][input] = outputMatrix[output][input].target;
            return result;
        }();
        const auto nextPhaseLeft = phaseLeft, nextPhaseRight = phaseRight;
        *this = previous;
        gain.retarget (nextGain, rampFrames);
        angle.retarget (nextAngle, rampFrames);
        side.retarget (nextSide, rampFrames);
        for (std::size_t output = 0; output < outputMatrix.size(); ++output)
            for (std::size_t input = 0; input < outputMatrix[output].size(); ++input)
                outputMatrix[output][input].retarget (nextMatrix[output][input], rampFrames);
        phaseLeft = nextPhaseLeft;
        phaseRight = nextPhaseRight;
    }

    void reset() noexcept
    {
        gain.select (gain.target);
        angle.select (angle.target);
        side.select (side.target);
        for (auto& output : outputMatrix)
            for (auto& input : output)
                input.select (input.target);
    }

    void process (float& left, float& right) noexcept
    {
        gain.advance();
        angle.advance();
        side.advance();
        for (auto& output : outputMatrix)
            for (auto& input : output)
                input.advance();

        const float l = gain.current * left;
        const float r = gain.current * right;
        const float a = (1.0F + side.current) * 0.5F;
        const float b = (1.0F - side.current) * 0.5F;
        const float u = a * l + b * r;
        const float v = b * l + a * r;
        constexpr float halfPi = 1.5707963267948966F;
        const float panLeft = u * panGain (angle.current);
        const float panRight = v * panGain (halfPi - angle.current);
        float selectedLeft =
            outputMatrix[0][0].current * panLeft
            + outputMatrix[0][1].current * panRight;
        float selectedRight =
            outputMatrix[1][0].current * panLeft
            + outputMatrix[1][1].current * panRight;
        constexpr float squareRootTwo = 1.4142135623730951F;
        selectedLeft *= squareRootTwo;
        selectedRight *= squareRootTwo;
        if (phaseLeft)
            selectedLeft = -selectedLeft;
        if (phaseRight)
            selectedRight = -selectedRight;
        left = finiteSample (selectedLeft);
        right = finiteSample (selectedRight);
    }

    FloatRamp gain, angle, side;
    std::array<std::array<FloatRamp, 2>, 2> outputMatrix;
    std::size_t rampFrames = 479;
    bool phaseLeft = false, phaseRight = false;
};

struct RackFilter
{
    using Response = detail::BiquadResponse;
    struct Ladder : juce::dsp::LadderFilter<float>
    {
        using juce::dsp::LadderFilter<float>::processSample;
        using juce::dsp::LadderFilter<float>::updateSmoothers;
    };

    RackFilter (const EffectFilterConfig& settings, double sampleRate)
        : config (settings.filter), mix (unit (settings.dryWet, 1.0)), rate (sampleRate)
    {
        const auto type = config.type;
        const auto hz = std::clamp (finiteValue (config.cutoffHz), 20.0, 15000.0);
        const auto angle = detail::frequencyAngle (hz, sampleRate);
        const double resonance = unit (config.resonance, 0.0);
        if (config.toneEnabled)
        {
            toneHP = detail::Biquad (Response::Highpass,
                detail::frequencyAngle (config.toneHighpassHz, sampleRate), 1.0 / 1.4);
            toneLP = detail::Biquad (Response::Lowpass,
                detail::frequencyAngle (config.toneLowpassHz, sampleRate), 1.0 / 1.4);
        }
        if (type == FilterType::Comb)
        {
            const double frames = 1.0 + sampleRate
                * std::clamp (finiteValue (config.combDelaySeconds), 0.0002, 0.02);
            const double fraction = frames - std::floor (frames);
            delay.resize (std::max<std::size_t> (1, static_cast<std::size_t> (1.0 + sampleRate * 0.02)));
            delayLength = static_cast<std::size_t> (frames);
            allpass = (1.0 - fraction) / (1.0 + fraction);
            feedback = 0.99 * std::clamp (config.combFeedback, -1.0, 1.0);
        }
        else if (type == FilterType::Saturation || type == FilterType::Wavefolder)
        {
            drive = std::exp2 (4.0 * unit (config.drive, 0.0));
            envelopeStep = 1.0 - std::exp (-45.0 / sampleRate);
            dcPole = std::exp (-20.0 * detail::pi / sampleRate);
        }
        else if (type >= FilterType::SvLP12 && type <= FilterType::SvHP12)
        {
            // The state variable filter limits both the step and the damping near Nyquist.
            const double normalized = std::log (hz / 20.0) / std::log (750.0);
            step = std::min (1.26136756,
                0.00247096 * std::exp (6.629075 * normalized) * 48000.0 / sampleRate);
            damping = std::min (2.0 - step, 2.0 - 1.9 * resonance);
        }
        else if (type == FilterType::BP || type == FilterType::Notch
                 || (type >= FilterType::SvLP24 && type <= FilterType::SvHP24))
        {
            const auto response = type == FilterType::Notch ? Response::Notch
                : type == FilterType::SvLP24 ? Response::Lowpass
                : type == FilterType::SvHP24 ? Response::Highpass : Response::Bandpass;
            const double q = (type == FilterType::Notch ? 0.25 : 0.5) + 9.5 * resonance;
            first = detail::Biquad (response, angle, q);
            second = detail::Biquad (response, angle, 0.95);
        }
        else if (type == FilterType::LP12 || type == FilterType::LP24
                 || type == FilterType::HP12 || type == FilterType::HP24)
        {
            using Mode = juce::dsp::LadderFilterMode;
            ladder = std::make_unique<Ladder>();
            ladder->prepare ({sampleRate, 1, 2});
            ladder->setMode (type == FilterType::LP12 ? Mode::LPF12
                : type == FilterType::LP24 ? Mode::LPF24
                : type == FilterType::HP12 ? Mode::HPF12 : Mode::HPF24);
            ladder->setResonance (static_cast<float> (resonance));
            ladder->setDrive (static_cast<float> (1.2 + 8.8 * unit (config.drive, 0.0)));
            // tropic: at the cutoff it shows, as Studio's (fixes.py, "the filter effect's ladder at the cutoff it shows")
            ladder->setCutoffFrequencyHz (static_cast<float> (hz));
            ladder->reset();
            ladder->updateSmoothers();
        }
    }

    struct History
    {
        detail::Biquad::History first, second, hp, lp;
        double low = 0.0, band = 0.0, previous = 0.0, envelope = 0.0, dc = 0.0;
        std::array<double, 13> shaper {};
    };

    double tone (double input, History& state) const noexcept
    {
        return toneLP.process (toneHP.process (input, state.hp), state.lp);
    }

    double shape (double input, History& state) const noexcept
    {
        // The shaper follows the absolute input. A DC blocker removes the steady bias.
        state.envelope += envelopeStep * (std::abs (input) - state.envelope);
        const double biased = drive * input + 1.38 * config.waveshaperBias * state.envelope;
        const double shaped = config.type == FilterType::Saturation ? std::tanh (biased) : fold (biased);
        constexpr std::array<double, 13> lowpass {
            0.0, -0.000068, 0.001568, -0.013262, -0.038858, 0.169857, 0.515468,
            0.385156, 0.019040, -0.042570, 0.002738, 0.000791, -0.000157
        };
        double output = 0.0;
        for (auto i = lowpass.size() - 1; i > 0; --i)
        {
            state.shaper[i] = state.shaper[i - 1];
            output += lowpass[i] * state.shaper[i];
        }
        state.shaper[0] = shaped;
        const double high = output - state.previous + dcPole * state.dc;
        state.previous = output;
        state.dc = detail::cleanSample (high);
        return config.waveshaperLevel * high;
    }

    double filter (double input, std::size_t channel, History& state) noexcept
    {
        switch (config.type)
        {
            case FilterType::LP12: case FilterType::LP24:
            case FilterType::HP12: case FilterType::HP24:
                return ladder->processSample (finiteSample (input), channel);
            case FilterType::SvLP12: case FilterType::SvBP12: case FilterType::SvHP12:
            {
                state.low += step * state.band;
                const double high = input - state.low - damping * state.band;
                state.band += step * high;
                return config.type == FilterType::SvLP12 ? state.low
                    : config.type == FilterType::SvBP12 ? 2.0 * state.band : high;
            }
            case FilterType::BP: case FilterType::Notch:
                return first.process (input, state.first);
            case FilterType::SvLP24: case FilterType::SvBP24: case FilterType::SvHP24:
                return second.process (first.process (input, state.first), state.second)
                    * (config.type == FilterType::SvBP24 ? 0.684 : 1.0);
            case FilterType::Comb:
            {
                const auto tap = delay[(write + delay.size() - delayLength) % delay.size()][channel];
                const double past = allpass * tap + state.previous;
                state.previous = tap - allpass * past;
                delay[write][channel] = input + feedback * past;
                return input + config.combMix * past;
            }
            case FilterType::Saturation: case FilterType::Wavefolder:
                return shape (input, state);
        }
        return input;
    }

    float process (float sample, std::size_t channel) noexcept
    {
        auto& state = history[channel];
        const double dry = finiteValue (sample);
        double wet = config.toneEnabled && ! config.tonePost ? tone (dry, state) : dry;
        wet = filter (wet, channel, state);
        if (config.toneEnabled && config.tonePost)
            wet = tone (wet, state);
        return finiteSample (dry + mix * (wet - dry));
    }

    void processBlock (float* left, float* right, std::size_t frames) noexcept
    {
        for (std::size_t frame = 0; frame < frames; ++frame)
        {
            if (ladder)
                ladder->updateSmoothers();
            left[frame] = process (left[frame], 0);
            right[frame] = process (right[frame], 1);
            if (! delay.empty() && ++write == delay.size())
                write = 0;
        }
    }

    void reset() noexcept
    {
        history = {};
        write = 0;
        if (ladder)
            ladder->reset();
        std::fill (delay.begin(), delay.end(), std::array<double, 2> {});
    }

    void setCutoff (double hz, double resonance) noexcept
    {
        config.cutoffHz = hz;
        config.resonance = resonance;
        hz = std::clamp (finiteValue (hz), 20.0, 15000.0);
        resonance = unit (resonance, 0.0);
        if (ladder)
        {
            ladder->setCutoffFrequencyHz (static_cast<float> (hz));   // tropic: as when it starts
            ladder->setResonance (static_cast<float> (resonance));
        }
        else if (config.type >= FilterType::SvLP12 && config.type <= FilterType::SvHP12)
        {
            const auto normalized = std::log (hz / 20.0) / std::log (750.0);
            step = std::min (1.26136756, 0.00247096 * std::exp (6.629075 * normalized) * 48000.0 / rate);
            damping = std::min (2.0 - step, 2.0 - 1.9 * resonance);
        }
        else if (config.type == FilterType::BP || config.type == FilterType::Notch
                 || (config.type >= FilterType::SvLP24 && config.type <= FilterType::SvHP24))
        {
            const auto type = config.type;
            const auto response = type == FilterType::Notch ? Response::Notch
                : type == FilterType::SvLP24 ? Response::Lowpass
                : type == FilterType::SvHP24 ? Response::Highpass : Response::Bandpass;
            const auto angle = detail::frequencyAngle (hz, rate);
            const auto q = (type == FilterType::Notch ? 0.25 : 0.5) + 9.5 * resonance;
            first = detail::Biquad (response, angle, q);
            second = detail::Biquad (response, angle, 0.95);
        }
    }

    void setControl (std::size_t index, float value) noexcept
    {
        if (index == 121) { mix = unit (value, 1.0); return; }
        if (index < 58 || index > 67) return;
        switch (index)
        {
        case 58: setCutoff (frequency (unit (value, 0.5)), config.resonance); break;
        case 59: setCutoff (config.cutoffHz, unit (value, 0.0)); break;
        case 60:
            config.drive = unit (value, 0.0);
            drive = std::exp2 (4.0 * config.drive);
            if (ladder) ladder->setDrive (static_cast<float> (1.2 + 8.8 * config.drive));
            break;
        case 61:
        {
            if (delay.empty()) break;
            const auto frames = 1.0 + rate * (0.0002 + 0.0198 * unit (value, 0.5));
            const auto fraction = frames - std::floor (frames);
            delayLength = std::min (delay.size(), static_cast<std::size_t> (frames));
            allpass = (1.0 - fraction) / (1.0 + fraction);
            break;
        }
        case 62: config.combMix = std::clamp (static_cast<double> (value), -1.0, 1.0); break;
        case 63: feedback = 0.99 * std::clamp (static_cast<double> (value), -1.0, 1.0); break;
        case 64: config.waveshaperBias = unit (value, 0.0); break;
        case 65:
            config.waveshaperLevel = mixerGain (static_cast<float> (unit (value, 1.0)));
            break;
        case 66:
        case 67:
        {
            const auto control = unit (value, index == 66 ? 0.0 : 1.0);
            const auto hz = 10.0 * std::pow (1185.93, std::pow (control, 1.620145));
            if (index == 66) toneHP = detail::Biquad (Response::Highpass, detail::frequencyAngle (hz, rate), 1.0 / 1.4);
            else toneLP = detail::Biquad (Response::Lowpass, detail::frequencyAngle (hz, rate), 1.0 / 1.4);
            break;
        }
        default: break;
        }
    }

    FilterConfig config;
    double mix, rate, step = 0.0, damping = 0.0, drive = 1.0, feedback = 0.0;
    double allpass = 0.0, envelopeStep = 0.0, dcPole = 0.0;
    std::unique_ptr<Ladder> ladder;
    detail::Biquad first, second, toneHP, toneLP;
    std::array<History, 2> history {};
    std::vector<std::array<double, 2>> delay;
    std::size_t write = 0, delayLength = 1;
};

bool sameSlotSettings (const EffectSlotConfig& a, const EffectSlotConfig& b) noexcept
{
    if (a.type != b.type || a.enabled != b.enabled)
        return false;
    switch (a.type)
    {
        case EffectType::Bitcrusher:
            return std::array {a.bitcrusher.drive, a.bitcrusher.crush, a.bitcrusher.reduce,
                a.bitcrusher.tone, a.bitcrusher.dryWet, a.bitcrusher.level}
                == std::array {b.bitcrusher.drive, b.bitcrusher.crush, b.bitcrusher.reduce,
                    b.bitcrusher.tone, b.bitcrusher.dryWet, b.bitcrusher.level};
        case EffectType::SimpleDistortion:
            return std::array {a.simpleDistortion.drive, a.simpleDistortion.bass, a.simpleDistortion.tone,
                a.simpleDistortion.fuzz, a.simpleDistortion.bite, a.simpleDistortion.dryWet, a.simpleDistortion.level}
                == std::array {b.simpleDistortion.drive, b.simpleDistortion.bass, b.simpleDistortion.tone,
                    b.simpleDistortion.fuzz, b.simpleDistortion.bite, b.simpleDistortion.dryWet, b.simpleDistortion.level};
        case EffectType::Equalizer:
            for (std::size_t i = 0; i < a.equalizer.bands.size(); ++i)
            {
                const auto& x = a.equalizer.bands[i];
                const auto& y = b.equalizer.bands[i];
                if (x.frequency != y.frequency || x.gain != y.gain || x.q != y.q || x.type != y.type)
                    return false;
            }
            return true;
        case EffectType::Chorus:
            return std::array {a.chorus.depth, a.chorus.speed, a.chorus.stereoWidth, a.chorus.dryWet}
                == std::array {b.chorus.depth, b.chorus.speed, b.chorus.stereoWidth, b.chorus.dryWet};
        case EffectType::Compressor:
            return std::array {a.compressor.inGain, a.compressor.threshold, a.compressor.ratio,
                a.compressor.attack, a.compressor.release, a.compressor.outGain, a.compressor.dryWet}
                == std::array {b.compressor.inGain, b.compressor.threshold, b.compressor.ratio,
                    b.compressor.attack, b.compressor.release, b.compressor.outGain, b.compressor.dryWet};
        case EffectType::NoiseGate:
            return std::array {a.noiseGate.attack, a.noiseGate.hold, a.noiseGate.release,
                a.noiseGate.threshold, a.noiseGate.hysteresis, a.noiseGate.dryWet, a.noiseGate.lowPass, a.noiseGate.highPass}
                == std::array {b.noiseGate.attack, b.noiseGate.hold, b.noiseGate.release,
                    b.noiseGate.threshold, b.noiseGate.hysteresis, b.noiseGate.dryWet, b.noiseGate.lowPass, b.noiseGate.highPass};
        case EffectType::ModelDistortion:
            return std::array {a.modelDistortion.drive, a.modelDistortion.lowCut, a.modelDistortion.highCut,
                a.modelDistortion.inputGain, a.modelDistortion.outputGain, a.modelDistortion.dryWet}
                == std::array {b.modelDistortion.drive, b.modelDistortion.lowCut, b.modelDistortion.highCut,
                    b.modelDistortion.inputGain, b.modelDistortion.outputGain, b.modelDistortion.dryWet}
                && a.modelDistortion.kind == b.modelDistortion.kind;
        case EffectType::Flanger:
            return std::array {a.flanger.rate, a.flanger.depth, a.flanger.position, a.flanger.feedback,
                a.flanger.stereoWidth, a.flanger.phase, a.flanger.dryWet}
                == std::array {b.flanger.rate, b.flanger.depth, b.flanger.position, b.flanger.feedback,
                    b.flanger.stereoWidth, b.flanger.phase, b.flanger.dryWet} && a.flanger.mode == b.flanger.mode;
        case EffectType::Phaser:
            return std::array {a.phaser.pitch, a.phaser.resonance, a.phaser.depth, a.phaser.rate,
                a.phaser.phaseOffset, a.phaser.dryWet}
                == std::array {b.phaser.pitch, b.phaser.resonance, b.phaser.depth, b.phaser.rate,
                    b.phaser.phaseOffset, b.phaser.dryWet} && a.phaser.sync == b.phaser.sync
                && a.phaser.feedback == b.phaser.feedback && a.phaser.stages == b.phaser.stages;
        case EffectType::RoomReverb:
            return std::array {a.roomReverb.delay, a.roomReverb.size, a.roomReverb.damping, a.roomReverb.dryWet}
                == std::array {b.roomReverb.delay, b.roomReverb.size, b.roomReverb.damping, b.roomReverb.dryWet};
        case EffectType::BigReverb:
            return std::array {a.bigReverb.roomSize, a.bigReverb.decay, a.bigReverb.density, a.bigReverb.dampingGain,
                a.bigReverb.dampingFrequency, a.bigReverb.preDelay, a.bigReverb.earlyGain, a.bigReverb.lateGain,
                a.bigReverb.stereoWidth, a.bigReverb.dryWet}
                == std::array {b.bigReverb.roomSize, b.bigReverb.decay, b.bigReverb.density, b.bigReverb.dampingGain,
                    b.bigReverb.dampingFrequency, b.bigReverb.preDelay, b.bigReverb.earlyGain, b.bigReverb.lateGain,
                    b.bigReverb.stereoWidth, b.bigReverb.dryWet};
        case EffectType::Filter:
        {
            const auto& x = a.filter.filter;
            const auto& y = b.filter.filter;
            return x.type == y.type && x.enabled == y.enabled && x.cutoffHz == y.cutoffHz
                && x.resonance == y.resonance && x.keytracking == y.keytracking && x.drive == y.drive
                && x.combDelaySeconds == y.combDelaySeconds && x.combMix == y.combMix
                && x.combFeedback == y.combFeedback && x.waveshaperBias == y.waveshaperBias
                && x.waveshaperLevel == y.waveshaperLevel && x.toneEnabled == y.toneEnabled
                && x.tonePost == y.tonePost && x.toneHighpassHz == y.toneHighpassHz
                && x.toneLowpassHz == y.toneLowpassHz && a.filter.dryWet == b.filter.dryWet;
        }
        case EffectType::SimpleDelay: case EffectType::ModelDelay: case EffectType::GrainDelay:
        {
            if (a.delay.length != b.delay.length || a.delay.sync != b.delay.sync || a.delay.link != b.delay.link)
                return false;
            if (a.type == EffectType::SimpleDelay)
                return a.simpleDelay.feedback == b.simpleDelay.feedback && a.simpleDelay.wet == b.simpleDelay.wet;
            if (a.type == EffectType::ModelDelay)
                return std::array {a.modelDelay.lowPass, a.modelDelay.highPass, a.modelDelay.inputGain,
                    a.modelDelay.drive, a.modelDelay.slew, a.modelDelay.feedback, a.modelDelay.crossover,
                    a.modelDelay.tone, a.modelDelay.width, a.modelDelay.wet}
                    == std::array {b.modelDelay.lowPass, b.modelDelay.highPass, b.modelDelay.inputGain,
                        b.modelDelay.drive, b.modelDelay.slew, b.modelDelay.feedback, b.modelDelay.crossover,
                        b.modelDelay.tone, b.modelDelay.width, b.modelDelay.wet}
                    && a.modelDelay.model == b.modelDelay.model && a.modelDelay.pingPong == b.modelDelay.pingPong;
            return std::array {a.grainDelay.time, a.grainDelay.rate, a.grainDelay.density, a.grainDelay.tilt,
                a.grainDelay.spread, a.grainDelay.detune, a.grainDelay.pitch, a.grainDelay.width,
                a.grainDelay.dry, a.grainDelay.wet, a.grainDelay.feedback}
                == std::array {b.grainDelay.time, b.grainDelay.rate, b.grainDelay.density, b.grainDelay.tilt,
                    b.grainDelay.spread, b.grainDelay.detune, b.grainDelay.pitch, b.grainDelay.width,
                    b.grainDelay.dry, b.grainDelay.wet, b.grainDelay.feedback};
        }
        case EffectType::UtilityGain:
            return a.utilityGain == b.utilityGain && a.utilityGainNormalized == b.utilityGainNormalized
                && a.utilityPanAngle == b.utilityPanAngle && a.utilitySide == b.utilitySide
                && a.utilityOutput == b.utilityOutput && a.utilityPhaseLeft == b.utilityPhaseLeft
                && a.utilityPhaseRight == b.utilityPhaseRight;
        default:
            return true;
    }
}

struct SlotState
{
    EffectType type = EffectType::Empty;
    bool enabled = false;
    EffectSlotConfig settings;
    UtilityGainState utility;
    std::unique_ptr<BitcrusherState> bitcrusher;
    std::unique_ptr<SimpleDistortionState> simpleDistortion;
    std::unique_ptr<EqualizerState> equalizer;
    std::unique_ptr<CompressorState> compressor;
    std::unique_ptr<PhaserState> phaser;
    std::unique_ptr<NoiseGateState> noiseGate;
    std::unique_ptr<ModelDistortionState> modelDistortion;
    std::unique_ptr<ChorusState> chorus;
    std::unique_ptr<RoomReverbState> roomReverb;
    std::unique_ptr<BigReverbState> bigReverb;
    std::unique_ptr<RackFilter> filter;
    std::unique_ptr<DelayState> delay;
    std::unique_ptr<GrainDelayState> grainDelay;
    std::unique_ptr<FlangerState> flanger;

    void configure (const EffectSlotConfig& config, double sampleRate)
    {
        settings = config;
        rate = sampleRate;
        type = config.type;
        enabled = config.enabled;
        if (! enabled || type == EffectType::Empty)
            return;
        switch (type)
        {
            case EffectType::Bitcrusher:
                bitcrusher = std::make_unique<BitcrusherState> (config.bitcrusher, sampleRate);
                break;
            case EffectType::SimpleDistortion:
                simpleDistortion = std::make_unique<SimpleDistortionState> (
                    config.simpleDistortion, sampleRate);
                break;
            case EffectType::Equalizer:
                equalizer = std::make_unique<EqualizerState> (config.equalizer, sampleRate);
                break;
            case EffectType::Compressor:
                compressor = std::make_unique<CompressorState> (config.compressor, sampleRate);
                break;
            case EffectType::Phaser:
                phaser = std::make_unique<PhaserState> (config.phaser, sampleRate);
                break;
            case EffectType::NoiseGate:
                noiseGate = std::make_unique<NoiseGateState> (config.noiseGate, sampleRate);
                break;
            case EffectType::ModelDistortion:
                modelDistortion = std::make_unique<ModelDistortionState> (
                    config.modelDistortion, sampleRate);
                break;
            case EffectType::Chorus:
                chorus = std::make_unique<ChorusState> (config.chorus, sampleRate);
                break;
            case EffectType::RoomReverb:
                roomReverb = std::make_unique<RoomReverbState> (
                    sampleRate, config.roomReverb.size, config.roomReverb.damping,
                    config.roomReverb.dryWet, 0.1 * config.roomReverb.delay);
                break;
            case EffectType::BigReverb:
                bigReverb = std::make_unique<BigReverbState> (sampleRate, config.bigReverb);
                break;
            case EffectType::Filter:
                filter = std::make_unique<RackFilter> (config.filter, sampleRate);
                break;
            case EffectType::SimpleDelay:
            case EffectType::ModelDelay:
                delay = std::make_unique<DelayState> (config, sampleRate);
                break;
            case EffectType::GrainDelay:
                grainDelay = std::make_unique<GrainDelayState> (config, sampleRate);
                break;
            case EffectType::Flanger:
                flanger = std::make_unique<FlangerState> (config.flanger, sampleRate);
                break;
            case EffectType::UtilityGain:
                utility.configure (config, sampleRate);
                break;
            default:
                break;
        }
    }

    void processBlock (float* left, float* right, std::size_t frames, double bpm) noexcept
    {
        if (! enabled)
            return;
        switch (type)
        {
            case EffectType::Bitcrusher:
                for (std::size_t frame = 0; frame < frames; ++frame)
                    bitcrusher->process (left[frame], right[frame]);
                break;
            case EffectType::Compressor:
                for (std::size_t frame = 0; frame < frames; ++frame)
                    compressor->process (left[frame], right[frame]);
                break;
            case EffectType::Phaser:
                phaser->prepareTempo (bpm);
                phaser->processBlock (left, right, frames);
                break;
            case EffectType::NoiseGate:
                for (std::size_t frame = 0; frame < frames; ++frame)
                    noiseGate->process (left[frame], right[frame]);
                break;
            case EffectType::ModelDistortion:
                modelDistortion->processBlock (left, right, frames);
                break;
            case EffectType::SimpleDistortion:
                for (std::size_t frame = 0; frame < frames; ++frame)
                {
                    left[frame] = simpleDistortion->process (left[frame], 0);
                    right[frame] = simpleDistortion->process (right[frame], 1);
                }
                break;
            case EffectType::Equalizer:
                for (std::size_t frame = 0; frame < frames; ++frame)
                {
                    left[frame] = equalizer->process (left[frame], 0);
                    right[frame] = equalizer->process (right[frame], 1);
                }
                break;
            case EffectType::Chorus:
                chorus->processBlock (left, right, frames);
                break;
            case EffectType::RoomReverb:
                roomReverb->process (left, right, frames);
                break;
            case EffectType::BigReverb:
                bigReverb->process (left, right, frames);
                break;
            case EffectType::Filter:
                filter->processBlock (left, right, frames);
                break;
            case EffectType::SimpleDelay:
            case EffectType::ModelDelay:
                delay->prepareTempo (bpm);
                for (std::size_t frame = 0; frame < frames; ++frame)
                    delay->process (left[frame], right[frame], frame);
                break;
            case EffectType::GrainDelay:
                grainDelay->prepareTempo (bpm);
                for (std::size_t frame = 0; frame < frames; ++frame)
                    grainDelay->process (left[frame], right[frame]);
                break;
            case EffectType::Flanger:
                flanger->processBlock (left, right, frames);
                break;
            case EffectType::UtilityGain:
                for (std::size_t frame = 0; frame < frames; ++frame)
                    utility.process (left[frame], right[frame]);
                break;
            default:
                break;
        }
    }

    void reset() noexcept
    {
        if (bitcrusher)
            bitcrusher->reset();
        if (simpleDistortion)
            simpleDistortion->reset();
        if (equalizer)
            equalizer->reset();
        if (compressor)
            compressor->reset();
        if (phaser)
            phaser->reset();
        if (noiseGate)
            noiseGate->reset();
        if (modelDistortion)
            modelDistortion->reset();
        if (chorus)
            chorus->reset();
        if (roomReverb)
            roomReverb->reset();
        if (bigReverb)
            bigReverb->reset();
        if (filter)
            filter->reset();
        if (delay)
            delay->reset();
        if (grainDelay)
            grainDelay->reset();
        if (flanger)
            flanger->reset();
        if (type == EffectType::UtilityGain)
            utility.reset();
    }

    void adoptUtilityStateFrom (const SlotState& previous) noexcept
    {
        if (type == EffectType::UtilityGain && enabled && previous.type == type && previous.enabled)
            utility.adoptFrom (previous.utility);
    }

    void adoptFrom (SlotState& previous) noexcept
    {
        if (type != previous.type || enabled != previous.enabled)
            return;
        if (type == EffectType::UtilityGain)
        {
            if (enabled)
                utility.adoptFrom (previous.utility);
            return;
        }
        if (! enabled || type == EffectType::Empty || type == EffectType::Unknown)
            return;
        const auto same = sameSlotSettings (settings, previous.settings);
        if (! same)
        {
            if (type == EffectType::ModelDelay
                && (settings.modelDelay.model != previous.settings.modelDelay.model
                    || settings.modelDelay.pingPong != previous.settings.modelDelay.pingPong))
                return;
            if (type == EffectType::Equalizer)
                for (std::size_t band = 0; band < settings.equalizer.bands.size(); ++band)
                {
                    const auto& a = settings.equalizer.bands[band];
                    const auto& b = previous.settings.equalizer.bands[band];
                    if (a.frequency != b.frequency || a.q != b.q || a.type != b.type)
                        return;
                }
            if (type == EffectType::Filter)
            {
                auto a = settings, b = previous.settings;
                a.filter.filter.cutoffHz = b.filter.filter.cutoffHz;
                a.filter.filter.resonance = b.filter.filter.resonance;
                a.filter.dryWet = b.filter.dryWet;
                if (! sameSlotSettings (a, b))
                    return;
            }
            else if (type == EffectType::Phaser || type == EffectType::Flanger
                     || type == EffectType::RoomReverb || type == EffectType::NoiseGate
                     || type == EffectType::ModelDistortion)
            {
                auto a = settings, b = previous.settings;
                if (type == EffectType::Phaser) a.phaser.dryWet = b.phaser.dryWet;
                if (type == EffectType::Flanger) a.flanger.dryWet = b.flanger.dryWet;
                if (type == EffectType::RoomReverb) a.roomReverb.dryWet = b.roomReverb.dryWet;
                if (type == EffectType::NoiseGate) a.noiseGate.dryWet = b.noiseGate.dryWet;
                if (type == EffectType::ModelDistortion) a.modelDistortion.dryWet = b.modelDistortion.dryWet;
                if (! sameSlotSettings (a, b))
                    return;
            }
            else if (type == EffectType::GrainDelay)
                return;
        }
        if (type == EffectType::Chorus && settings.chorus.depth != previous.settings.chorus.depth)
            return;
        if (type == EffectType::BigReverb
            && (settings.bigReverb.roomSize != previous.settings.bigReverb.roomSize
                || settings.bigReverb.preDelay != previous.settings.bigReverb.preDelay))
            return;
        if ((type == EffectType::SimpleDelay || type == EffectType::ModelDelay
             || type == EffectType::GrainDelay || type == EffectType::Flanger)
            && delayStorageFrames (settings, rate) != delayStorageFrames (previous.settings, rate))
            return;
        if (type == EffectType::Filter && settings.filter.filter.type != previous.settings.filter.filter.type)
            return;
        if (type != EffectType::Chorus && type != EffectType::BigReverb
            && type != EffectType::Filter && type != EffectType::SimpleDelay
            && type != EffectType::ModelDelay && type != EffectType::GrainDelay
            && type != EffectType::Flanger && type != EffectType::Phaser
            && type != EffectType::Bitcrusher && type != EffectType::SimpleDistortion
            && type != EffectType::Compressor && type != EffectType::Equalizer
            && type != EffectType::RoomReverb && type != EffectType::NoiseGate
            && type != EffectType::ModelDistortion)
            return;
        // Transfer each state without copying delay histories or resetting a continuous edit.
        std::swap (bitcrusher, previous.bitcrusher);
        std::swap (simpleDistortion, previous.simpleDistortion);
        std::swap (equalizer, previous.equalizer);
        std::swap (compressor, previous.compressor);
        std::swap (phaser, previous.phaser);
        std::swap (noiseGate, previous.noiseGate);
        std::swap (modelDistortion, previous.modelDistortion);
        std::swap (chorus, previous.chorus);
        std::swap (roomReverb, previous.roomReverb);
        std::swap (bigReverb, previous.bigReverb);
        std::swap (filter, previous.filter);
        std::swap (delay, previous.delay);
        std::swap (grainDelay, previous.grainDelay);
        std::swap (flanger, previous.flanger);
        if (same)
            return;
        if (type == EffectType::Chorus)
        {
            const auto& target = settings.chorus;
            chorus->setWidth (target.stereoWidth);
            chorus->setSpeed (target.speed);
            chorus->gains = ChorusState::mixGains (unit (target.dryWet, 0.25));
        }
        else if (type == EffectType::BigReverb)
        {
            const auto& target = settings.bigReverb;
            bigReverb->dryWet = unit (target.dryWet, 0.4);
            bigReverb->width = unit (target.stereoWidth, 0.6);
            bigReverb->earlyGain = 1.5 * unit (target.earlyGain, 0.75);
            bigReverb->baseLateGain = unit (target.lateGain, 0.75);
            bigReverb->setDensity (target.density);
            bigReverb->dampingAngle = detail::frequencyAngle (
                500.0 + 19500.0 * std::pow (unit (target.dampingFrequency, 0.78), 2), rate);
            bigReverb->setDampingGain (target.dampingGain);
            bigReverb->setDecay (target.decay);
        }
        else if (type == EffectType::Filter)
        {
            const auto& target = settings.filter;
            if (filter->config.cutoffHz != target.filter.cutoffHz
                || filter->config.resonance != target.filter.resonance)
                filter->setCutoff (target.filter.cutoffHz, target.filter.resonance);
            filter->mix = unit (target.dryWet, 1.0);
        }
        else if (type == EffectType::Bitcrusher)
        {
            const auto& x = settings.bitcrusher;
            bitcrusher->set ({x.drive, x.crush, x.reduce, x.tone, x.dryWet, x.level});
        }
        else if (type == EffectType::SimpleDistortion)
        {
            const auto& x = settings.simpleDistortion;
            simpleDistortion->set ({x.drive, x.bass, x.tone, x.fuzz, x.bite, x.dryWet, x.level});
        }
        else if (type == EffectType::Compressor)
        {
            const auto& x = settings.compressor;
            compressor->set ({x.attack, x.release, x.threshold, x.ratio, x.inGain, x.outGain, x.dryWet});
        }
        else if (type == EffectType::Phaser)
            phaser->setMix (settings.phaser.dryWet);
        else if (type == EffectType::Flanger)
            flanger->setMix (settings.flanger.dryWet);
        else if (type == EffectType::SimpleDelay)
        {
            const auto& x = settings.simpleDelay;
            delay->timing = settings.delay;
            delay->tempo = 0.0;
            for (std::size_t channel = 0; channel < 2; ++channel)
            {
                delay->feedback[channel] = unit (x.feedback[channel], 0.1);
                delay->wet[channel] = unit (x.wet[channel], 0.6);
            }
        }
        else if (type == EffectType::ModelDelay)
        {
            const auto& x = settings.modelDelay;
            delay->timing = settings.delay;
            delay->tempo = 0.0;
            delay->setModel ({static_cast<float> (x.lowPass), static_cast<float> (x.highPass),
                static_cast<float> (x.inputGain), static_cast<float> (x.slew),
                static_cast<float> (x.feedback), static_cast<float> (x.crossover),
                static_cast<float> (x.tone), static_cast<float> (x.width),
                static_cast<float> (x.wet), static_cast<float> (x.drive)});
        }
        else if (type == EffectType::Equalizer)
        {
            for (std::size_t band = 0; band < settings.equalizer.bands.size(); ++band)
                equalizer->setGain (band, settings.equalizer.bands[band].gain);
        }
        else if (type == EffectType::RoomReverb)
            roomReverb->dryWet = unit (settings.roomReverb.dryWet, 0.25);
        else if (type == EffectType::NoiseGate)
            noiseGate->dryWet = unit (settings.noiseGate.dryWet, 0.5);
        else if (type == EffectType::ModelDistortion)
            modelDistortion->setMix (settings.modelDistortion.dryWet);
    }

    double rate = 48000.0;
};
} // namespace

EffectSlotConfig performancePadSlot (const PerformanceEffect effect) noexcept
{
    EffectSlotConfig slot;
    slot.enabled = true;
    switch (effect)
    {
        case PerformanceEffect::LowPass:
            slot.type = EffectType::Filter;
            slot.filter.filter = {FilterType::LP12, true, 15000.0, 0.0};
            slot.filter.dryWet = 1.0F;
            break;
        case PerformanceEffect::Variverb:
            slot.type = EffectType::BigReverb;
            slot.bigReverb = {0.5F, 0.7F, 0.14F, 0.8F, 0.78F, 0.0F, 0.75F, 0.75F, 0.6F, 0.4F};
            break;
        case PerformanceEffect::Fragments:
            slot.type = EffectType::ModelDelay;
            slot.delay.length = {0.5, 0.5};
            slot.modelDelay.feedback = 0.25;
            slot.modelDelay.wet = 0.5;
            break;
        case PerformanceEffect::Emulsion:
            slot.type = EffectType::Chorus;
            slot.chorus = {0.3F, 0.3F, 0.5F, 0.25F};
            break;
        default:
            break;
    }
    return slot;
}

struct EffectRack::State
{
    State (const RuntimeEffectChain& config, double sampleRate)
        : rate (sampleRateOrDefault (sampleRate)),
          bypass (config.bypass), routing (config.routing),
          generation (config.generation),
          feedback (unit (config.feedback, 0.0)),
          feedbackCoefficient (-std::expm1 (-1.0 / (0.010 * rate)))
    {
        for (std::size_t slot = 0; slot < slots.size(); ++slot)
            slots[slot].configure (config.slots[slot], rate);
        for (std::size_t row = 0; row < pads.size(); ++row)
        {
            auto slot = config.performance[row];
            if (slot.type == EffectType::Empty)
                slot = performancePadSlot (performancePadEffects[row]);
            pads[row].configure (slot, rate);
        }
        if (usesFeedback())
            feedbackDelay.resize (
                static_cast<std::size_t> (
                    1 + std::lround (0.0029 * rate)));
    }

    [[nodiscard]] bool usesMixedRouting() const noexcept
    {
        return routing == EffectRouting::Mixed
            || routing == EffectRouting::MixedFeedback;
    }

    [[nodiscard]] bool usesFeedback() const noexcept
    {
        return routing == EffectRouting::MixedFeedback
            || routing == EffectRouting::ParallelFeedback;
    }

    void resetFeedback() noexcept
    {
        std::fill (feedbackDelay.begin(), feedbackDelay.end(),
                   std::array<float, 2> {});
        feedbackEnvelope = {};
        feedbackWrite = 0;
    }

    void conditionFeedbackInput (float& left, float& right) noexcept
    {
        const auto delayed = feedbackDelay[feedbackWrite];
        for (std::size_t channel = 0; channel < delayed.size(); ++channel)
        {
            auto& output = channel == 0 ? left : right;
            const double sample = static_cast<double> (output)
                + feedback * delayed[channel];
            feedbackEnvelope[channel] += feedbackCoefficient
                * (std::abs (sample) - feedbackEnvelope[channel]);
            output = finiteSample (
                sample / std::sqrt (
                    1.0 + 0.3 * sample * sample
                    + 3.0 * feedbackEnvelope[channel] * feedbackEnvelope[channel]));
        }
    }

    void storeFeedbackOutput (float left, float right) noexcept
    {
        feedbackDelay[feedbackWrite] = {left, right};
        if (++feedbackWrite == feedbackDelay.size())
            feedbackWrite = 0;
    }

    void setPad (std::size_t row, const PerformancePad& pad) noexcept
    {
        auto& slot = pads[row];
        if (slot.type == EffectType::Filter && slot.filter)
            slot.filter->setCutoff (frequency (pad.x), pad.y);
        else if (slot.type == EffectType::BigReverb && slot.bigReverb)
        {
            slot.bigReverb->setDecay (pad.x);
            slot.bigReverb->setDampingGain (pad.y);
        }
        else if (slot.type == EffectType::ModelDelay && slot.delay)
        {
            auto& delay = *slot.delay;
            const auto x = unit (pad.x, 1.0);
            const auto y = unit (pad.y, 0.0);
            lowPassPad (delay, x);
            delay.timing.length = {0.475 * (1.0 - y) + 0.025, 0.475 * (1.0 - y) + 0.025};
            delay.tempo = 0.0;
        }
        else if (slot.type == EffectType::Chorus && slot.chorus)
        {
            slot.chorus->gains = ChorusState::mixGains (pad.x);
            slot.chorus->setSpeed (pad.y);
        }
    }

    static void lowPassPad (DelayState& delay, double x) noexcept
    {
        delay.lowPass = detail::Biquad (detail::BiquadResponse::Lowpass,
            detail::frequencyAngle (frequency (x), delay.rate), modelPassQ);
    }

    static bool supports (EffectType type, EffectSlotParameter parameter) noexcept
    {
        return (type == EffectType::Chorus && (parameter == EffectSlotParameter::ChorusSpeed
                    || parameter == EffectSlotParameter::ChorusMix))
            || (type == EffectType::BigReverb && parameter == EffectSlotParameter::BigReverbMix)
            || (type == EffectType::UtilityGain && parameter == EffectSlotParameter::UtilityGain);
    }

    float previewBase (std::size_t slot, EffectSlotParameter parameter, float base) const noexcept
    {
        const auto& value = previews[slot][static_cast<std::size_t> (parameter)];
        return value.active ? value.value : base;
    }

    std::array<SlotState, 12> slots;
    std::array<SlotState, 4> pads;
    std::array<PerformancePad, 4> padValues {};
    std::array<bool, 4> padSeen {};
    std::array<std::array<EffectSlotPreview, 4>, 12> previews {};
    std::array<std::uint64_t, 12> previewGenerations {};
    bool performanceEnabled = false;
    double rate = 48000.0;
    bool bypass = false;
    EffectRouting routing = EffectRouting::Mixed;
    std::uint64_t generation = 0;
    double feedback = 0.0, feedbackCoefficient = 0.0;
    std::array<double, 2> feedbackEnvelope {};
    std::vector<std::array<float, 2>> feedbackDelay;
    std::size_t feedbackWrite = 0;
};

EffectRack::EffectRack (const RuntimeEffectChain& config, double sampleRate)
    : state (nullptr)
{
    if (! planSimpleDelayStorage (config, sampleRate).valid)
        throw EffectRackStorageError {};
    state = std::make_unique<State> (config, sampleRate);
}

EffectRack::~EffectRack() = default;

void EffectRack::reset() noexcept
{
    for (auto& slot : state->slots)
        slot.reset();
    for (auto& pad : state->pads)
        pad.reset();
    state->resetFeedback();
}

void EffectRack::adoptStateFrom (EffectRack& previous, bool presetSlots) noexcept
{
    if (state->rate != previous.state->rate)
        return;
    for (std::size_t row = 0; row < state->pads.size(); ++row)
        if (state->pads[row].type == previous.state->pads[row].type
            && state->pads[row].enabled == previous.state->pads[row].enabled)
            state->pads[row].adoptFrom (previous.state->pads[row]);
    state->padValues = previous.state->padValues;
    state->padSeen = previous.state->padSeen;
    state->performanceEnabled = previous.state->performanceEnabled;
    if (! presetSlots || state->bypass != previous.state->bypass
        || state->routing != previous.state->routing
        || ! std::equal (state->slots.begin(), state->slots.end(), previous.state->slots.begin(),
            [] (const SlotState& current, const SlotState& before)
            { return current.type == before.type && current.enabled == before.enabled; }))
        return;
    for (std::size_t slot = 0; slot < state->slots.size(); ++slot)
        state->slots[slot].adoptFrom (previous.state->slots[slot]);
    for (std::size_t slot = 0; slot < state->slots.size(); ++slot)
    {
        for (const auto& preview : previous.state->previews[slot])
            if (preview.active && preview.generation > state->generation)
                state->previews[slot][static_cast<std::size_t> (preview.parameter)] = preview;
        if (previous.state->previewGenerations[slot] > state->generation)
            state->previewGenerations[slot] = previous.state->previewGenerations[slot];
    }
    for (std::size_t slot = 0; slot < state->slots.size(); ++slot)
        for (const auto& preview : state->previews[slot])
            if (preview.active)
                (void) setSlotPreview (preview);
    if (state->feedback == previous.state->feedback && state->usesFeedback())
    {
        state->feedbackDelay = std::move (previous.state->feedbackDelay);
        state->feedbackEnvelope = previous.state->feedbackEnvelope;
        state->feedbackWrite = previous.state->feedbackWrite;
    }
}

bool EffectRack::setSlotPreview (const EffectSlotPreview& preview) noexcept
{
    if (preview.slot >= state->slots.size() || preview.generation < state->generation
        || preview.generation < state->previewGenerations[preview.slot]
        || (preview.active && (! std::isfinite (preview.value) || preview.value < 0.0F || preview.value > 1.0F)))
        return false;
    const auto& slot = state->slots[preview.slot];
    const auto parameter = static_cast<std::size_t> (preview.parameter);
    if (slot.type != preview.type || ! slot.enabled || parameter >= 4
        || ! State::supports (slot.type, preview.parameter))
        return false;
    state->previewGenerations[preview.slot] = preview.generation;
    state->previews[preview.slot][parameter] = preview;
    if (slot.type == EffectType::Chorus)
    {
        const auto speed = state->previewBase (preview.slot, EffectSlotParameter::ChorusSpeed, slot.settings.chorus.speed);
        const auto mix = state->previewBase (preview.slot, EffectSlotParameter::ChorusMix, slot.settings.chorus.dryWet);
        setChorus (preview.slot, speed, mix);
    }
    else if (slot.type == EffectType::BigReverb)
        setBigReverbMix (preview.slot, state->previewBase (
            preview.slot, EffectSlotParameter::BigReverbMix, slot.settings.bigReverb.dryWet));
    else if (slot.type == EffectType::UtilityGain)
        setUtilityGain (preview.slot, state->previewBase (
            preview.slot, EffectSlotParameter::UtilityGain, slot.settings.utilityGainNormalized));
    return true;
}

float EffectRack::slotPreviewBase (std::size_t slot, EffectSlotParameter parameter, float base) const noexcept
{
    const auto index = static_cast<std::size_t> (parameter);
    return slot < state->slots.size() && index < 4 ? state->previewBase (slot, parameter, base) : base;
}

void EffectRack::adoptUtilityStateFrom (EffectRack& previous) noexcept
{
    if (state->rate != previous.state->rate
        || state->bypass != previous.state->bypass
        || state->routing != previous.state->routing
        || ! std::equal (
            state->slots.begin(), state->slots.end(), previous.state->slots.begin(),
            [] (const SlotState& current, const SlotState& before)
            {
                return current.type == before.type && current.enabled == before.enabled;
            }))
        return;
    for (std::size_t slot = 0; slot < state->slots.size(); ++slot)
        state->slots[slot].adoptUtilityStateFrom (previous.state->slots[slot]);
}

void EffectRack::setPerformance (const PerformanceConfig& config) noexcept
{
    if (! validPerformanceConfig (config))
        return;
    state->performanceEnabled = config.audioEffects;
    for (std::size_t row = 0; row < state->pads.size(); ++row)
    {
        const auto& next = config.pads[row];
        auto& old = state->padValues[row];
        const bool assignmentChanged = old.effect != next.effect;
        if (assignmentChanged && state->padSeen[row])
            state->pads[row].reset();
        if (next.effect == PerformanceEffect::None)
        {
            old = next;
            state->padSeen[row] = true;
            continue;
        }
        const bool update = next.contact || ! old.hold || assignmentChanged || ! state->padSeen[row];
        const auto x = old.x, y = old.y;
        if (update && (old.x != next.x || old.y != next.y || ! state->padSeen[row] || assignmentChanged))
            state->setPad (row, next);
        old = next;
        if (! update)
        {
            old.x = x;
            old.y = y;
        }
        state->padSeen[row] = true;
    }
}

void EffectRack::processPerformance (float* left, float* right, std::size_t frames,
                                     double tempoBpm) noexcept
{
    if (! state->performanceEnabled)
        return;
    for (std::size_t row = 0; row < state->pads.size(); ++row)
    {
        const auto& pad = state->padValues[row];
        if (pad.effect != PerformanceEffect::None && (pad.contact || pad.hold))
            state->pads[row].processBlock (left, right, frames, tempoBpm);
    }
}

void EffectRack::processBlock (float* fx1Left, float* fx1Right, float* fx2Left, float* fx2Right,
                               std::size_t frames, double tempoBpm, std::size_t stillFrames) noexcept
{
    if (state->bypass)
        return;
    if (stillFrames > 0)   // tropic: fixes.py, "the effects can stand still"
    {
        stillFrames = std::min (stillFrames, frames);
        // tropic: a model delay rests with the others, its glide held where it was; it wakes with the whole block the key
        // falls in, not at the key (fixes.py, "the model delays stand still too")
        const bool wakes = stillFrames < frames;
        const auto runs = [this] (std::size_t slot) { return state->slots[slot].type == EffectType::ModelDelay; };
        const auto lane = [&] (std::size_t first, float* left, float* right)
        {
            for (std::size_t slot = first; slot < first + 6; ++slot)
            {
                const auto from = wakes && runs (slot) ? std::size_t {0} : stillFrames;
                if (from < frames)
                    state->slots[slot].processBlock (left + from, right + from, frames - from, tempoBpm);
            }
        };
        if (state->usesFeedback())
            for (std::size_t frame = 0; frame < frames; ++frame)
            {
                const bool still = frame < stillFrames;
                if (! still)
                    state->conditionFeedbackInput (fx1Left[frame], fx1Right[frame]);
                for (std::size_t slot = 0; slot < 6; ++slot)
                    if (! still || (wakes && runs (slot)))
                        state->slots[slot].processBlock (fx1Left + frame, fx1Right + frame, 1, tempoBpm);
                if (! still)
                    state->storeFeedbackOutput (fx1Left[frame], fx1Right[frame]);
            }
        else
            lane (0, fx1Left, fx1Right);
        if (state->usesMixedRouting())
            for (std::size_t frame = 0; frame < frames; ++frame)
            {
                fx2Left[frame] = finiteAdd (fx2Left[frame], fx1Left[frame]);
                fx2Right[frame] = finiteAdd (fx2Right[frame], fx1Right[frame]);
                fx1Left[frame] = 0.0F;
                fx1Right[frame] = 0.0F;
            }
        lane (6, fx2Left, fx2Right);
        return;
    }
    if (state->usesFeedback())
    {
        for (std::size_t frame = 0; frame < frames; ++frame)
        {
            state->conditionFeedbackInput (fx1Left[frame], fx1Right[frame]);
            for (std::size_t slot = 0; slot < 6; ++slot)
                state->slots[slot].processBlock (
                    fx1Left + frame, fx1Right + frame, 1, tempoBpm);
            state->storeFeedbackOutput (fx1Left[frame], fx1Right[frame]);
        }
    }
    else
        for (std::size_t slot = 0; slot < 6; ++slot)
            state->slots[slot].processBlock (fx1Left, fx1Right, frames, tempoBpm);
    if (state->usesMixedRouting())
        for (std::size_t frame = 0; frame < frames; ++frame)
        {
            fx2Left[frame] = finiteAdd (fx2Left[frame], fx1Left[frame]);
            fx2Right[frame] = finiteAdd (fx2Right[frame], fx1Right[frame]);
            fx1Left[frame] = 0.0F;
            fx1Right[frame] = 0.0F;
        }
    for (std::size_t slot = 6; slot < 12; ++slot)
        state->slots[slot].processBlock (fx2Left, fx2Right, frames, tempoBpm);
}
} // namespace solstice::synth
