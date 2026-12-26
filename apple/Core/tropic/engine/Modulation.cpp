#include "Modulation.h"
#include "Biquad.h"
#include "ExpressionBend.h"
#include "PerformanceConfig.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace solstice::synth
{
EnvelopeCurve::EnvelopeCurve (double slope) noexcept
{
    if (std::isfinite (slope) && std::abs (slope) > 1.0e-12)
    {
        rate = 10.0 * std::clamp (slope, -1.0, 1.0);
        scale = 1.0 / std::expm1 (rate);
    }
}

double EnvelopeCurve::progress (double fraction) const noexcept
{
    return rate == 0.0 ? fraction : std::expm1 (rate * fraction) * scale;
}

bool EnvelopeCurve::linear() const noexcept
{
    return rate == 0.0;
}

double envelopeBeats (double raw) noexcept
{
    static constexpr std::array<double, 29> beats {
        0.0, 1.0 / 32.0, 1.0 / 24.0, 3.0 / 64.0, 1.0 / 16.0,
        1.0 / 12.0, 3.0 / 32.0, 1.0 / 8.0, 1.0 / 6.0, 3.0 / 16.0,
        1.0 / 4.0, 1.0 / 3.0, 3.0 / 8.0, 1.0 / 2.0, 2.0 / 3.0,
        3.0 / 4.0, 1.0, 4.0 / 3.0, 1.5, 2.0, 8.0 / 3.0, 3.0, 4.0,
        16.0 / 3.0, 6.0, 8.0, 32.0 / 3.0, 12.0, 16.0};
    const auto unit = detail::isFinite (raw) ? std::clamp (raw, 0.0, 1.0) : 0.0;
    return beats[static_cast<std::size_t> (
        std::round (unit * static_cast<double> (beats.size() - 1)))];
}

double syncedEnvelopeSeconds (const double raw, const double requestedTempo) noexcept
{
    const auto tempo = detail::isFinite (requestedTempo) && requestedTempo > 0.0
        ? requestedTempo : 120.0;
    return envelopeBeats (raw) * 60.0 / tempo;
}

float envelopeStep (const float raw) noexcept   // tropic: 28 steps, as in envelopeBeats
{
    return std::round (std::clamp (raw, 0.0F, 1.0F) * 28.0F) / 28.0F;
}

double modulationSyncBeats (const double raw) noexcept
{
    const auto value = detail::isFinite (raw) ? std::clamp (raw, 0.0, 1.0) : 0.0;
    const auto& division = performanceDivisions[static_cast<std::size_t> (
        std::round (value * static_cast<double> (performanceDivisions.size() - 1)))];
    return static_cast<double> (division.numerator) / division.denominator;
}

float VoiceEnvelope::next (const EnvelopeSettings& settings, double rate, bool released) noexcept
{
    if (! detail::isFinite (rate) || rate <= 0.0)
        rate = 48000.0;
    if (settings.repeat == EnvelopeRepeat::AdsR && settings.attackCurve.linear())
    {
        if (releaseStart < 0.0)
        {
            if (previousAttack >= 0.0 && previousAttack != settings.attackSeconds)
            {
                if (elapsed < previousAttack)
                    elapsed *= settings.keepsTime ? 1.0 : static_cast<double> (settings.attackSeconds)   // tropic: as in the header
                        / previousAttack;
                else if (elapsed > 0.0)
                    elapsed = elapsed - previousAttack + settings.attackSeconds;
            }
            previousAttack = settings.attackSeconds;
            double decayTime = elapsed - settings.attackSeconds - settings.holdSeconds;   // tropic: fixes.py, "a mod envelope's shortest attack"
            if (! settings.keepsTime && decayTime > 0.0 && previousDecay > 0.0   // tropic: as above
                && previousDecay != settings.decaySeconds)
            {
                decayTime *= static_cast<double> (settings.decaySeconds) / previousDecay;
                elapsed = settings.attackSeconds + settings.holdSeconds + decayTime;
            }
            double value = settings.sustainLevel;
            if (decayTime < 0.0)
                value = settings.attackSeconds > 0.0F ? std::min (1.0, elapsed / settings.attackSeconds) : 1.0;   // tropic: as above, with only the hold
            else if (decayTime < settings.decaySeconds)
            {
                value = 1.0 + (settings.sustainLevel - 1.0)
                    * settings.decayCurve.progress (decayTime / settings.decaySeconds);
            }
            previousDecay = settings.decaySeconds;
            previousRelease = settings.releaseSeconds;
            if (! released)
            {
                elapsed += 1.0 / rate;
                return static_cast<float> (value);
            }
            releaseStart = value;
            elapsed = 0.0;
        }
        else if (previousRelease > 0.0 && previousRelease != settings.releaseSeconds)
            elapsed *= static_cast<double> (settings.releaseSeconds) / previousRelease;
        previousRelease = settings.releaseSeconds;
        if (elapsed >= settings.releaseSeconds)
            return 0.0F;
        const auto value = releaseStart
            * (1.0 - settings.releaseCurve.progress (
                elapsed / settings.releaseSeconds));
        elapsed += 1.0 / rate;
        return static_cast<float> (value);
    }
    if (previousAttack >= 0.0 && previousAttack != settings.attackSeconds
        && stage == Stage::Attack && ! settings.keepsTime)   // tropic: as above
    {
        elapsed *= previousAttack > 0.0
            ? static_cast<double> (settings.attackSeconds) / previousAttack : 1.0;
    }
    if (previousDecay > 0.0 && previousDecay != settings.decaySeconds
        && stage == Stage::Decay && elapsed > 0.0 && ! settings.keepsTime)   // tropic: a moved decay leaves the hold before it alone
        elapsed *= static_cast<double> (settings.decaySeconds) / previousDecay;
    if (previousRelease > 0.0 && previousRelease != settings.releaseSeconds
        && stage == Stage::Release)
        elapsed *= static_cast<double> (settings.releaseSeconds) / previousRelease;
    if (previousPluckWidth > 0.0 && previousPluckWidth != settings.pluckWidthSeconds
        && stage == Stage::Pluck)
        elapsed *= static_cast<double> (settings.pluckWidthSeconds) / previousPluckWidth;
    previousAttack = settings.attackSeconds;
    previousDecay = settings.decaySeconds;
    previousRelease = settings.releaseSeconds;
    previousPluckWidth = settings.pluckWidthSeconds;
    if (stage != Stage::Complete
        && stage != Stage::Release
        && stage != Stage::Pluck
        && released)
    {
        if (settings.repeat == EnvelopeRepeat::AdsPr)
        {
            stage = Stage::Pluck;
            releaseStart = current;
            elapsed = 0.0;
        }
        else
        {
            stage = Stage::Release;
            releaseStart = current;
            elapsed = 0.0;
        }
    }
    while (steps)   // tropic: fixes.py, "envelopes go in steps"
    {
        const auto length = stage == Stage::Attack ? settings.attackSeconds
            : stage == Stage::Decay ? settings.decaySeconds
            : stage == Stage::Pluck ? settings.pluckWidthSeconds : std::numeric_limits<float>::infinity();
        if (elapsed < length)
            break;
        elapsed -= length;
        const auto ended = stage;
        stage = ended == Stage::Attack ? Stage::Decay
            : ended == Stage::Pluck || settings.repeat == EnvelopeRepeat::Adr ? Stage::Release : Stage::Sustain;
        if (ended == Stage::Decay)
            releaseStart = settings.sustainLevel;
    }
    const auto increment = 1.0 / rate;
    const auto startStage = stage;
    double value = current;
    switch (stage)
    {
    case Stage::Attack:
    {
        if (settings.attackSeconds <= 0.0)
        {
            value = 1.0;
            stage = Stage::Decay;
            elapsed = -static_cast<double> (settings.holdSeconds);   // tropic: as below
            break;
        }
        const auto fraction = std::clamp (
            elapsed / static_cast<double> (settings.attackSeconds), 0.0, 1.0);
        value = attackStart + (1.0 - attackStart)
            * settings.attackCurve.progress (fraction);
        if (fraction >= 1.0)
        {
            value = 1.0;
            stage = Stage::Decay;
            elapsed = -static_cast<double> (settings.holdSeconds);   // tropic: fixes.py, "a mod envelope's shortest attack"
        }
        break;
    }
    case Stage::Decay:
    {
        if (settings.decaySeconds <= 0.0)
        {
            value = settings.sustainLevel;
            elapsed = 0.0;
            stage = settings.repeat == EnvelopeRepeat::Adr ? Stage::Release
                : settings.repeat == EnvelopeRepeat::AdAdr ? Stage::Attack
                : Stage::Sustain;
            if (stage == Stage::Release)
                releaseStart = value;
            if (stage == Stage::Attack)
                attackStart = value;
            break;
        }
        const auto fraction = std::clamp (
            elapsed / static_cast<double> (settings.decaySeconds), 0.0, 1.0);
        value = 1.0 + (settings.sustainLevel - 1.0)
            * settings.decayCurve.progress (fraction);
        if (fraction >= 1.0)
        {
            value = settings.sustainLevel;
            elapsed = 0.0;
            stage = settings.repeat == EnvelopeRepeat::Adr ? Stage::Release
                : settings.repeat == EnvelopeRepeat::AdAdr ? Stage::Attack
                : Stage::Sustain;
            if (stage == Stage::Release)
                releaseStart = value;
            if (stage == Stage::Attack)
                attackStart = value;
        }
        break;
    }
    case Stage::Sustain:
        value = settings.sustainLevel;
        break;
    case Stage::Pluck:
    {
        const auto fraction = std::clamp (
            settings.pluckWidthSeconds > 0.0F
                ? elapsed / static_cast<double> (settings.pluckWidthSeconds)
                : 1.0,
            0.0, 1.0);
        const auto rise = std::min (fraction * 2.0, 1.0);
        const auto fall = std::max (2.0 * fraction - 1.0, 0.0);
        const auto peak = releaseStart
            + (1.0 - releaseStart) * settings.pluckLevel;
        value = fraction < 0.5
            ? releaseStart + (peak - releaseStart) * rise
            : peak + (releaseStart - peak) * fall;
        if (fraction >= 1.0)
        {
            stage = Stage::Release;
            elapsed = 0.0;
            releaseStart = current;
        }
        break;
    }
    case Stage::Release:
    {
        const auto fraction = settings.releaseSeconds > 0.0F
            ? elapsed / static_cast<double> (settings.releaseSeconds) : 1.0;
        value = fraction >= 1.0 ? 0.0
            : releaseStart * (1.0 - settings.releaseCurve.progress (
                std::clamp (fraction, 0.0, 1.0)));
        if (fraction >= 1.0)
            stage = Stage::Complete;
        break;
    }
    case Stage::Complete:
        value = 0.0;
        break;
    }
    current = value;
    if (stage == startStage)
        elapsed += increment;
    return static_cast<float> (value);
}

// tropic: worked out every 441st of a second with a line between, the time left over carried into the next turn,
// and no turn shorter than a hair over two of those steps, so the shortest creeps back through its shape (fixes.py, "Equator 1's envelope loop")
float VoiceEnvelope::loop (const EnvelopeSettings& settings, double rate) noexcept
{
    constexpr double step = 1.0 / 441.0;
    if (! detail::isFinite (rate) || rate <= 0.0)
        rate = 48000.0;
    if (loopAlong < 0.0 || loopAlong >= 1.0)
    {
        const auto rise = std::max (0.0, static_cast<double> (settings.attackSeconds));
        const auto fall = std::max (static_cast<double> (settings.decaySeconds), 2.00104 * step - rise);
        // it stands at its beginning for the first step, and is read the 20 samples ahead that a pitch takes to follow
        const bool begins = loopAlong < 0.0;
        loopAlong = begins ? 0.2 : loopAlong - 1.0;
        // tropic: a new length keeps the place in the whole turn, not in its rise or its fall ("Equator 1's moved envelopes")
        const auto turn = rise + std::max (0.0, fall);
        const auto top = rise / turn;
        const auto take = [&] (double remaining)
        {
            loopFrom = loopTo;
            loopPlace += remaining / turn;
            if (loopPlace > 1.0 - 1.0e-9)
                loopPlace = std::max (0.0, loopPlace - 1.0);
            loopTo = loopPlace < top ? settings.attackCurve.progress (loopPlace / top)
                : 1.0 - settings.decayCurve.progress ((loopPlace - top) / (1.0 - top));
        };
        take (begins ? 0.0 : step);
        if (! settings.keepsTime)   // tropic: Equator 2's alone (fixes.py, "a note's envelopes fade in")
            loopTo = fadedIn (loopTo, false, settings);
        if (begins)
            loopFrom = loopTo;
    }
    current = loopFrom + (loopTo - loopFrom) * loopAlong;
    loopAlong += 1.0 / (rate * step);
    return static_cast<float> (current);
}

// tropic: a note's first two steps are silent, or at the top when the attack is shorter than a step. Meanwhile the Level
// knob comes in, a quarter of it for two steps, then three quarters, then all; what is wired to it is there at once.
// The caller multiplies by the whole level, so this is a share of that (fixes.py, "a note's envelopes fade in")
double VoiceEnvelope::fadedIn (double value, bool atOnce, const EnvelopeSettings& settings) noexcept
{
    if (stepsTaken > 2)
        return value;
    const auto now = std::clamp (settings.levelKnob * knobShare (stepsTaken) + settings.levelWire, 0.0F, 1.0F);
    if (++stepsTaken < 3)
        value = atOnce ? 1.0 : 0.0;
    return settings.level > 0.0F ? value * now / settings.level : 0.0;
}

float VoiceEnvelope::stepped (const EnvelopeSettings& settings, double rate, bool released) noexcept
{
    constexpr double perSecond = 441.0;
    if (! detail::isFinite (rate) || rate <= 0.0)
        rate = 48000.0;
    if (loopAlong < 0.0 || loopAlong >= 1.0)
    {
        // as a loop's, it is read 20 samples ahead
        const bool begins = loopAlong < 0.0;
        loopAlong = begins ? 0.2 : loopAlong - 1.0;
        steps = true;
        current = loopTo;
        // a rise and a fall last whole steps, at least one (a hair less here, so that adding up steps cannot miss the end)
        const auto whole = [] (float seconds)
        {
            return static_cast<float> (std::max (1.0, std::floor (seconds * perSecond + 1.0e-4)) / perSecond - 1.0e-6);
        };
        auto stepSettings = settings;
        stepSettings.attackSeconds = whole (settings.attackSeconds);
        stepSettings.decaySeconds = whole (settings.decaySeconds);
        if (stepsTaken == 2)   // the Sustain knob comes in as the Level knob does
            stepSettings.sustainLevel = std::clamp (settings.sustainKnob * knobShare (2)
                + settings.sustainWire, 0.0F, 1.0F);
        loopFrom = begins ? 0.0 : loopTo;
        loopTo = fadedIn (next (stepSettings, perSecond, released), settings.attackSeconds * perSecond < 1.0, settings);
    }
    const auto value = loopFrom + (loopTo - loopFrom) * loopAlong;
    loopAlong += perSecond / rate;
    return static_cast<float> (value);
}

float WeightedCurve::weighted (float value) const noexcept
{
    return evaluateModulationRoute (curve, weight, value);
}

float WeightedCurve::apply (float base, float value) const noexcept
{
    return std::clamp (base + offset (value), 0.0F, 1.0F);
}

float WeightedCurve::attackSeconds (float base, float value) const noexcept
{
    const auto attack = apply (base, value);
    return static_cast<float> (0.0001 + 31.9999 * attack * attack);
}

bool ModulationCurveResult::valid() const noexcept
{
    return error == ModulationCurveError::None;
}

bool MultiModCurveResult::valid() const noexcept
{
    return error == ModulationCurveError::None;
}

ModulationCurveResult compileModulationCurve (
    const ModulationCurveInput* points, const std::size_t pointCount,
    const float minimum, const float maximum) noexcept
{
    ModulationCurveResult result;
    if (! std::isfinite (minimum) || ! std::isfinite (maximum) || minimum >= maximum)
    {
        result.error = ModulationCurveError::InvalidCoordinate;
        return result;
    }
    if (pointCount < 2)
    {
        result.error = ModulationCurveError::TooFewPoints;
        return result;
    }
    if (points == nullptr)
    {
        result.error = ModulationCurveError::InvalidCoordinate;
        return result;
    }
    if (pointCount > maxCurvePoints)
    {
        result.error = ModulationCurveError::TooManyPoints;
        return result;
    }

    for (std::size_t index = 0; index < pointCount; ++index)
    {
        const auto& point = points[index];
        if (! std::isfinite (point.x) || ! std::isfinite (point.y)
            || point.x < minimum || point.x > maximum
            || point.y < minimum || point.y > maximum
            || ! std::isfinite (point.coefficient))
        {
            result.error = ModulationCurveError::InvalidCoordinate;
            return result;
        }
        if (std::abs (point.coefficient) > 1.0F)
        {
            result.error = ModulationCurveError::UnsupportedCoefficient;
            return result;
        }
        if (index > 0 && point.x < points[index - 1].x)
        {
            result.error = ModulationCurveError::UnorderedPoints;
            return result;
        }
        result.curve.points[index] = point;
    }
    result.curve.pointCount = pointCount;
    result.curve.straight = pointCount == 2 && points[0].x == 0.0F && points[1].x == 1.0F
        && points[0].coefficient == 0.0F;   // tropic (speed)
    return result;
}

MultiModCurveResult compileMultiModCurve (
    const ModulationCurveInput* points, const std::size_t pointCount) noexcept
{
    MultiModCurveResult result;
    if (pointCount < 2)
    {
        result.error = ModulationCurveError::TooFewPoints;
        return result;
    }
    if (points == nullptr)
    {
        result.error = ModulationCurveError::InvalidCoordinate;
        return result;
    }
    if (pointCount > maxMultiModCurvePoints)
    {
        result.error = ModulationCurveError::TooManyPoints;
        return result;
    }
    for (std::size_t index = 0; index < pointCount; ++index)
    {
        const auto& point = points[index];
        if (! std::isfinite (point.x) || ! std::isfinite (point.y)
            || point.x < 0.0F || point.x > 1.0F
            || point.y < 0.0F || point.y > 1.0F
            || ! std::isfinite (point.coefficient)
            || std::abs (point.coefficient) > 1.0F)
        {
            result.error = ModulationCurveError::InvalidCoordinate;
            return result;
        }
        if (index > 0 && point.x < points[index - 1].x)
        {
            result.error = ModulationCurveError::UnorderedPoints;
            return result;
        }
        result.curve.points[index] = point;
    }
    result.curve.pointCount = pointCount;
    return result;
}

float evaluateBentCurve (
    const ModulationCurve& curve, const float requested) noexcept
{
    if (curve.pointCount == 0)
        return 0.0F;
    const auto value = detail::isFinite (requested) ? requested : curve.points[0].x;
    if (value <= curve.points[0].x)
        return curve.points[0].y;
    for (std::size_t index = 1; index < curve.pointCount; ++index)
    {
        const auto& first = curve.points[index - 1];
        const auto& second = curve.points[index];
        if (first.x == second.x)
            continue;
        if (value <= second.x)
        {
            auto fraction = (value - first.x) / (second.x - first.x);
            if (curve.expression && first.coefficient != 0.0F)
                return static_cast<float> (preset::expressionSegment (
                    first.y, second.y, fraction, first.coefficient));
            if (first.coefficient != 0.0F)
                fraction = static_cast<float> (preset::expressionSegment (   // tropic: by the touches' law (fixes.py, "a wire bends as a touch does")
                    0.0, 1.0, fraction, -static_cast<double> (first.coefficient)));
            return first.y + fraction * (second.y - first.y);
        }
    }
    return curve.points[curve.pointCount - 1].y;
}

float evaluateModulationRoute (
    const ModulationCurve& curve, const float weight, const float value) noexcept
{
    const auto result = weight * evaluateModulationCurve (curve, value);
    return detail::isFinite (result) ? result : 0.0F;
}

MacroRoute compileMacroRoute (
    const RuntimeModulationSource source, const RuntimeModulationDestination destination,
    const bool sharedClock) noexcept
{
    if (source < RuntimeModulationSource::Macro1 || source > RuntimeModulationSource::Macro5)
        return {};
    MacroRoute result;
    result.active = true;
    result.index = static_cast<std::size_t> (source)
        - static_cast<std::size_t> (RuntimeModulationSource::Macro1);
    if ((destination >= RuntimeModulationDestination::ChorusSpeed
         && destination <= RuntimeModulationDestination::SimpleDelayWetRight)
        || destination == RuntimeModulationDestination::PhaserMix
        || destination == RuntimeModulationDestination::FlangerMix
        || destination == RuntimeModulationDestination::ChorusDepth
        || destination == RuntimeModulationDestination::ChorusStereoWidth
        || destination == RuntimeModulationDestination::EffectRoutingFeedback
        || (destination >= RuntimeModulationDestination::RoomReverbDelay
            && destination <= RuntimeModulationDestination::UtilityWidth)
        || (sharedClock && (destination == RuntimeModulationDestination::LfoFrequency
                            || destination == RuntimeModulationDestination::MultiModFrequency)))
        result.scope = MacroRouteScope::Global;
    const auto effectIndex = effectSlotIndex (destination);
    if (effectIndex == 62 || effectIndex == 63 || effectIndex == 119
        || (effectIndex >= 81 && effectIndex <= 95 && (effectIndex - 81) % 3 == 1))
        result.minimum = -1.0F;
    switch (destination)
    {
    case RuntimeModulationDestination::SourceCoarse:
        result.minimum = -1.0F;
        result.scale = 1.0F / 48.0F;
        break;
    case RuntimeModulationDestination::SourceFine:
    case RuntimeModulationDestination::SourcePan:
        result.minimum = -1.0F;   // tropic: 99 cents, and the pan as far as its own control (fixes.py, "what is wired to the fine tuning")
        break;
    case RuntimeModulationDestination::WavetableSymmetry:
    case RuntimeModulationDestination::Filter1CombMix:
    case RuntimeModulationDestination::Filter1CombFeedback:
    case RuntimeModulationDestination::Filter2CombMix:
    case RuntimeModulationDestination::Filter2CombFeedback:
    case RuntimeModulationDestination::SourceFilterCombMix:
    case RuntimeModulationDestination::SourceFilterCombFeedback:
    case RuntimeModulationDestination::EqualizerGain2:
        result.minimum = -1.0F;
        break;
    default:
        break;
    }
    return result;
}

RuntimeModulationDestination effectSlotDestination (const std::size_t index) noexcept
{
    using D = RuntimeModulationDestination;
    const auto offset = [] (D first, std::size_t index) noexcept
    { return static_cast<D> (static_cast<std::size_t> (first) + index); };
    if (index >= 44 && index <= 47) return offset (D::RoomReverbDelay, index - 44);
    if (index == 48) return D::BigReverbRoomSize;
    if (index == 49) return D::BigReverbDecay;
    if (index == 50) return D::BigReverbDensity;
    if (index == 51) return D::BigReverbDampingGain;
    if (index >= 52 && index <= 56) return offset (D::BigReverbDampingFrequency, index - 52);
    if (index == 57) return D::BigReverbMix;
    if (index >= 58 && index <= 67) return offset (D::EffectFilterCutoff, index - 58);
    if (index >= 75 && index <= 80) return offset (D::ModelDistortionDrive, index - 75);
    if (index >= 81 && index <= 95)
    {
        if (index == 85) return D::EqualizerGain2;
        return offset (D::EqualizerFrequency1, index - 81 - (index > 85 ? 1 : 0));
    }
    if (index >= 96 && index <= 101) return offset (D::FlangerRate, index - 96);
    if (index == 103) return D::FlangerMix;
    if (index >= 104 && index <= 108) return offset (D::PhaserPitch, index - 104);
    if (index == 109) return D::PhaserMix;
    if (index >= 110 && index <= 117) return offset (D::NoiseGateAttack, index - 110);
    if (index == 118) return D::UtilityGain;
    if (index >= 119 && index <= 120) return offset (D::UtilityPan, index - 119);
    if (index == 121) return D::EffectFilterMix;
    return static_cast<D> (runtimeDestinationCount);
}

std::size_t effectSlotIndex (const RuntimeModulationDestination destination) noexcept
{
    using D = RuntimeModulationDestination;
    const auto distance = [destination] (D first) noexcept
    { return static_cast<std::size_t> (destination) - static_cast<std::size_t> (first); };
    if (destination == D::BigReverbDecay) return 49;
    if (destination == D::BigReverbDensity) return 50;
    if (destination == D::BigReverbDampingGain) return 51;
    if (destination == D::BigReverbMix) return 57;
    if (destination == D::EqualizerGain2) return 85;
    if (destination == D::FlangerMix) return 103;
    if (destination == D::PhaserMix) return 109;
    if (destination == D::UtilityGain) return 118;
    if (destination >= D::RoomReverbDelay && destination <= D::RoomReverbMix)
        return 44 + distance (D::RoomReverbDelay);
    if (destination == D::BigReverbRoomSize) return 48;
    if (destination >= D::BigReverbDampingFrequency && destination <= D::BigReverbStereoWidth)
        return 52 + distance (D::BigReverbDampingFrequency);
    if (destination >= D::EffectFilterCutoff && destination <= D::EffectFilterMix)
        return destination == D::EffectFilterMix ? 121 : 58 + distance (D::EffectFilterCutoff);
    if (destination >= D::ModelDistortionDrive && destination <= D::ModelDistortionMix)
        return 75 + distance (D::ModelDistortionDrive);
    if (destination >= D::EqualizerFrequency1 && destination <= D::EqualizerQ5)
    {
        const auto position = distance (D::EqualizerFrequency1);
        return 81 + position + (position >= 4 ? 1 : 0);
    }
    if (destination >= D::FlangerRate && destination <= D::FlangerPhase)
        return 96 + distance (D::FlangerRate);
    if (destination >= D::PhaserPitch && destination <= D::PhaserPhase)
        return 104 + distance (D::PhaserPitch);
    if (destination >= D::NoiseGateAttack && destination <= D::NoiseGateHighPass)
        return 110 + distance (D::NoiseGateAttack);
    if (destination >= D::UtilityPan && destination <= D::UtilityWidth)
        return 119 + distance (D::UtilityPan);
    return 122;
}

float MacroRoute::offset (
    const ModulationCurve& curve, const float weight, const float input) const noexcept
{
    return active ? evaluateModulationRoute (
        curve, weight, detail::isFinite (input) ? std::clamp (input, 0.0F, 1.0F) : 0.0F) : 0.0F;
}

float MacroRoute::limit (const float value) const noexcept
{
    return detail::isFinite (value) ? std::clamp (value, minimum, maximum) : 0.0F;
}

float evaluateMultiModCurve (
    const MultiModCurve& curve, const float requested) noexcept
{
    if (curve.pointCount == 0)
        return 0.0F;
    const auto value = detail::isFinite (requested) ? requested : curve.points[0].x;
    if (value <= curve.points[0].x)
    {
        // tropic: of points drawn on top of each other at the left edge the last one is where the shape starts
        // (fixes.py, "a multi-mod starts at its last point on the edge")
        std::size_t start = 0;
        while (start + 1 < curve.pointCount && curve.points[start + 1].x == curve.points[0].x)
            ++start;
        return curve.points[start].y;
    }
    for (std::size_t index = 1; index < curve.pointCount; ++index)
    {
        const auto& first = curve.points[index - 1];
        const auto& second = curve.points[index];
        if (value <= second.x)
        {
            if (second.x == first.x)
                return second.y;
            auto fraction = (value - first.x) / (second.x - first.x);
            // tropic: Studio bends a multi-mod's segment exponentially, (1 - e^(-k f)) / (1 - e^(-k)) with k = 10 x the bend,
            // a positive coefficient bulging the segment up whichever way it runs (fixes.py, "a multi-mod's bends")
            if (first.coefficient != 0.0F)
            {
                const auto k = 10.0 * static_cast<double> (second.y < first.y ? -first.coefficient : first.coefficient);
                const auto bent = (1.0 - std::exp (-k * static_cast<double> (fraction))) / (1.0 - std::exp (-k));
                return static_cast<float> (static_cast<double> (first.y) + bent * static_cast<double> (second.y - first.y));
            }
            return first.y + fraction * (second.y - first.y);
        }
    }
    return curve.points[curve.pointCount - 1].y;
}

float evaluateBipolarModulationRoute (
    const ModulationCurve& curve, const float weight, const float value) noexcept
{
    const auto input = detail::isFinite (value) ? std::clamp (value, -1.0F, 1.0F) : 0.0F;
    // tropic: a wire's curve runs outward from rest, below it upside down (fixes.py, "a wire's curve on a source that goes
    // both ways"); Solstice stretched it from the bottom to the top
    const auto output = input < 0.0F ? -evaluateModulationCurve (curve, -input) : evaluateModulationCurve (curve, input);
    const auto result = weight * output;
    return detail::isFinite (result) ? result : 0.0F;
}

std::uint32_t detail::noteRandomiseSeed (
    const std::size_t stream, const std::size_t lane) noexcept
{
    const auto value = 0x6D2B79F5U
        ^ static_cast<std::uint32_t> (stream + 1) * 0x9E3779B9U
        ^ static_cast<std::uint32_t> (lane + 1) * 0x85EBCA6BU;
    const auto state = detail::nextNoteRandomise (value);
    return state == 0 ? 1 : state;
}

std::uint32_t detail::nextNoteRandomise (
    std::uint32_t value) noexcept
{
    value ^= value << 13;
    value ^= value >> 17;
    value ^= value << 5;
    return value;
}

float detail::lfoRandomValue (const std::uint32_t state) noexcept
{
    return static_cast<float> (state >> 8) / 16777216.0F;   // tropic: (fixes.py, "random LFOs draw from Studio's list")
}

float detail::nextVoiceRandom (std::uint64_t& state) noexcept
{
    state = (state * 0x5DEECE66DULL + 11U) & 0xFFFFFFFFFFFFULL;
    return std::min (static_cast<float> (static_cast<double> (static_cast<std::uint32_t> (state >> 16)) / 4294967296.0), 0.99999994F);
}

float detail::noteRandomiseValue (
    const std::uint32_t state) noexcept
{
    return static_cast<float> (state >> 8) / 16777216.0F;
}

void RuntimeRouteGroups::build (
    const RuntimeModulationRoute* routes, const std::size_t routeCount) noexcept
{
    starts = {};
    targets = {};
    count = routes == nullptr ? 0 : routeCount;
    grouped = count <= order.size();
    if (! grouped)
        return;
    std::array<std::uint16_t, slots + 1> next {};
    for (std::size_t index = 0; index < count; ++index)
    {
        const auto slot = static_cast<std::size_t> (routes[index].destination);
        if (slot >= slots)
        {
            grouped = false;
            return;
        }
        ++next[slot + 1];
        targets[slot] |= 1U << std::min<std::size_t> (routes[index].target, 31);
    }
    for (std::size_t slot = 0; slot < slots; ++slot)
        next[slot + 1] = static_cast<std::uint16_t> (next[slot + 1] + next[slot]);
    starts = next;
    for (std::size_t index = 0; index < count; ++index)
    {
        const auto position = next[static_cast<std::size_t> (routes[index].destination)]++;
        order[position] = static_cast<std::uint16_t> (index);
        places[position] = {static_cast<std::uint8_t> (std::min<std::size_t> (routes[index].target, 255)),
                            static_cast<std::uint8_t> (std::min<std::size_t> (routes[index].parameter, 255))};
    }
}

namespace
{
constexpr int lastMixerGainIndex = 127;

// The audio thread reads mixer gains for each voice and frame. The table keeps the pow calls out of that loop.
const std::array<double, lastMixerGainIndex + 1> mixerGainPoints = []
{
    std::array<double, lastMixerGainIndex + 1> points {};
    for (int sample = 0; sample <= lastMixerGainIndex; ++sample)
    {
        const double minGain = std::pow (10.0, -0.6);
        points[static_cast<std::size_t> (sample)] = (std::pow (
            10.0, -0.6 * (1.0 - static_cast<double> (sample) / lastMixerGainIndex))
            - minGain) / (1.0 - minGain);
    }
    return points;
}();
} // namespace

float mixerGain (float value) noexcept
{
    if (! detail::isFinite (value))
        return 0.0F;
    const auto position = std::clamp (
        static_cast<double> (value), 0.0, 1.0) * lastMixerGainIndex;
    const auto index = static_cast<int> (position);
    const auto lower = mixerGainPoints[static_cast<std::size_t> (index)];
    const auto upper = mixerGainPoints[static_cast<std::size_t> (
        std::min (index + 1, lastMixerGainIndex))];
    return static_cast<float> (
        lower + (upper - lower) * (position - index));
}
} // namespace solstice::synth
