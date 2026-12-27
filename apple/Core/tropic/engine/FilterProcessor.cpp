#include "FilterProcessor.h"
#include "Biquad.h"
#include "Modulation.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <limits>
#include <vector>
#include <utility>

namespace solstice::synth
{
namespace
{
constexpr double butterworth = 0.70710678118654752;
constexpr double combOutputGain = 1.41421356237309505;
// Some filter types are silent at the start of each note, as Equator2 is.
// The output then fades in over startupFadeFrames.
constexpr std::size_t startupSilenceFrames = 128;
constexpr std::size_t startupFadeFrames = 128;
// Below this offset, the cutoff changes by less than 0.33 percent.
constexpr double controlEpsilon = 1.0 / 2048.0;

using detail::Biquad;
using Response = detail::BiquadResponse;

double bounded (double value, double low, double high, double fallback) noexcept
{
    return detail::isFinite (value) ? std::clamp (value, low, high) : fallback;
}

double clean (double value) noexcept
{
    return detail::cleanSample (value);
}

double angle (double cutoffHz, double rate) noexcept
{
    return detail::frequencyAngle (cutoffHz, rate);
}

// tropic: a ladder's soft clip, its input's and its feedback's alike: a cubic that bends from the start and is flat at 1 from
// 1.5 up (fixes.py, "the ladder's input saturates as its feedback does")
double ladderClip (double value) noexcept
{
    value = std::clamp (value, -1.5, 1.5);
    return value * (1.0 - (4.0 / 27.0) * value * value);
}

double ladderClipGain (double drive) noexcept
{
    return 0.6103 * std::pow (drive, -2.642) + 0.3903;
}

// tropic: 1 - exp (-x) at 64 places from 0 to pi (fixes.py, "the ladder's own table")
const std::array<double, 64> ladderPoles = []
{
    std::array<double, 64> poles {};
    for (std::size_t i = 0; i < poles.size(); ++i)
        poles[i] = 1.0 - std::exp (-detail::pi * static_cast<double> (i) / 63.0);
    return poles;
}();

struct Ladder
{
    // tropic: Studio's ladder, fitted harmonic by harmonic to its takes of made-up presets (types 0, 1, 4, 5 at four
    // cutoffs and two resonances, each within 0.03 dB): four one-pole stages, each g/1.3 x (its input now + 0.3 x its
    // input a sample ago) + (1 - g) x its own last output (the one-pole with a zero at -0.3 of Huovilainen's digital
    // Moog ladder), the fourth stage fed back a sample late, g from the cutoff's angle by Valimaki and Huovilainen's
    // tuning polynomial. Solstice's ladder (zero-delay stages) has the same shape low down but keeps its level as the
    // cutoff rises, where Studio's high-pass loses 7.5 dB at cutoff 0.9.
    using History = std::array<double, 8>;      // each stage's last input (0 to 3) and last output (4 to 7)

    void tune (double w) noexcept
    {
        // tropic: read on a straight line from the table above, at the angle bent by the bilinear tangent and held at pi: 26
        // ringing filters agree to 0.12 cents, and the hold with noise at cutoff 1 (fixes.py, "the ladder's own table")
        const double at = std::min (2.0 * std::tan (0.5 * w) / detail::pi, 1.0) * 63.0;
        const auto place = std::min (static_cast<std::size_t> (at), std::size_t {62});
        pole = ladderPoles[place] + (at - static_cast<double> (place)) * (ladderPoles[place + 1] - ladderPoles[place]);
    }

    double process (FilterType type, double input, History& history) const noexcept
    {
        // tropic: the fed-back fourth stage saturates (fixes.py, "the ladder's feedback saturates")
        const double back = saturation > 0.0
            ? backGain * ladderClip (backDrive * saturation * history[7]) / saturation : history[7];
        const double drive = input - feedback * back;
        const double hold = 1.0 - pole, take = pole / 1.3;
        const auto stage = [hold, take] (double value, double& last, double& out)
        {
            const double result = clean (take * (value + 0.3 * last) + hold * out);
            last = value;
            out = result;
            return result;
        };
        const double first = stage (drive, history[0], history[4]);
        const double second = stage (first, history[1], history[5]);
        const double third = stage (second, history[2], history[6]);
        const double fourth = stage (third, history[3], history[7]);
        // Each high-pass pole is 1 minus its low-pass response.
        if (type == FilterType::HP12)
            return drive - 2.0 * first + second;
        if (type == FilterType::HP24)
            return drive - 4.0 * (first + third) + 6.0 * second + fourth;
        return type == FilterType::LP12 ? second : fourth;
    }

    double pole = 0.0, feedback = 0.0;
    double saturation = 0.0, backDrive = 1.0, backGain = 1.0;   // tropic: fixes.py, "the ladder's feedback saturates"
};

// tropic: Studio's state-variable filters (fixes.py, "the state-variable filters are Studio's own"). Its noise is the same
// in every take, so 61 takes of it through these filters were held against the noise without one, sample by sample.
//
// Types 7 to 9 are one plain digital loop: the low integrator takes the band as it was, the band integrator what is left
// of the input. The low-pass is the low, the band-pass twice the band, the high-pass what is left. The damping is
// 2 - 1.9 resonance, held at 2 - f where that is less. f comes from the cutoff's angle by the curve below (to 2e-6 at five
// cutoffs from 0.5 to 0.9) and stops at 1.261367. What is left over is 1e-4 of the sound or less.
//
// Types 10 to 12 are two trapezoidal stages at the cutoff itself, one damped by 2 - 1.98 resonance and the other always by
// 1 / 0.95; the band-pass is 1.44 times their bands. What is left over is 5e-5 of the sound or less.
struct StateVariable
{
    struct History { double band = 0.0, low = 0.0; };

    static StateVariable loop (double w, double resonance) noexcept
    {
        StateVariable result;
        result.plain = true;
        result.g = std::min (w * (0.94390865 + w * (0.05672443 + w * (0.02333388 - 0.00159265 * w))), 1.261367);
        if (w > 1.5)
            result.g = 1.261367;    // past where the curve was read it has long stopped
        result.damping = std::min (2.0 - 1.9 * resonance, 2.0 - result.g);
        return result;
    }

    static StateVariable stage (double w, double damping) noexcept
    {
        StateVariable result;
        result.damping = damping;
        result.g = std::tan (0.5 * w);
        result.a1 = 1.0 / (1.0 + result.g * (result.g + damping));
        return result;
    }

    double process (Response response, double input, History& history) const noexcept
    {
        double band, low, high;
        if (plain)
        {
            low = clean (history.low + g * history.band);
            high = input - low - damping * history.band;
            band = clean (history.band + g * high);
            history = { band, low };
        }
        else
        {
            band = a1 * (history.band + g * (input - history.low));
            low = history.low + g * band;
            high = input - damping * band - low;
            history.band = clean (2.0 * band - history.band);
            history.low = clean (2.0 * low - history.low);
        }
        return response == Response::Lowpass ? low : response == Response::Bandpass ? band : high;
    }

    double damping = 0.0, g = 0.0, a1 = 0.0;
    bool plain = false;
};

// tropic: Studio's band-pass and notch (types 2 and 3), read from its takes of a low saw at six resonances and of a sine
// on the peak at seven levels (fixes.py, "the band-pass and the notch ring"): one state-variable stage whose damping falls
// in a straight line, 2 - 2 resonance and 4 - 3.8 resonance, and whose band integrator saturates, flat from 2.5 up. At full
// resonance only that saturation holds the band-pass down. The band-pass is twice the band; the notch is what the
// damping leaves of the input.
struct BandStage
{
    void tune (double w) noexcept
    {
        g = std::tan (0.5 * w);
        a1 = 1.0 / (1.0 + g * (g + damping));
    }

    double process (bool notch, double input, StateVariable::History& history) const noexcept
    {
        const double band = a1 * (history.band + g * (input - history.low));
        const double low = history.low + g * band;
        history.band = clean (saturate (2.0 * band - history.band));
        history.low = clean (2.0 * low - history.low);
        return notch ? input - damping * band : 2.0 * band;
    }

    static double saturate (double value) noexcept
    {
        constexpr double top = 2.5;
        const double x = std::clamp (value, -top, top);
        const double square = x * x / (top * top);
        return x * (1.0 + square * (-1.0 + square * (0.6 - square / 7.0)));
    }

    double damping = 0.0, g = 0.0, a1 = 0.0;
};

double fold (double input) noexcept
{
    const double phase = std::fmod (input + 1.0, 4.0);
    return 1.0 - std::abs ((phase < 0.0 ? phase + 4.0 : phase) - 2.0);
}

} // namespace

struct FilterProcessor::State
{
    State (const FilterConfig& config, double rate)
        : type (config.type), toneEnabled (config.toneEnabled), tonePost (config.tonePost),
          sampleRate (rate)
    {
        baseDrive = bounded (config.drive, 0.0, 1.0, 0.0);
        updateDrive (baseDrive);
        if (type == FilterType::Comb)
        {
            additiveComb = config.additiveComb;
            const double seconds = additiveComb
                ? bounded (config.combDelaySeconds, 0.0002, 0.02, 0.0101)
                : bounded (config.combDelaySeconds, 0.0005, 0.05, 0.005);
            delay.resize (static_cast<std::size_t> (std::ceil (rate * (additiveComb ? 0.02 : 0.05))) + 2);
            baseCombDelay = additiveComb ? (seconds - 0.0002) / 0.0198
                                         : std::log (seconds / 0.0005) / std::log (100.0);
            setCombDelay (seconds);
            baseCombMix = bounded (config.combMix, -1.0, 1.0, 0.0);
            combMix = baseCombMix;
            baseCombFeedback = bounded (
                config.combFeedback, -0.99, 0.99, 0.0);
            feedback = baseCombFeedback;
        }
        else if (type == FilterType::Saturation || type == FilterType::Wavefolder)
        {
            baseWaveBias = bounded (
                config.waveshaperBias, 0.0, 1.0, 0.0);
            baseWaveLevel = bounded (
                config.waveshaperLevel, 0.0, 1.0, 1.0);
            normalizedWaveLevel = config.normalizedWaveshaperLevel;
            // tropic: Studio's bias is a share of the wave's own size (fixes.py, "the shaper's bias follows the wave")
            bias = biasShare * baseWaveBias;
            level = baseWaveLevel;
            sizeStep = 1.0 - std::exp (-36.0 / rate);   // tropic: one slope of 28 ms (fixes.py, "a bias rises on one slope")
            {
                // tropic: Studio's saturation and fold end in a one-pole high-pass at 10 Hz, not two poles at 25
                // (fixes.py, "the shapers' high-pass, one pole at 10 Hz"); bilinear, K = tan (pi fc / rate)
                const double k = std::tan (0.5 * angle (10.0, rate));
                shaperHighpass = Biquad();
                shaperHighpass.b0 = 1.0 / (1.0 + k);
                shaperHighpass.b1 = -shaperHighpass.b0;
                shaperHighpass.a1 = (k - 1.0) / (k + 1.0);
            }
            // tropic: Studio shapes at four times the rate and comes back through a filter that is the same both ways, so
            // the sound is 25 of those steps late: a windowed sinc round 6.25 samples (fixes.py, "the shaper comes back late")
            double sum = 0.0;
            for (std::size_t tap = 0; tap < shaperTaps.size(); ++tap)
            {
                const double at = static_cast<double> (tap) + 1.0 - 6.25, turn = angle (0.27, 1.0) * at;
                const double across = angle (0.5, 1.0) * at / 5.5;
                shaperTaps[tap] = std::abs (at) < 5.5
                    ? std::sin (turn) / turn * (0.42 + 0.5 * std::cos (across) + 0.08 * std::cos (2.0 * across)) : 0.0;
                sum += shaperTaps[tap];
            }
            for (auto& tap : shaperTaps)
                tap /= sum;
        }
        else
        {
            switch (type)
            {
                case FilterType::SvHP12: case FilterType::SvHP24: response = Response::Highpass; break;
                case FilterType::BP:
                case FilterType::SvBP12: case FilterType::SvBP24: response = Response::Bandpass; break;
                case FilterType::Notch: response = Response::Notch; break;
                default: break;
            }
            cascade = type >= FilterType::SvLP24 && type <= FilterType::SvHP24;
            stateVariable = type >= FilterType::SvLP12 && type <= FilterType::SvHP24;
            baseResonance = bounded (config.resonance, 0.0, 1.0, 0.1);
            updateResonance (baseResonance);
            cutoff = bounded (config.cutoffHz, 20.0, 15000.0, 1000.0);
            keytracking = bounded (config.keytracking, -1.0, 1.0, 0.0);
            tune (60);
        }
        if (toneEnabled)
        {
            baseToneHighpass = std::clamp (
                std::log (bounded (
                    config.toneHighpassHz, 10.0, 15000.0, 10.0) / 10.0)
                    / std::log (1500.0),
                0.0, 1.0);
            baseToneLowpass = std::clamp (
                std::log (bounded (
                    config.toneLowpassHz, 10.0, 15000.0, 15000.0) / 10.0)
                    / std::log (1500.0),
                0.0, 1.0);
            toneHighpass = Biquad (Response::Highpass,
                angle (toneFrequency (baseToneHighpass), rate), butterworth);
            toneLowpass = Biquad (Response::Lowpass,
                angle (toneFrequency (baseToneLowpass), rate), butterworth);
        }
    }

    void reset (int note, bool noteStart) noexcept
    {
        channels = {};
        together = true;
        steady = false;
        write = 0;
        validFrames = 0;
        // tropic: Studio Player starts a note through these filters at once, as through the others: no silence and no
        // fade at its start (Solstice's 128 silent frames and 128 of fade, after Equator2 2.5.1)
        startupFrames = 0;
        static_cast<void> (noteStart);
        const bool tunedResonance = resonanceOffset != 0.0;
        const bool wasLed = std::exchange (led, false);
        ledFrames = 0;
        if (cutoffOffset != 0.0 || tunedResonance || wasLed
            || (keytracking != 0.0 && note != tunedNote))
        {
            cutoffOffset = 0.0;
            resonanceOffset = 0.0;
            tunedResonanceOffset = 0.0;
            if (tunedResonance)
                updateResonance (baseResonance);
            tune (note);
        }
    }

    void moveNote (int note) noexcept   // tropic: (fixes.py, "mono and the voice cap")
    {
        if (keytracking != 0.0 && note != tunedNote)
            tune (note);
    }

    void modulateCutoff (float offset) noexcept
    {
        if (cutoff == 0.0 || offset == cutoffOffset)
            return;
        cutoffOffset = bounded (offset, -1.0, 1.0, 0.0);
        if (std::abs (cutoffOffset - tunedCutoffOffset) >= controlEpsilon
            || cutoffOffset == 0.0)
            tune (tunedNote);
    }

    double offsetHz (const float offset) const noexcept
    {
        const auto by = bounded (offset, -1.0, 1.0, 0.0);
        return by == 0.0 ? cutoff : std::clamp (cutoff * std::pow (750.0, by), 20.0, 15000.0);
    }

    void leadCutoff (const float* from, const float offset, const double samples) noexcept
    {
        if (cutoff == 0.0)
            return;
        if (from != nullptr || ! led)
            ledHz = offsetHz (from != nullptr ? *from : offset);
        const bool still = led && from == nullptr && offset == cutoffOffset && ledHz == ledTo;
        led = true;
        if (still)
            return;
        cutoffOffset = tunedCutoffOffset = offset;
        ledTo = offsetHz (offset);
        // tropic: and is a sample ahead of the sound all the way (fixes.py, "a filter's lines run ahead of its sound")
        const auto ahead = samples / 100.0;
        ledFrames = ledHz == ledTo ? 1 : static_cast<int> (std::ceil (samples - ahead)) + 1;
        ledStep = (ledTo - ledHz) / samples;
        ledHz += ahead * ledStep;
    }

    void followCutoff() noexcept
    {
        if (ledFrames == 0)
            return;
        tune (tunedNote);
        ledHz = --ledFrames <= 1 ? ledTo : ledHz + ledStep;
    }

    std::optional<float> cutoffPosition() const noexcept
    {
        if (cutoff == 0.0)
            return std::nullopt;
        const auto base = std::log (cutoff / 20.0) / std::log (750.0);
        return static_cast<float> (std::clamp (base + tunedCutoffOffset, 0.0, 1.0));
    }

    void modulateResonance (float offset) noexcept
    {
        if (cutoff == 0.0 || offset == resonanceOffset)
            return;
        resonanceOffset = bounded (offset, -1.0, 1.0, 0.0);
        if (std::abs (resonanceOffset - tunedResonanceOffset) < controlEpsilon
            && resonanceOffset != 0.0)
            return;
        tunedResonanceOffset = resonanceOffset;
        updateResonance (std::clamp (
            baseResonance + resonanceOffset, 0.0, 1.0));
        tune (tunedNote);
    }

    std::optional<float> resonancePosition() const noexcept
    {
        if (cutoff == 0.0)
            return std::nullopt;
        return static_cast<float> (appliedResonance);
    }

    void modulateDrive (float offset) noexcept
    {
        if (offset == driveOffset)
            return;
        driveOffset = bounded (offset, -1.0, 1.0, 0.0);
        updateDrive (std::clamp (
            baseDrive + driveOffset, 0.0, 1.0));
    }

    std::optional<float> drivePosition() const noexcept
    {
        if (type == FilterType::Comb)
            return std::nullopt;
        return static_cast<float> (appliedDrive);
    }

    void modulateToneHighpass (float offset) noexcept
    {
        if (! toneEnabled || offset == toneHighpassOffset)
            return;
        toneHighpassOffset = bounded (offset, -1.0, 1.0, 0.0);
        if (std::abs (toneHighpassOffset - tunedToneHighpassOffset) < controlEpsilon
            && toneHighpassOffset != 0.0)
            return;
        tunedToneHighpassOffset = toneHighpassOffset;
        toneHighpass = Biquad (
            Response::Highpass,
            angle (toneFrequency (std::clamp (
                baseToneHighpass + toneHighpassOffset, 0.0, 1.0)),
                sampleRate),
            butterworth);
    }

    void modulateToneLowpass (float offset) noexcept
    {
        if (! toneEnabled || offset == toneLowpassOffset)
            return;
        toneLowpassOffset = bounded (offset, -1.0, 1.0, 0.0);
        if (std::abs (toneLowpassOffset - tunedToneLowpassOffset) < controlEpsilon
            && toneLowpassOffset != 0.0)
            return;
        tunedToneLowpassOffset = toneLowpassOffset;
        toneLowpass = Biquad (
            Response::Lowpass,
            angle (toneFrequency (std::clamp (
                baseToneLowpass + toneLowpassOffset, 0.0, 1.0)),
                sampleRate),
            butterworth);
    }

    void setCombDelay (double seconds) noexcept
    {
        const double samples = additiveComb ? 1.0 + sampleRate * seconds
                                            : std::max (1.0, sampleRate * seconds);
        delayFrames = static_cast<std::size_t> (samples);
        delayFraction = samples - static_cast<double> (delayFrames);
        if (additiveComb)
            combAllpass = (1.0 - delayFraction) / (1.0 + delayFraction);
    }

    void modulateCombDelay (float offset) noexcept
    {
        if (type != FilterType::Comb || offset == combDelayOffset)
            return;
        combDelayOffset = bounded (offset, -1.0, 1.0, 0.0);
        const auto value = std::clamp (baseCombDelay + combDelayOffset, 0.0, 1.0);
        setCombDelay (additiveComb ? 0.0002 + 0.0198 * value : 0.0005 * std::pow (100.0, value));
        combMoving = combMovingFrames;   // tropic: fixes.py, "Equator 1's moving comb"
        if (! additiveComb)
            validFrames = std::min (validFrames, delayFrames);
    }

    void modulateCombMix (float offset) noexcept
    {
        if (type != FilterType::Comb || offset == combMixOffset)
            return;
        combMixOffset = bounded (offset, -1.0, 1.0, 0.0);
        combMix = std::clamp (baseCombMix + combMixOffset, -1.0, 1.0);
    }

    void modulateCombFeedback (float offset) noexcept
    {
        if (type != FilterType::Comb || offset == combFeedbackOffset)
            return;
        combFeedbackOffset = bounded (offset, -1.0, 1.0, 0.0);
        feedback = std::clamp (
            baseCombFeedback + combFeedbackOffset, -0.99, 0.99);
    }

    void modulateWaveshaperBias (float offset) noexcept
    {
        if (offset == waveBiasOffset)
            return;
        waveBiasOffset = bounded (offset, -1.0, 1.0, 0.0);
        bias = biasShare * std::clamp (                  // tropic: Studio's bias (fixes.py, "the shaper's bias follows the wave")
            baseWaveBias + waveBiasOffset, 0.0, 1.0);
    }

    void modulateWaveshaperLevel (float offset) noexcept
    {
        if (offset == waveLevelOffset)
            return;
        waveLevelOffset = bounded (offset, -1.0, 1.0, 0.0);
        const auto adjusted = std::clamp (
            (normalizedWaveLevel ? *normalizedWaveLevel : baseWaveLevel) + waveLevelOffset, 0.0, 1.0);
        level = normalizedWaveLevel ? mixerGain (static_cast<float> (adjusted)) : adjusted;   // tropic: no 1.4
    }

    void continueFrom (const State& previous, int note) noexcept
    {
        reset (note, true);
        if (previous.type != type)
            return;
        channels = previous.channels;
        together = previous.together;
        startupFrames = previous.startupFrames;
        if (delay.size() == previous.delay.size())
        {
            std::copy (previous.delay.begin(), previous.delay.end(), delay.begin());
            write = previous.write;
            validFrames = previous.validFrames;
        }
    }

    float process (float input, std::size_t index) noexcept
    {
        auto& channel = channels[index];
        double value = clean (input);
        if (toneEnabled && ! tonePost)
            value = tone (value, channel);
        if (type == FilterType::Comb)
        {
            const auto tap = write >= delayFrames ? write - delayFrames : write + delay.size() - delayFrames;
            const double past = validFrames >= delayFrames ? delay[tap][index] : 0.0;
            if (additiveComb)
            {
                double delayed = past;
                if (combMoving != 0)   // tropic: an allpass on the move clicks: read on a straight line until it has
                {                      // stood still, then fade over (fixes.py, "Equator 1's moving comb")
                    const auto older = tap == 0 ? delay.size() - 1 : tap - 1;
                    const double earlier = validFrames > delayFrames ? delay[older][index] : 0.0;
                    const double line = past + delayFraction * (earlier - past);
                    const double still = combMoving == combMovingFrames ? line
                        : delayFraction == 0.0 ? past : combAllpass * past + channel.combPrevious;
                    channel.combPrevious = delayFraction == 0.0 ? 0.0 : past - combAllpass * still;
                    delayed = still + static_cast<double> (combMoving) / combMovingFrames * (line - still);
                }
                else if (delayFraction == 0.0)
                    channel.combPrevious = 0.0; // A unity allpass would alternate the old state forever.
                else
                {
                    delayed = combAllpass * past + channel.combPrevious;
                    channel.combPrevious = past - combAllpass * delayed;
                }
                delay[write][index] = clean (value + feedback * delayed);
                value += combMix * delayed;
            }
            else
            {
                const auto older = tap == 0 ? delay.size() - 1 : tap - 1;
                const double earlier = validFrames > delayFrames ? delay[older][index] : 0.0;
                const double delayed = past + delayFraction * (earlier - past);
                delay[write][index] = clean (value + feedback * delayed);
                const double combWet = 0.5 + 0.5 * combMix;
                value = combOutputGain * ((1.0 - combWet) * value + combWet * delayed);
            }
        }
        else if (type == FilterType::Saturation || type == FilterType::Wavefolder)
        {
            channel.waveSize += sizeStep * (std::abs (value) - channel.waveSize);
            const double offset = bias * driveGain * channel.waveSize;     // tropic: fixes.py, "the shaper's bias follows the wave"
            value = shaperHighpass.process (
                level * shape (driveGain * value + offset),   // tropic: only the high-pass takes the bias out (fixes.py, "a bias is heard as it comes")
                channel.shaperHighpass);
            // tropic: the last eleven, written twice so that they always lie in a row (fixes.py, "the shaper comes back late")
            const auto place = channel.shapedPlace;
            const double shaped = value;
            value = 0.0;
            for (std::size_t tap = 0; tap < shaperTaps.size(); ++tap)
                value += shaperTaps[tap] * channel.shaped[place + tap];
            channel.shapedPlace = place == 0 ? shaperTaps.size() - 1 : place - 1;
            channel.shaped[channel.shapedPlace] = channel.shaped[channel.shapedPlace + shaperTaps.size()] = shaped;
        }
        else
        {
            // tropic: a ladder's input goes through the curve its feedback does, at a Drive of 0 too (fixes.py, "the ladder's
            // input saturates as its feedback does")
            if (ceiling > 0.0)
                value = ceiling * ladderClip (driveGain * value);
            if (ladder.feedback != 0.0)
                value = ladder.process (type, ladderGain * value, channel.ladder);
            else if (stateVariable)
            {
                value = sv.process (response, value, channel.sv[0]);
                if (cascade)
                    value = svSecond.process (response, value, channel.sv[1]);
            }
            else        // tropic: fixes.py, "the band-pass and the notch ring"
                value = bandStage.process (type == FilterType::Notch, value, channel.sv[0]);
            value *= responseGain;
        }
        if (toneEnabled && tonePost)
            value = tone (value, channel);
        constexpr double limit = 4.0;
        if (startupFrames > startupFadeFrames)
            return 0.0F;
        const double cleaned = std::clamp (clean (value), -limit, limit);
        if (startupFrames == 0)
            return static_cast<float> (cleaned);
        // The filter history runs during the silence. Fade in the output so the
        // first sound after the silence does not start with a step.
        const auto faded = static_cast<double> (startupFadeFrames + 1 - startupFrames);
        return static_cast<float> (cleaned * faded / static_cast<double> (startupFadeFrames));
    }

    // tropic (speed): one ear's work while both hear the same, to the bit; the other's history is copied when they part
    void frame (float& left, float& right) noexcept
    {
        if (together)
        {
            if (std::memcmp (&left, &right, sizeof (float)) == 0)
            {
                left = right = process (left, 0);
                if (type == FilterType::Comb)
                    delay[write][1] = delay[write][0];
                return;
            }
            together = false;
            channels[1] = channels[0];
        }
        left = process (left, 0);
        right = process (right, 1);
    }

    void modulate (const std::array<float, 10>& offsets) noexcept
    {
        if (led)
            followCutoff();
        else
            modulateCutoff (offsets[0]);
        if (steady && std::memcmp (offsets.data() + 1, lastOffsets.data() + 1, 9 * sizeof (float)) == 0)
            return;
        modulateResonance (offsets[1]);
        modulateDrive (offsets[2]);
        modulateCombDelay (offsets[3]);
        modulateCombMix (offsets[4]);
        modulateCombFeedback (offsets[5]);
        modulateWaveshaperBias (offsets[6]);
        modulateWaveshaperLevel (offsets[7]);
        modulateToneHighpass (offsets[8]);
        modulateToneLowpass (offsets[9]);
        lastOffsets = offsets;
        steady = std::all_of (offsets.begin() + 1, offsets.end(), [] (float offset) { return std::abs (offset) <= 1.0F; });
    }

    void advance() noexcept
    {
        if (startupFrames != 0)
            --startupFrames;
        if (delay.empty())
            return;
        if (combMoving != 0)
            --combMoving;
        if (additiveComb ? validFrames < delay.size() : validFrames <= delayFrames)
            ++validFrames;
        if (++write == delay.size())
            write = 0;
    }

private:
    struct Channel
    {
        std::array<StateVariable::History, 2> sv;
        Ladder::History ladder {};
        double combPrevious = 0.0;
        Biquad::History toneHighpass, toneLowpass, shaperHighpass;
        std::array<double, 22> shaped {};
        std::size_t shapedPlace = 0;
        double waveSize = 0.0;     // tropic: fixes.py, "the shaper's bias follows the wave"
    };

    void tune (int note) noexcept
    {
        tunedNote = note;
        tunedCutoffOffset = cutoffOffset;
        auto frequency = cutoff;
        if (led)
            frequency = ledHz;
        else if (cutoffOffset != 0.0)
            frequency = std::clamp (cutoff * std::pow (750.0, cutoffOffset), 20.0, 15000.0);
        if (note != keyNote)   // tropic (speed): the key's share stays while the cutoff moves
        {
            keyNote = note;
            keyFactor = std::exp2 (keytracking * (note - 60) / 12.0);
        }
        const double w = angle (frequency * keyFactor, sampleRate);
        if (ladder.feedback != 0.0)
            ladder.tune (w);
        else if (cascade)   // tropic: fixes.py, "the state-variable filters are Studio's own"
        {
            sv = StateVariable::stage (w, 2.0 - 1.98 * appliedResonance);
            svSecond = StateVariable::stage (w, 1.0 / 0.95);
        }
        else if (stateVariable)
            sv = StateVariable::loop (w, appliedResonance);
        else            // tropic: fixes.py, "the band-pass and the notch ring"
            bandStage.tune (w);
    }

    double shape (double input) const noexcept
    {
        // tropic: Studio's shapers, read sample by sample from its takes of a sine swept in level: the saturation is a
        // sine up to its peak and flat beyond it, the wavefolder a sine
        constexpr double quarter = 1.5707963267948966;
        return type == FilterType::Saturation ? std::sin (std::clamp (input, -quarter, quarter)) : std::sin (input);
    }

    double tone (double input, Channel& channel) const noexcept
    {
        return toneLowpass.process (toneHighpass.process (input, channel.toneHighpass), channel.toneLowpass);
    }

    static double toneFrequency (double value) noexcept
    {
        return 10.0 * std::pow (1500.0, std::clamp (value, 0.0, 1.0));
    }

    void updateResonance (double resonance) noexcept
    {
        appliedResonance = resonance;
        responseGain = 1.0;
        ladder.feedback = 0.0;
        if (type == FilterType::Notch || type == FilterType::BP)     // tropic: fixes.py, "the band-pass and the notch ring"
            bandStage.damping = type == FilterType::Notch ? 4.0 - 3.8 * resonance : 2.0 - 2.0 * resonance;
        else if (stateVariable)     // tropic: fixes.py, "the state-variable filters are Studio's own"
            responseGain = response != Response::Bandpass ? 1.0 : cascade ? 1.44 : 2.0;
        else
        {
            // tropic: four times, from how ringing filters fade; 3.96 let them die too soon (fixes.py, "the ladder's own table")
            const auto amount = 0.1 + 0.9 * resonance;
            ladder.feedback = 4.0 * amount;
            // tropic: fixes.py, "the ladder's feedback saturates"
            ladder.saturation = ladderUnit;
            // tropic: a low-pass is made louder at its input: the same while the resonance stands, another sound while it
            // moves (fixes.py, "the ladder's gain is at its input")
            ladderGain = type == FilterType::HP12 || type == FilterType::HP24 ? 1.0 : 1.0 + 2.0 * amount;
            responseGain = 1.2 * ladderUnit;            // tropic: Studio's high-pass, +0.82 dB at resonance 0.1 and 0.7
        }
    }

    void updateDrive (double drive) noexcept
    {
        appliedDrive = drive;
        // tropic: Studio's drive, read from its takes of a low saw at drive 0.25, 0.5 and 1 and a press that sweeps it:
        // the saturation's gain is 10^(2 drive) as the fold's; the two-pole ladders drive as the four-pole ones; the
        // state-variable filters take no drive at all
        if (type == FilterType::Saturation || type == FilterType::Wavefolder)
            driveGain = std::pow (10.0, 2.0 * drive);
        else if (type == FilterType::HP24 || type == FilterType::LP24
                 || type == FilterType::HP12 || type == FilterType::LP12)
        {
            // tropic: fixes.py, "the ladder's input saturates as its feedback does"
            // Read from a sine, alone and four high, through the high-pass at twelve drives: each within 0.4 %.
            driveGain = 1.2035 * std::exp (3.28 * drive);
            ceiling = ladderClipGain (driveGain) / ladderUnit;
            // tropic: fixes.py, "the ladder's feedback saturates"
            ladder.backDrive = 0.04 * driveGain + 0.96;
            ladder.backGain = ladderClipGain (ladder.backDrive);
        }
        // tropic: nor do the band-pass and the notch (fixes.py, "the band-pass and the notch take no drive")
        else if ((type >= FilterType::SvLP12 && type <= FilterType::SvHP24) || type == FilterType::BP || type == FilterType::Notch)
            driveGain = 1.0;
        else
            driveGain = std::exp2 (4.0 * drive);
    }

    FilterType type;
    bool toneEnabled, tonePost;
    double sampleRate, cutoff = 0.0, keytracking = 0.0;
    double baseResonance = 0.1, resonanceOffset = 0.0;
    double baseDrive = 0.0, driveOffset = 0.0;
    double appliedResonance = 0.1, appliedDrive = 0.0;
    double baseToneHighpass = 0.0, baseToneLowpass = 1.0;
    double toneHighpassOffset = 0.0, toneLowpassOffset = 0.0;
    double baseCombDelay = 0.5, combDelayOffset = 0.0;
    double baseCombMix = 0.0, combMixOffset = 0.0;
    double baseCombFeedback = 0.0, combFeedbackOffset = 0.0;
    double baseWaveBias = 0.0, waveBiasOffset = 0.0;
    double baseWaveLevel = 1.0, waveLevelOffset = 0.0;
    std::optional<double> normalizedWaveLevel;
    double cutoffOffset = 0.0;
    double ledHz = 0.0, ledTo = 0.0, ledStep = 0.0;   // tropic: (fixes.py, "a cutoff goes in straight lines of Hz")
    int ledFrames = 0;
    bool led = false;
    double tunedCutoffOffset = 0.0, tunedResonanceOffset = 0.0;
    double tunedToneHighpassOffset = 0.0, tunedToneLowpassOffset = 0.0;
    double responseGain = 1.0;
    int tunedNote = 60;
    Response response = Response::Lowpass;
    bool stateVariable = false, cascade = false;
    double driveGain = 1.0, bias = 0.0, sizeStep = 0.0, level = 1.0;
    static constexpr double ladderUnit = 0.9203;    // tropic: what a ladder does to a small sound at a Drive of 0
    double ladderGain = 1.0;   // tropic: (fixes.py, "the ladder's gain is at its input")
    double ceiling = 0.0;   // tropic: of a ladder's input (fixes.py, "the ladder's input saturates as its feedback does")
    bool additiveComb = false;
    static constexpr int combMovingFrames = 100;
    int combMoving = 0;   // tropic: samples until a moved comb is read as a still one (fixes.py, "Equator 1's moving comb")
    double delayFraction = 0.0, combAllpass = 0.0, combMix = 0.0, feedback = 0.0;
    std::size_t delayFrames = 0, write = 0, validFrames = 0;
    std::size_t startupFrames = 0;
    std::vector<std::array<double, 2>> delay;
    std::array<Channel, 2> channels {};
    bool together = true;   // tropic (speed): both ears have had the same all along, and only channels[0] is up to date
    bool steady = false;    // tropic (speed): lastOffsets are in, each within reach
    std::array<float, 10> lastOffsets {};
    int keyNote = -1;       // tropic (speed): the note that keyFactor is for
    double keyFactor = 1.0;
    BandStage bandStage;
    StateVariable sv, svSecond;
    Ladder ladder;
    Biquad toneHighpass, toneLowpass, shaperHighpass;
    std::array<double, 11> shaperTaps {};
    static constexpr double biasShare = 1.46;   // tropic: (fixes.py, "a bias rises on one slope")
};

FilterProcessor::FilterProcessor (const FilterConfig& config, double sampleRate)
{
    if (! std::isfinite (sampleRate) || sampleRate < 1.0 || sampleRate > 384000.0)
        sampleRate = 48000.0;
    if (config.enabled && config.type >= FilterType::LP12 && config.type <= FilterType::Wavefolder)
        state = std::make_unique<State> (config, sampleRate);
}

FilterProcessor::~FilterProcessor() = default;

void FilterProcessor::reset() noexcept
{
    if (state)
        state->reset (60, false);
}

void FilterProcessor::startNote (int note) noexcept
{
    if (state)
        state->reset (std::clamp (note, 0, 127), true);
}

void FilterProcessor::moveNote (int note) noexcept   // tropic: (fixes.py, "mono and the voice cap")
{
    if (state)
        state->moveNote (std::clamp (note, 0, 127));
}

void FilterProcessor::leadCutoff (const float* from, const float offset, const double samples) noexcept
{
    if (state)
        state->leadCutoff (from, offset, samples);
}

void FilterProcessor::modulateCutoff (float offset) noexcept
{
    if (state)
        state->modulateCutoff (offset);
}

std::optional<float> FilterProcessor::cutoffPosition() const noexcept
{
    return state ? state->cutoffPosition() : std::nullopt;
}

void FilterProcessor::modulate (const std::array<float, 10>& offsets) noexcept
{
    if (state)
        state->modulate (offsets);
}

void FilterProcessor::modulateResonance (float offset) noexcept
{
    if (state)
        state->modulateResonance (offset);
}

std::optional<float> FilterProcessor::resonancePosition() const noexcept
{
    return state ? state->resonancePosition() : std::nullopt;
}

void FilterProcessor::modulateDrive (float offset) noexcept
{
    if (state)
        state->modulateDrive (offset);
}

std::optional<float> FilterProcessor::drivePosition() const noexcept
{
    return state ? state->drivePosition() : std::nullopt;
}

void FilterProcessor::modulateToneHighpass (float offset) noexcept
{
    if (state)
        state->modulateToneHighpass (offset);
}

void FilterProcessor::modulateToneLowpass (float offset) noexcept
{
    if (state)
        state->modulateToneLowpass (offset);
}

void FilterProcessor::modulateCombDelay (float offset) noexcept
{
    if (state)
        state->modulateCombDelay (offset);
}

void FilterProcessor::modulateCombMix (float offset) noexcept
{
    if (state)
        state->modulateCombMix (offset);
}

void FilterProcessor::modulateCombFeedback (float offset) noexcept
{
    if (state)
        state->modulateCombFeedback (offset);
}

void FilterProcessor::modulateWaveshaperBias (float offset) noexcept
{
    if (state)
        state->modulateWaveshaperBias (offset);
}

void FilterProcessor::modulateWaveshaperLevel (float offset) noexcept
{
    if (state)
        state->modulateWaveshaperLevel (offset);
}

void FilterProcessor::continueFrom (const FilterProcessor& previous, int note) noexcept
{
    if (! state)
        return;
    if (previous.state)
        state->continueFrom (*previous.state, std::clamp (note, 0, 127));
    else
        state->reset (std::clamp (note, 0, 127), true);
}

void FilterProcessor::processBlock (float* left, float* right, std::size_t frames) noexcept
{
    if (! state)
        return;
    for (std::size_t i = 0; i < frames; ++i)
    {
        state->frame (left[i], right[i]);
        state->advance();
    }
}
} // namespace solstice::synth
