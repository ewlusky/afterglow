#include "SourceProcessor.h"
#include "AssetDecoder.h"
#include "Biquad.h"
#include "MpeSlide.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <atomic>
#include <complex>
#include <cstdint>
#include <limits>
#include <optional>
#include <tuple>
#include <utility>
#include <vector>

namespace solstice::synth
{
namespace
{
inline constexpr std::size_t voiceCount = mpeVoiceCount;
inline constexpr std::size_t grainsPerVoice = 16;   // tropic: Studio's (fixes.py, "grains: sixteen a note")
inline constexpr int maxUnison = 5;
inline constexpr float singleWavetableGain = 0.49202F;  // tropic: Studio Player 1.4.1 plays 0.077 dB louder (0.48768 before)
inline constexpr int middleC = 60;
// tropic: Studio's pulse is high for 0.005 + 0.99 x its Pulse Width of each turn, never wholly up or down (fixes.py, "a
// pulse's width as Studio's")
inline float studioPulseDuty (const float width) noexcept
{
    return 0.005F + 0.99F * std::clamp (width, 0.0F, 1.0F);
}
inline constexpr std::size_t wavetableSize = 1024;
inline constexpr std::size_t storedCycleSize = 2048;
inline constexpr double defaultSampleRate = 48000.0;
inline constexpr double routedReleaseStepSeconds = 109.0 / 48000.0;
inline constexpr double legacyStepSeconds = 100.0 / 44100.0;   // tropic: fixes.py, "Equator 1's note starts"
inline constexpr double pi = 3.14159265358979323846;
inline constexpr float inverseSqrt2 = 0.7071067811865475F;
inline constexpr float wavetableDcStep = 0.001308068F;
inline constexpr float noiseBinWidth = 2.0F / 16777216.0F;
inline constexpr float whiteNoiseGain = 0.992F;
inline constexpr float samplerLevelGain = 0.992F;
inline constexpr float fmInputGain = 0.9774F;  // tropic: Studio's FM index is 0.9668 of Solstice's (1.02 before; the modulator is 0.077 dB louder with Studio's wavetable level)
// tropic: Studio's grains 1.6 dB louder than Solstice had them, read on grains that sound one at a time (fixes.py,
// "grains: Studio's level")
inline constexpr float granularLevelGain = 3.3F * 1.2014F;
// tropic: the two sides of a stereo sample as they are at Stereo Width 1, where Solstice had them 2.8 times as loud
// (fixes.py, "grains: a stereo sample's sides")
inline constexpr float granularSideGain = 1.0F;
inline constexpr float crackleGain = 0.433F;
inline constexpr std::size_t crackleStartupFrames = 192;

// Paul Kellet's pinking filter.
constexpr std::array pinkPoles {0.99886F, 0.99332F, 0.969F, 0.8665F, 0.55F, -0.7616F};
constexpr std::array pinkInputs {0.0555179F, 0.0750759F, 0.153852F, 0.3104856F, 0.5329522F, -0.016898F};
constexpr float pinkGain = 0.0583F;
constexpr float pinkGateMaximum = 0.2976F;

struct StereoFrame
{
    float left = 0.0F;
    float right = 0.0F;
};

float bounded (float value, float low, float high, float fallback = 0.0F) noexcept
{
    return detail::isFinite (value) ? std::clamp (value, low, high) : fallback;
}

bool usesSampleRegions (SourceType source) noexcept
{
    return source == SourceType::Sampler || source == SourceType::Granular;
}

constexpr bool sourceSpecificSlow (RuntimeModulationDestination destination) noexcept
{
    return destination == RuntimeModulationDestination::SourceLevel
        || destination == RuntimeModulationDestination::SourceFine
        || destination == RuntimeModulationDestination::SourcePan
        || destination == RuntimeModulationDestination::SourceRingModAmount
        || destination == RuntimeModulationDestination::SourceFmAmount1
        || destination == RuntimeModulationDestination::SourceFmAmount2
        || destination == RuntimeModulationDestination::SourceNoiseWidth
        || destination == RuntimeModulationDestination::SourceNoiseDensity
        || destination == RuntimeModulationDestination::SourceSend
        || destination == RuntimeModulationDestination::SourceFilterCutoff
        || destination == RuntimeModulationDestination::SourceFilterResonance
        || destination == RuntimeModulationDestination::SourceFilterDrive
        || destination == RuntimeModulationDestination::SourceFilterCombDelay
        || destination == RuntimeModulationDestination::SourceFilterCombMix
        || destination == RuntimeModulationDestination::SourceFilterCombFeedback
        || destination == RuntimeModulationDestination::SourceFilterWaveshaperBias
        || destination == RuntimeModulationDestination::SourceFilterWaveshaperLevel
        || destination == RuntimeModulationDestination::SourceFilterToneHpf
        || destination == RuntimeModulationDestination::SourceFilterToneLpf
        || destination == RuntimeModulationDestination::SourceSampleStartOffset
        || destination == RuntimeModulationDestination::WavetablePosition
        || destination == RuntimeModulationDestination::WavetablePulseWidth
        || destination == RuntimeModulationDestination::WavetableDetune
        || destination == RuntimeModulationDestination::GranularTilt
        || destination == RuntimeModulationDestination::GranularRate
        || destination == RuntimeModulationDestination::GranularSize
        || destination == RuntimeModulationDestination::GranularPitchRandom
        || destination == RuntimeModulationDestination::GranularScanRate
        || destination == RuntimeModulationDestination::GranularPosition
        || destination == RuntimeModulationDestination::GranularShape
        || destination == RuntimeModulationDestination::GranularStartRandom
        || destination == RuntimeModulationDestination::GranularStereoWidth
        || destination == RuntimeModulationDestination::GranularSamplerIndex
        || destination == RuntimeModulationDestination::GranularDirection
        || destination == RuntimeModulationDestination::SourceCoarse
        || (destination >= RuntimeModulationDestination::WavetablePosition
            && destination <= RuntimeModulationDestination::WavetableStereoSpread);
}

// tropic (speed): the same answer from a table made once, not a chain of comparisons on every routed value
constexpr auto sourceSpecificTable = [] {
    std::array<bool, runtimeDestinationCount> table {};
    for (std::size_t i = 0; i < table.size(); ++i)
        table[i] = sourceSpecificSlow (static_cast<RuntimeModulationDestination> (i));
    return table;
}();

inline bool sourceSpecific (RuntimeModulationDestination destination) noexcept
{
    const auto slot = static_cast<std::size_t> (destination);
    return slot < sourceSpecificTable.size() ? sourceSpecificTable[slot] : sourceSpecificSlow (destination);
}

std::size_t routeCacheIndex (RuntimeModulationDestination destination, std::size_t parameter) noexcept
{
    constexpr auto destinations = runtimeDestinationCount;
    if (destination == RuntimeModulationDestination::SourceSend && parameter > 0)
        return destinations + parameter - 1;
    if (destination == RuntimeModulationDestination::Filter1Send && parameter > 0)
        return destinations + 4 + parameter - 1;
    if (destination == RuntimeModulationDestination::Filter2Send && parameter > 0)
        return destinations + 6 + parameter - 1;
    return static_cast<std::size_t> (destination);
}

float transferCurveValue (const ModulationCurve& curve, float value) noexcept
{
    return curve.pointCount == 0 ? value : evaluateModulationCurve (curve, value);
}

float interpolate (float first, float second, float fraction) noexcept
{
    return first + (second - first) * fraction;
}

float sourcePanGain (float pan) noexcept
{
    // Measured channel gains relative to center pan.
    static constexpr std::array gains {
        0.0F, 0.133357F, 0.267907F, 0.401691F, 0.532885F, 0.659799F,
        0.780880F, 0.894708F, 1.0F, 1.09561F, 1.18052F, 1.25385F,
        1.31486F, 1.36295F, 1.39763F, 1.41858F, 1.42558F
    };
    constexpr auto last = gains.size() - 1;
    const auto position = 0.5F * (pan + 1.0F) * last;
    const auto index = static_cast<std::size_t> (position);
    return inverseSqrt2 * interpolate (
        gains[index], gains[std::min (index + 1, last)], position - static_cast<float> (index));
}

float readCycle (const float* data, std::size_t length, double phase) noexcept
{
    const auto position = phase * static_cast<double> (length);
    const auto index = static_cast<std::size_t> (position);
    if (index >= length)
        return data[0];
    const auto next = index + 1 == length ? 0 : index + 1;
    return interpolate (data[index], data[next],
                        static_cast<float> (position - static_cast<double> (index)));
}

// The measured crossover pitches use cycles per output frame.
constexpr auto wavetableBandSteps = []
{
    std::array<double, 14> steps {};
    steps.back() = 0.195117;
    for (std::size_t i = steps.size() - 1; i > 0; --i)
        steps[i - 1] = steps[i] / 1.601638;
    return steps;
}();
inline constexpr double wavetableHarmonicLimit = 0.377125;

struct WavetableRead
{
    std::size_t band = 0;
    float blend = 0.0F;
};

WavetableRead selectWavetableBand (double phaseStep) noexcept
{
    const auto next = std::upper_bound (wavetableBandSteps.begin(), wavetableBandSteps.end(), phaseStep);
    const auto band = static_cast<std::size_t> (next - wavetableBandSteps.begin());
    if (next == wavetableBandSteps.end())
        return {band, 0.0F};
    const auto start = band == 0 ? 0.0 : next[-1];
    return {band, static_cast<float> ((phaseStep - start) / (*next - start))};
}

void transformCycle (std::vector<std::complex<double>>& values, bool inverse)
{
    const auto size = values.size();
    for (std::size_t i = 1, reversed = 0; i < size; ++i)
    {
        auto bit = size >> 1;
        for (; (reversed & bit) != 0; bit >>= 1)
            reversed ^= bit;
        reversed ^= bit;
        if (i < reversed)
            std::swap (values[i], values[reversed]);
    }
    for (std::size_t width = 2; width <= size; width *= 2)
    {
        const auto root = std::polar (1.0, (inverse ? 2.0 : -2.0) * pi / static_cast<double> (width));
        for (std::size_t base = 0; base < size; base += width)
        {
            std::complex<double> factor {1.0};
            for (std::size_t i = base; i < base + width / 2; ++i)
            {
                const auto even = values[i];
                const auto odd = factor * values[i + width / 2];
                values[i] = even + odd;
                values[i + width / 2] = even - odd;
                factor *= root;
            }
        }
    }
}

struct PreparedRegion
{
    const float* left;
    const float* right;
    double sampleRate;
    int rootNote;
    int lowNote;
    int highNote;
    int lowVelocity;
    int highVelocity;
    std::size_t start;
    std::size_t end;
    std::size_t loopStart;
    std::size_t loopEnd;
    double pitchSemitones;
    float leftGain;
    float rightGain;
    int seqLength;          // tropic: round robin
    int seqPosition;
    const std::int16_t* left16;     // tropic: 16-bit samples (the gains then hold the 1 / 32768); null for float ones
    const std::int16_t* right16;
};

std::optional<PreparedRegion> prepareRegion (const SampleRegion& region) noexcept
{
    const auto* audio = region.audio;
    if (audio == nullptr || ! std::isfinite (audio->sampleRate)
        || audio->sampleRate < 1.0 || audio->sampleRate > 384000.0
        || region.rootNote < 0 || region.rootNote > 127
        || region.lowNote < 0 || region.highNote > 127 || region.lowNote > region.highNote
        || region.lowVelocity < 0 || region.highVelocity > 127
        || region.lowVelocity > region.highVelocity
        || region.tune < -10'000 || region.tune > 10'000
        || region.transpose < -127 || region.transpose > 127
        || ! std::isfinite (region.volume) || region.volume < -144.0F || region.volume > 48.0F
        || ! std::isfinite (region.pan) || region.pan < -100.0F || region.pan > 100.0F)
        return std::nullopt;

    const auto frames = static_cast<std::size_t> (audio->frameCount());
    const auto end = region.endFrame != 0 ? region.endFrame : frames;
    if (region.startFrame >= end || end > frames
        || (audio->channels.size() > 1 && audio->channels[1].size() != frames)
        || (audio->channels16.size() > 1 && audio->channels16[1].size() != frames)
        || (audio->channels.empty() && audio->channels16.empty()))
        return std::nullopt;
    const bool sixteen = audio->channels.empty();   // tropic: 16-bit samples
    const auto scale = sixteen ? 1.0F / 32768.0F : 1.0F;

    const auto loopStart = region.loopEnd != 0 ? region.loopStart : audio->loopStart;
    const auto loopEnd = region.loopEnd != 0 ? region.loopEnd : audio->loopEnd;
    const bool canLoop = region.loop && loopStart >= region.startFrame
                         && loopStart < loopEnd && loopEnd <= end;
    return PreparedRegion {
        sixteen ? nullptr : audio->channels[0].data(),
        sixteen ? nullptr : audio->channels[audio->channels.size() > 1 ? 1 : 0].data(),
        audio->sampleRate,
        region.rootNote,
        region.lowNote,
        region.highNote,
        region.lowVelocity,
        region.highVelocity,
        region.startFrame,
        end,
        canLoop ? static_cast<std::size_t> (loopStart) : 0,
        canLoop ? static_cast<std::size_t> (loopEnd) : 0,
        static_cast<double> (region.transpose) + 0.01 * static_cast<double> (region.tune),
        static_cast<float> (std::pow (10.0, static_cast<double> (region.volume) / 20.0))
            * (region.pan <= 0.0F ? 1.0F : 1.0F - region.pan / 100.0F) * scale,
        static_cast<float> (std::pow (10.0, static_cast<double> (region.volume) / 20.0))
            * (region.pan >= 0.0F ? 1.0F : 1.0F + region.pan / 100.0F) * scale,
        std::max (0, region.seqLength),         // tropic: round robin
        std::max (1, region.seqPosition),
        sixteen ? audio->channels16[0].data() : nullptr,
        sixteen ? audio->channels16[audio->channels16.size() > 1 ? 1 : 0].data() : nullptr
    };
}

std::vector<PreparedRegion> prepareRegions (const SourceProcessorConfig& config)
{
    std::vector<PreparedRegion> regions;
    if (! usesSampleRegions (config.source))
        return regions;

    if (config.sampleRegions != nullptr && config.sampleRegionCount > 0)
    {
        for (std::size_t i = 0; i < config.sampleRegionCount; ++i)
        {
            auto given = config.sampleRegions[i];
            // tropic: grains read a zone's whole file at its own level, whatever start, end and volume the set marks; its
            // tuning counts (fixes.py, "grains read the whole file")
            if (config.source == SourceType::Granular)
            {
                given.startFrame = given.endFrame = 0;
                given.volume = 0.0F;
            }
            if (const auto region = prepareRegion (given))
                regions.push_back (*region);
        }
    }
    else if (const auto region = prepareRegion (SampleRegion {config.sampleAudio}))
        regions.push_back (*region);
    return regions;
}

StereoFrame readFrames (const PreparedRegion& region, double position, bool looping) noexcept
{
    const auto first = static_cast<std::size_t> (position);
    const auto second = looping && first + 1 == region.loopEnd
                            ? region.loopStart
                            : std::min (first + 1, region.end - 1);
    const auto fraction = static_cast<float> (position - static_cast<double> (first));
    if (region.left16 != nullptr)   // tropic: 16-bit samples
        return {interpolate (static_cast<float> (region.left16[first]), static_cast<float> (region.left16[second]), fraction) * region.leftGain,
                interpolate (static_cast<float> (region.right16[first]), static_cast<float> (region.right16[second]), fraction) * region.rightGain};
    return {interpolate (region.left[first], region.left[second], fraction) * region.leftGain,
            interpolate (region.right[first], region.right[second], fraction) * region.rightGain};
}

float noiseSample (std::uint32_t& state) noexcept
{
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return static_cast<float> (state >> 8) * noiseBinWidth - 1.0F;
}

std::uint32_t mixSeed (std::uint32_t seed) noexcept
{
    seed = (seed ^ (seed >> 16)) * 0x7FEB352DU;
    seed = (seed ^ (seed >> 15)) * 0x846CA68BU;
    return seed ^ (seed >> 16);
}
} // namespace

bool SourceProcessorConfig::hasUsableAsset() const noexcept
{
    if (source == SourceType::WavetableAsset)
        return wavetable != nullptr && wavetable->waveformCount() != 0;
    if (! usesSampleRegions (source))
        return true;
    if (sampleRegions != nullptr && sampleRegionCount > 0)
        return std::any_of (sampleRegions, sampleRegions + sampleRegionCount,
            [] (const SampleRegion& region) { return prepareRegion (region).has_value(); });
    return prepareRegion (SampleRegion {sampleAudio}).has_value();
}

class SourceProcessor::Impl
{
public:
    struct Grain
    {
        double age = 0.0;
        double span = 0.0;
        double start = 0.0;
        double pitch = 0.0;
        double launchStep = 0.0;
        // tropic: Studio's grains are not panned; where randomness drew the right ear's grain elsewhere, its own start
        // and pitch
        double startRight = 0.0;
        double pitchRight = 0.0;
        const PreparedRegion* sample = nullptr;
        // tropic: the grain's window, fixed at its launch (fixes.py, "grains: Studio's window")
        double length = 0.0, rise = 0.0, bend = 1.0, norm = 1.0;
        float level = 1.0F;   // tropic: (fixes.py, "a grain keeps its loudness")
        double travel = 0.0;   // tropic: the steps taken so far, where the pitch keeps moving (fixes.py, "grains add up their steps")
        // tropic: its step now, the one it glides to, and how (fixes.py, "a grain glides to its pitch")
        double step = 0.0, stepTo = 0.0, stepBy = 0.0;
        int stepsLeft = 0;
        double chance = 0.0, chanceRight = 0.0;   // tropic: what chance adds to each ear's (fixes.py, "a grain's own pitch stays as much")
    };

    struct NoiseChannel
    {
        std::array<float, pinkPoles.size()> pinkState {};
        float previousWhite = 0.0F;
        float bass = 0.0F;
    };

    struct WavetableOscillator
    {
        double pitchRatio = 1.0;
        float left = 1.0F;
        float right = 1.0F;
    };

    enum class EnvelopeStage
    {
        Attack,
        Decay,
        Sustain,
        Pluck,
        Release
    };

    struct Voice
    {
        bool active = false;
        EnvelopeStage envelopeStage = EnvelopeStage::Sustain;
        EnvelopeRepeat envelopeRepeat = EnvelopeRepeat::AdsR;
        bool gate = false;
        int note = 0;
        int channel = 1;
        float velocity = 0.0F;
        float velocityGain = 0.0F;
        float strikeInput = 0.0F;
        float strikeValue = 0.0F;
        VoiceEnvelope envelope2;
        float sourceOffset = 0.0F;
        float coarseValue = 0.0F;
        float fineValue = 0.0F;
        float pan = 0.0F;
        float wavetablePulseWidth = 0.25F;
        float wavetableDetune = 0.0F;
        float noiseWidth = 0.0F;
        float noiseDensity = 1.0F;
        float granularRate = 0.0F;
        float granularSize = 0.0F;
        float granularPosition = 0.0F;
        float granularPitchRandom = 0.0F;
        float granularScanRate = 0.5F;
        float granularShape = 0.0F;
        float granularStartRandom = 0.0F;
        float granularStereoWidth = 0.0F;
        float granularSamplerIndex = 0.0F;
        float granularDirection = 1.0F;
        float ampEnvelopeOffset = 0.0F;
        float ampLiftOffset = 0.0F;   // tropic: how much of it is Lift's (fixes.py, "Equator 1's lift")
        double ampAttackSeconds = 0.0;
        double ampReleaseSeconds = 0.0;
        double ampDecaySeconds = 0.0;
        double ampPluckWidthSeconds = 0.0;
        float ampPluckLevel = 1.0F;
        bool ampDecayInitialized = false;
        float normalizedLevelOffset = 0.0F;
        float sourceFilterOffset = 0.0F;
        float sourceFilterResonance = 0.0F;
        float sourceFilterDrive = 0.0F;
        float sourceFilterCombDelay = 0.0F;
        float sourceFilterCombMix = 0.0F;
        float sourceFilterCombFeedback = 0.0F;
        float sourceFilterWaveshaperBias = 0.0F;
        float sourceFilterWaveshaperLevel = 0.0F;
        float sourceFilterToneHpf = 0.0F;
        float sourceFilterToneLpf = 0.0F;
        float sampleStartOffset = 0.0F;
        bool sampleStartApplied = false;
        std::array<std::array<float, 10>, 2> filterOffsets {};
        std::array<float, 3> outputValues {};
        // tropic: key tracking's Scale and limits on an output, worked out for this key, shape the amp envelope's route
        // to that output (fixes.py, "key tracking's four kinds, on the outputs")
        std::array<bool, 3> outputKeyShaped {};
        std::array<float, 3> outputKeyScale {1.0F, 1.0F, 1.0F}, outputKeyMin {-1.0e30F, -1.0e30F, -1.0e30F},
                             outputKeyMax {1.0e30F, 1.0e30F, 1.0e30F};
        float keyShaped (const std::size_t bus, const float route) const noexcept
        {
            return outputKeyShaped[bus]
                ? std::min (std::max (route * outputKeyScale[bus], outputKeyMin[bus]),
                            std::max (outputKeyMax[bus], outputKeyMin[bus]))
                : route;
        }
        std::array<float, 5> sourceSendValues {};
        std::array<std::array<float, 3>, 2> filterSendValues {};
        std::array<float, 2> fmAmounts {};
        // tropic (control): the voice's modulation is worked out every controlInterval samples, as Studio's is, and
        // its results move in straight lines from the last working-out to this one in between
        struct ControlLine { std::uint16_t at; float from, delta; };   // a value that moves: where it is, its line
        std::array<float, 67> controlTo {};
        std::array<ControlLine, 68> controlLines {};
        std::size_t controlLineCount = 0;
        double controlPhaseFrom = 0.0, controlPhaseTo = 0.0, controlSampleFrom = 0.0, controlSampleTo = 0.0, controlSampleKey = 0.0;
        bool controlStarted = false;
        bool cutoffsRead = false;   // tropic: (fixes.py, "a cutoff goes in straight lines of Hz")
        std::size_t samplesSinceNote = 0;
        float legacyFrom = 0.0F, legacyTo = 0.0F;   // tropic: as below
        int legacyStep = -1;
        bool legacyFirst = false;   // tropic: the first note of this voice (fixes.py, "Equator 1's note starts")
        double legacyTail = 0.0;   // tropic: samples another envelope on its level still sounds after the key
        double legacySeconds = 0.0;   // tropic: how long an Equator 1 note has sounded (fixes.py, "Equator 1's note starts")
        double portamento = 0.0, portamentoStep = 0.0;   // tropic: semitones still to glide, and by how many a sample (fixes.py, "mono and the voice cap")
        bool local = false;
        int slideOrigin = detail::defaultMpeSlide;
        bool slideOriginPending = false;
        MpeVoiceValues mpe;
        std::array<TouchGlide, 2> touch {};   // tropic: glide and slide on their way (fixes.py, "touch glide")
        int unison = 0;
        float detune = 0.0F, spread = 0.0F, symmetry = 0.0F;
        std::array<WavetableOscillator, maxUnison> oscillators {};
        std::array<double, maxUnison> phases {};
        std::array<WavetableRead, maxUnison> wavetableReads {};
        std::array<float, maxUnison> wavetableDc {};
        double phaseStep = 0.0;
        double pitchKey = 0.0;
        double pitchBend = 0.0;
        int pitchNote = 0;
        bool pitchValid = false;
        // tropic (speed): the bend worked out from the glide curves, kept until the voice's glide or the setup changes
        float glideMemoInput = 0.0F;
        double glideMemoBend = 0.0;
        std::uint64_t glideMemoEpoch = 0;
        float outputMemoLevel = 0.0F;
        std::array<float, 3> outputMemo {};
        std::uint64_t outputMemoEpoch = 0;
        float gainsPan = 2.0F, panLeft = 0.0F, panRight = 0.0F;   // tropic (speed): of `gainsPan` (panGains)
        float gainLevel = -1.0F, levelGain = 0.0F;                // tropic (speed): of `gainLevel` (levelGain)
        int tuningCents = 0;
        double envelope = 0.0;
        bool routedEnvelope = false;
        double envelopeStepPosition = 0.0;
        // tropic: the line an Equator 2 volume envelope is on, how far along its first rise the outputs are, and the steps
        // taken, up to 3 (fixes.py, "the volume envelope goes in steps")
        double envelopeFrom = 0.0, envelopeTo = 0.0, envelopeOut = 0.0;
        float envelopeRise = 1.0F;
        int envelopeSteps = 0;
        double attackStartEnvelope = 0.0;
        double attackSamples = 0.0;
        double attackPosition = 0.0;
        double decaySamples = 0.0;
        double decayPosition = 0.0;
        double sustainLevel = 1.0, sustainWire = 0.0;   // tropic: and what is wired to it
        double releaseSamples = 0.0;
        double releasePosition = 0.0;
        double releaseStartEnvelope = 0.0;
        double pluckSamples = 0.0;
        double pluckPosition = 0.0;
        double pluckStartEnvelope = 0.0;
        std::uint32_t noiseState = 1;
        // tropic: a note's grains take their chances from two lists that begin again with every note, JUCE's from seed 1 and
        // from seed 0 (fixes.py, "grains: Studio's own chances")
        std::uint64_t grainChances = 1, grainWays = 0;
        // tropic: what a grain starts with, held for steps of a hundred samples, and how old the note is in samples
        // (fixes.py, "grains: settings in steps")
        struct GrainSettings { float size = 0.0F, position = 0.0F, pitchRandom = 0.0F, startRandom = 0.0F, direction = 1.0F, samplerIndex = 0.0F, rate = 0.0F; };
        GrainSettings grainSettings;
        std::size_t grainAge = 0;
        NoiseChannel leftNoise;
        NoiseChannel rightNoise;
        float sharedBass = 0.0F;
        std::uint64_t serial = 0;
        bool inPreset = false, routedAttack = false, sampleEnded = false;
        const PreparedRegion* sample = nullptr;
        double samplePosition = 0.0;
        double sampleStep = 0.0;
        double grainStep = 0.0;   // tropic: as its grains read it, with their other settings (fixes.py, "a grain glides to its pitch")
        bool looping = false;
        double grainClock = 0.0;
        double grainScanOffset = 0.0;
        bool grainScansBack = false;   // tropic: (fixes.py, "grains: a random start goes with Scan")
        double lfoPhase = 0.0;
        float slideValue = 0.0F;
        bool firstGrain = true;
        std::array<Grain, grainsPerVoice> grains {};
        std::size_t crackleFrames = 0;
        std::array<detail::Biquad::History, 4> wavetableShape {};
        std::array<detail::Biquad::History, 6> granularLow {};
    };

    using VoiceFilters = std::array<std::optional<FilterProcessor>, voiceCount>;

    Impl() : routeCache (std::make_unique<RouteCache>())
    {
        channelSlide.fill (detail::defaultMpeSlide);
        channelGlide = {};
        channelPress = {};
        for (std::size_t index = 0; index < wavetableSize; ++index)
        {
            const auto phase =
                static_cast<double> (index)
                / static_cast<double> (wavetableSize);
            sineTable[index] =
                static_cast<float> (std::sin (2.0 * pi * phase));
            sawTable[index] =
                static_cast<float> (2.0 * phase - 1.0);
        }
        for (std::size_t note = 0; note < noteFrequencies.size(); ++note)
            noteFrequencies[note] = 440.0 * std::pow (
                2.0, (static_cast<double> (note) - 69.0) / 12.0);
        prepareGranularLowFilters();
        prepareWavetableShapeFilters();
        updatePreparedState();
    }

    void prepare (const double requestedSampleRate)
    {
        const double nextRate = std::isfinite (requestedSampleRate) && requestedSampleRate >= 1.0
            ? requestedSampleRate : defaultSampleRate;
        const bool rateChanged = nextRate != sampleRate;
        if (rateChanged)
            for (auto& voice : voices)
                voice.pitchValid = false;
        if (rateChanged)
            filters = prepareFilters (config.filter, nextRate);
        if (config.source == SourceType::Granular && nextRate != sampleRate)
        {
            const double scale = nextRate / sampleRate;
            for (auto& voice : voices)
            {
                voice.grainClock *= scale;
                for (auto& grain : voice.grains)
                    if (grain.age < grain.span)
                    {
                        grain.age *= scale;
                        grain.span *= scale;
                        grain.length *= scale;   // tropic: fixes.py, "grains: Studio's window"
                        grain.rise *= scale;
                        grain.launchStep /= scale;
                    }
            }
        }
        const auto nextEnvelopeStep = std::max (1.0, std::round (routedReleaseStepSeconds * nextRate));
        for (auto& voice : voices)
        {
            if (voice.attackPosition < 0.0)
                voice.attackPosition *= nextRate / sampleRate;
            if (voice.releasePosition < 0.0)
                voice.releasePosition *= nextRate / sampleRate;
            voice.envelopeStepPosition = std::floor (
                voice.envelopeStepPosition * nextEnvelopeStep / routedEnvelopeStep);
        }
        routedEnvelopeStep = nextEnvelopeStep;
        sampleRate = nextRate;
        controlInterval = static_cast<std::size_t> (std::max (1.0, std::round (nextRate * 20.0 / 44100.0)));
        controlScale = 1.0F / static_cast<float> (controlInterval);
        phaseFrame = ~std::uint64_t {0};
        prepareGranularLowFilters();
        prepareWavetableShapeFilters();
        updatePreparedState (true);
    }

    void configure (const SourceProcessorConfig& requested)
    {
        auto newRegions = prepareRegions (requested);
        // tropic: a set with every sample on a key of its own is a collection, not an instrument: picked by number, each plays
        // as it was recorded on middle C, and the key moves it from there (fixes.py, "grains: a collection by number")
        if (requested.source == SourceType::Granular && requested.grainUseIndex && newRegions.size() > 1
            && std::all_of (newRegions.begin(), newRegions.end(), [] (const PreparedRegion& region)
                            { return region.lowNote == region.rootNote && region.highNote == region.rootNote; }))
            for (auto& region : newRegions)
                region.rootNote = middleC;
        auto newFilters = prepareFilters (requested.filter, sampleRate);
        std::vector<RuntimeModulationRoute> newRoutes;
        std::array<bool, runtimeDestinationCount> newAmpRoutes {};
        std::array<bool, runtimeDestinationCount> newDynamicRoutes {};
        std::array<bool, runtimeDestinationCount> newSampleEnvelopeRoutes {};
        for (std::size_t i = 0; i < requested.noteModulationRouteCount
             && requested.noteModulationRoutes != nullptr; ++i)
        {
            const auto& route = requested.noteModulationRoutes[i];
            if (sourceSpecific (route.destination) && route.target != requested.noteModulationTarget)
                continue;
            newRoutes.push_back (route);
            if (route.source == RuntimeModulationSource::AmpEnvelope)
                newAmpRoutes[static_cast<std::size_t> (route.destination)] = true;
            if (route.source == RuntimeModulationSource::Envelope && route.sourceTarget == 0)
                newSampleEnvelopeRoutes[static_cast<std::size_t> (route.destination)] = true;
            if (route.source == RuntimeModulationSource::AmpEnvelope
                || route.source == RuntimeModulationSource::Glide   // tropic: a touch on its way moves its wires on the grid
                || route.source == RuntimeModulationSource::Slide
                || route.source == RuntimeModulationSource::Press
                || route.source == RuntimeModulationSource::Lfo1
                || route.source == RuntimeModulationSource::Lfo
                || route.source == RuntimeModulationSource::Envelope
                || route.source == RuntimeModulationSource::Math
                || route.source == RuntimeModulationSource::MultiMod)
                newDynamicRoutes[static_cast<std::size_t> (route.destination)] = true;
        }
        if (usesSampleRegions (config.source) || usesSampleRegions (requested.source))
            reset();
        regions = std::move (newRegions);
        seqTurns.assign (regions.size(), 0U);    // tropic: round robin
        filters = std::move (newFilters);
        config = requested;
        {
            // one count for every engine: a voice that a new preset takes over keeps nothing of the old one
            static std::atomic<std::uint64_t> setups {0};
            configEpoch = ++setups + 1;
        }
        for (auto& voice : voices)
            voice.pitchValid = false;
        noteRoutes = std::move (newRoutes);
        ampRoutes = newAmpRoutes;
        dynamicRoutes = newDynamicRoutes;
        sampleEnvelopeRoutes = newSampleEnvelopeRoutes;
        invalidateRoutes();
        clearRouteCache();
        config.noteModulationRoutes = noteRoutes.data();
        config.noteModulationRouteCount = noteRoutes.size();
        routeGroups.build (config.noteModulationRoutes, config.noteModulationRouteCount);
        routedTargets = {};
        for (const auto& route : noteRoutes)
        {
            const auto index = routeCacheIndex (route.destination, route.parameter);
            if (index < routedTargets.size())
                routedTargets[index] |= 1U << std::min<std::size_t> (route.target, 31);
        }
        config.sampleRegions = nullptr;
        config.sampleRegionCount = 0;
        config.sampleAudio = nullptr;
        config.level = bounded (config.level, 0.0F, 1.0F);
        config.pan = bounded (config.pan, -1.0F, 1.0F);
        config.envelopeLevel = bounded (config.envelopeLevel, 0.0F, 1.0F, 1.0F);
        config.attackSeconds = bounded (config.attackSeconds, 0.0F, 60.0F);
        config.decaySeconds = bounded (config.decaySeconds, 0.0F, 60.0F);
        config.sustainLevel = bounded (config.sustainLevel, 0.0F, 1.0F, 1.0F);
        config.releaseSeconds = bounded (config.releaseSeconds, 0.0F, 60.0F);
        config.pluckLevel = bounded (config.pluckLevel, 0.0F, 1.0F, 1.0F);
        config.pluckWidthSeconds = bounded (config.pluckWidthSeconds, 0.0F, 60.0F);
        config.normalizedAttack = bounded (config.normalizedAttack, 0.0F, 1.0F);
        config.normalizedDecay = bounded (config.normalizedDecay, 0.0F, 1.0F);
        config.normalizedRelease = bounded (config.normalizedRelease, 0.0F, 1.0F);
        config.normalizedPluckWidth = bounded (config.normalizedPluckWidth, 0.0F, 1.0F, 0.1F);
        config.pitchSemitones = bounded (config.pitchSemitones, -97.0F, 97.0F);
        config.coarseValue = bounded (config.coarseValue, -1.0F, 1.0F);
        config.wavetablePosition = bounded (config.wavetablePosition, 0.0F, 1.0F);
        config.wavetablePulseWidth = bounded (
            config.wavetablePulseWidth, 0.0F, 1.0F, 0.25F);
        config.wavetableSymmetry = bounded (config.wavetableSymmetry, -1.0F, 1.0F);
        config.wavetableUnison = std::clamp (config.wavetableUnison, 1, maxUnison);
        config.wavetableDetune = bounded (config.wavetableDetune, 0.0F, 1.0F);
        config.wavetableStereoSpread = bounded (config.wavetableStereoSpread, 0.0F, 1.0F);
        config.sampleStartOffset = bounded (config.sampleStartOffset, 0.0F, 1.0F);
        config.grainSamplerIndex = bounded (config.grainSamplerIndex, 0.0F, 1.0F, 0.5F);
        config.grainPosition = bounded (config.grainPosition, 0.0F, 1.0F);
        config.grainScanRate = bounded (config.grainScanRate, 0.0F, 1.0F, 0.5F);
        config.grainRateHz = bounded (config.grainRateHz, 0.0F, 200.0F);
        config.grainSizeSeconds = bounded (config.grainSizeSeconds, 0.001F, 16.0F, 0.08F);
        config.grainTilt = bounded (config.grainTilt, 0.0F, 1.0F, 0.5F);
        config.grainShape = bounded (config.grainShape, 0.0F, 1.0F);
        config.grainRandomDepth = bounded (config.grainRandomDepth, 0.0F, 1.0F);
        config.grainStartRandomDepth = bounded (config.grainStartRandomDepth, 0.0F, 1.0F);
        config.granularSamplerIndex = bounded (
            config.granularSamplerIndex, 0.0F, 1.0F);
        config.grainWidth = bounded (config.grainWidth, 0.0F, 1.0F);
        config.grainReverseChance = bounded (config.grainReverseChance, 0.0F, 1.0F, 0.5F);
        config.noiseWidth = bounded (config.noiseWidth, 0.0F, 1.0F);
        config.noiseDensity = bounded (config.noiseDensity, 0.0F, 1.0F, 1.0F);
        config.mpePitchBendRange = bounded (config.mpePitchBendRange, 0.0F, 48.0F);
        if (! std::isfinite (config.mpe.glidePitchWeight))
            config.mpe.glidePitchWeight = 0.0F;
        if (! std::isfinite (config.mpe.strikeAmpEnvelopeWeight))
            config.mpe.strikeAmpEnvelopeWeight = 0.0F;
        prepareWavetable (config.source == SourceType::WavetableAsset ? config.wavetable : nullptr);
        updatePreparedState (true);
    }

    void reset() noexcept
    {
        voices = {};
        legacyPlayed = {};
        invalidateRoutes();
        clearRouteCache();
        channelSlide.fill (detail::defaultMpeSlide);
        channelGlide = {};
        channelPress = {};
        nextVoiceSerial = 0;
    }

    void processBlock (
        float* left,
        float* right,
        const std::size_t sampleCount,
        const MidiEvent* events,
        const std::size_t eventCount) noexcept
    {
        if (left == nullptr || right == nullptr)
            return;

        std::size_t eventIndex = 0;
        for (std::size_t sample = 0;
             sample < sampleCount;
             ++sample)
        {
            while (events != nullptr
                   && eventIndex < eventCount
                   && events[eventIndex].sampleOffset <= sample)
            {
                processEvent (events[eventIndex]);
                ++eventIndex;
            }
            for (auto& voice : voices)
            {
                voice.slideOriginPending = false;
                if (voice.touch[0].next (voice.mpe.glide))   // tropic: the touches glide (fixes.py, "touch glide")
                    updateVoicePitch (voice);
                if (voice.touch[1].next (voice.mpe.slide))
                    voice.slideValue = transferCurveValue (config.mpe.curves.slide[0], voice.mpe.slide);
            }

            double leftOutput = 0.0;
            double rightOutput = 0.0;
            for (auto& voice : voices)
            {
                if (! voice.active)
                    continue;

                voice.noiseWidth = config.noiseWidth;
                voice.noiseDensity = config.noiseDensity;
                const double envelope = advanceEnvelope (voice);
                const double voiceLevel = ampEnvelopeLevel (voice);
                const auto frame = renderFilteredVoice (voice, envelope > 0.0, static_cast<float> (envelope * voiceLevel));
                const auto velocity = config.mpe.strikeAmpEnvelopeRouted
                    ? 1.0F : voice.velocityGain;
                leftOutput += frame.left * velocity * envelope * voiceLevel;
                rightOutput += frame.right * velocity * envelope * voiceLevel;
            }

            left[sample] = static_cast<float> (leftOutput);
            right[sample] = static_cast<float> (rightOutput);
        }
    }

    void beginPresetBlock (const std::array<float, 5>& performance, const double tempoBpm) noexcept
    {
        for (std::size_t i = 0; i < performanceValues.size(); ++i)
        {
            const auto value = std::isfinite (performance[i])
                ? std::clamp (performance[i], 0.0F, 1.0F) : 0.0F;
            if (performanceValues[i] != value)
            {
                performanceValues[i] = value;
                invalidateRoutes();
            }
        }
        currentTempoBpm = std::isfinite (tempoBpm) && tempoBpm > 0.0
            ? tempoBpm : 120.0;
        if (config.grainBpmSync)
        {
            const auto rate =
                granularRateHz (config.performance.normalizedRate, currentTempoBpm, true);
            updateGrains (static_cast<float> (rate),
                         static_cast<float> (grainSpanSeconds (
                             config.performance.normalizedSize, rate)));
        }
        const auto previousAttack = config.attackSeconds;
        const auto previousDecay = config.decaySeconds;
        if (config.envelopeSync)
        {
            config.attackSeconds = static_cast<float> (
                syncedEnvelopeSeconds (config.normalizedAttack, tempoBpm));
            config.decaySeconds = static_cast<float> (
                syncedEnvelopeSeconds (config.normalizedDecay, tempoBpm));
        }
        const bool timingChanged = previousAttack != config.attackSeconds
            || previousDecay != config.decaySeconds;
        for (auto& voice : voices)
            if (voice.active)
            {
                if (timingChanged)
                {
                    if (! config.ampAttackRouted)
                        voice.ampAttackSeconds = config.attackSeconds;
                    if (! config.ampReleaseRouted)
                        voice.ampReleaseSeconds = config.releaseSeconds;
                    if (! config.ampDecayRouted)
                        voice.ampDecaySeconds = config.decaySeconds;
                    updateVoiceTiming (voice);
                }
                else
                    updateVoicePitch (voice);
            }
    }

    void processPresetEvent (
        const MidiEvent& event, const bool hasRoutes, const bool routedAttack) noexcept
    {
        processEvent (event, true, hasRoutes, routedAttack);
    }

    void legatoMove (const std::size_t index, const std::uint64_t serial, const std::uint64_t newSerial, const int channel,
                     const int note, const bool local, const int tuningCents, const double seconds) noexcept   // tropic: (fixes.py, "mono and the voice cap")
    {
        if (index >= voices.size() || ! voices[index].active || voices[index].serial != serial)
            return;
        auto& voice = voices[index];
        const auto from = static_cast<double> (voice.note) + voice.portamento;
        voice.serial = newSerial;
        nextVoiceSerial = std::max (nextVoiceSerial, newSerial);
        voice.note = note;
        voice.channel = channel;
        voice.local = local;
        voice.tuningCents = tuningCents;
        voice.portamento = seconds > 0.0 ? from - static_cast<double> (note) : 0.0;
        voice.portamentoStep = seconds > 0.0 ? std::abs (voice.portamento) / (seconds * sampleRate) : 0.0;
        voice.touch[0].start (voice.mpe.glide, channelGlide[static_cast<std::size_t> (channel - 1)], sampleRate, config.legacyLevel);
        voice.pitchValid = false;
        updateVoicePitch (voice);
        invalidateRoutes();   // what follows the key reads the new one
    }

    [[nodiscard]] float presetAmpEnvelope (const std::size_t index) const noexcept
    {
        if (index >= voices.size())
            return 0.0F;
        const auto& voice = voices[index];
        return voice.active ? static_cast<float> (shownEnvelope (voice) * ampEnvelopeLevel (voice)) : 0.0F;
    }

    [[nodiscard]] std::optional<float> presetFilterCutoff (
        const std::size_t voice) const noexcept
    {
        if (!filters || voice >= filters->size())
            return std::nullopt;
        const auto& filter = (*filters)[voice];
        return filter ? filter->cutoffPosition() : std::nullopt;
    }

    [[nodiscard]] std::optional<float> presetFilterResonance (
        const std::size_t voice) const noexcept
    {
        if (!filters || voice >= filters->size())
            return std::nullopt;
        const auto& filter = (*filters)[voice];
        return filter ? filter->resonancePosition() : std::nullopt;
    }

    [[nodiscard]] std::optional<float> presetFilterDrive (
        const std::size_t voice) const noexcept
    {
        if (!filters || voice >= filters->size())
            return std::nullopt;
        const auto& filter = (*filters)[voice];
        return filter ? filter->drivePosition() : std::nullopt;
    }

    [[nodiscard]] std::optional<float> presetLevelPosition (
        const std::size_t index) const noexcept
    {
        if (index >= voices.size() || ! voices[index].active)
            return std::nullopt;
        const auto& voice = voices[index];
        return std::clamp (
            normalizedLevel + voice.normalizedLevelOffset, 0.0F, 1.0F);
    }

    [[nodiscard]] std::optional<float> presetPanPosition (
        const std::size_t index) const noexcept
    {
        if (index >= voices.size() || ! voices[index].active)
            return std::nullopt;
        return (std::clamp (voices[index].pan, -1.0F, 1.0F) + 1.0F) * 0.5F;
    }

    [[nodiscard]] std::optional<float> presetWavetablePosition (
        const std::size_t index) const noexcept
    {
        if (config.source != SourceType::WavetableAsset
            || index >= voices.size() || ! voices[index].active)
            return std::nullopt;
        return std::clamp (
            config.wavetablePosition + voices[index].sourceOffset,
            0.0F, 1.0F);
    }

    [[nodiscard]] std::optional<float> presetWavetableSymmetry (
        const std::size_t index) const noexcept
    {
        if (config.source != SourceType::WavetableAsset
            || index >= voices.size() || ! voices[index].active)
            return std::nullopt;
        return (std::clamp (voices[index].symmetry, -1.0F, 1.0F) + 1.0F) * 0.5F;
    }

    [[nodiscard]] std::uint32_t activeVoices() const noexcept   // tropic (speed): a bit for every slot that sounds
    {
        std::uint32_t sounding = 0;
        for (std::size_t i = 0; i < voices.size(); ++i)
            sounding |= (voices[i].active ? 1U : 0U) << i;
        return sounding;
    }

    bool playsGrains() const noexcept { return config.source == SourceType::Granular; }
    std::uint32_t grainsDue() const noexcept
    {
        std::uint32_t due = 0;
        if (config.source == SourceType::Granular)
            for (std::size_t i = 0; i < voices.size(); ++i)
                if (voices[i].active && voices[i].grainAge % (5 * controlInterval) == 0)
                    due |= 1U << i;
        return due;
    }

    std::array<bool, mpeVoiceCount> wroteFrame {};   // tropic (speed): the slots of the caller's frames that are not clear

    void renderPresetFrame (
        const SourceOutputModulation& modulation, bool hasRoutes,
        const std::array<VoiceModulationFrame, mpeVoiceCount>& noteValues,
        const std::array<
            const std::array<SourceVoiceFrame, mpeVoiceCount>*, 2>& fmSources,
        const std::uint32_t leads,
        std::array<SourceVoiceFrame, mpeVoiceCount>& output) noexcept
    {
        const std::size_t gridPhase = config.globalRouteCache != nullptr
            ? static_cast<std::size_t> ((config.globalRouteCache->generation - 1) % controlInterval) : 0;
        for (std::size_t i = 0; i < voices.size(); ++i)
        {
            auto& voice = voices[i];
            voice.slideOriginPending = false;
            if (! voice.active)
            {
                if (wroteFrame[i])   // tropic (speed): it sounded a sample ago
                    output[i] = {};
                wroteFrame[i] = false;
                continue;
            }
            wroteFrame[i] = true;   // tropic (speed): every value of the slot that is read is set below
            voice.touch[0].next (voice.mpe.glide);   // tropic: the touches glide (fixes.py, "touch glide")
            if (voice.portamento != 0.0)   // tropic: a legato key's glide (fixes.py, "mono and the voice cap")
                voice.portamento = voice.portamento > 0.0 ? std::max (0.0, voice.portamento - voice.portamentoStep)
                                                          : std::min (0.0, voice.portamento + voice.portamentoStep);
            if (voice.touch[1].next (voice.mpe.slide))
                voice.slideValue = transferCurveValue (config.mpe.curves.slide[0], voice.mpe.slide);
            routeVoice = &voice;
            // tropic (control): on Studio's grid (every controlInterval samples of the run) or at a note's first
            // sample the modulation is worked out afresh; in between its results follow a straight line
            const std::size_t controlPhase = gridPhase;
            const bool controlTick = controlPhase == 0 || ! voice.controlStarted;
            if (controlTick)
            {
                if (voice.controlStarted)
                {
                    std::size_t k = 0;
                    controlFields (voice, [&] (float& x) { x = voice.controlTo[k++]; });
                    voice.phaseStep = voice.controlPhaseTo;
                    voice.sampleStep = voice.controlSampleTo;
                }
                // a bend between two points of the grid set the pitch outside the line: work it out afresh here
                voice.pitchValid = false;
                controlFresh = true;
                updateNoteModulation (voice, noteValues[i], modulation);
            }
            float envelope2 = 0.0F;
            if (modulation.usesEnvelope2)
            {
                const auto level = std::clamp (modulation.envelope2.level
                    + modulation.strikeEnvelope2.offset (voice.strikeValue), 0.0F, 1.0F);
                envelope2 = level * voice.envelope2.next (modulation.envelope2, sampleRate,
                    ! voice.gate);
            }
            const auto continuousSourceOffset =
                config.sourceControl.offset (voice.strikeValue, envelope2);
            if (! controlTick)
            {
                const auto along = static_cast<float> (controlPhase) * controlScale;
                auto* base = reinterpret_cast<unsigned char*> (&voice);
                for (std::size_t k = 0; k < voice.controlLineCount; ++k)
                {
                    const auto& line = voice.controlLines[k];
                    float value = line.from + line.delta * along;
                    std::memcpy (base + line.at, &value, sizeof (float));
                }
                const auto alongExact = static_cast<double> (controlPhase) / static_cast<double> (controlInterval);
                voice.phaseStep = voice.controlPhaseFrom + (voice.controlPhaseTo - voice.controlPhaseFrom) * alongExact;
                voice.sampleStep = voice.controlSampleFrom + (voice.controlSampleTo - voice.controlSampleFrom) * alongExact;
            }
            voice.sourceOffset += continuousSourceOffset;
            const auto envelope = advanceEnvelope (voice);
            const auto level = static_cast<float> (envelope * ampEnvelopeLevel (voice));
            const auto& values = noteValues[i];
            if (controlTick)
            {
            const auto ampRouted = [&] (
                RuntimeModulationDestination destination, std::size_t target,
                std::size_t parameter, float base, float current)
            {
                return ampRoutes[static_cast<std::size_t> (destination)]
                    ? routedValue (destination, target, parameter, values, base, 0.0F, level)
                    : current;
            };
            if (config.legacyLevel || ampRoutes[static_cast<std::size_t> (RuntimeModulationDestination::SourceLevel)])
                voice.normalizedLevelOffset = legacyOnset (voice, std::clamp (
                    routedValue (RuntimeModulationDestination::SourceLevel, 0, 0, values,
                                 config.performance.normalizedLevel, 0.0F, level),
                    0.0F, 1.0F)) - config.performance.normalizedLevel;
            voice.sourceFilterOffset = ampRouted (
                RuntimeModulationDestination::SourceFilterCutoff, 0, 0,
                0.0F, voice.sourceFilterOffset);
            voice.sourceFilterResonance = ampRouted (
                RuntimeModulationDestination::SourceFilterResonance, 0, 0,
                0.0F, voice.sourceFilterResonance);
            voice.sourceFilterDrive = ampRouted (
                RuntimeModulationDestination::SourceFilterDrive, 0, 0,
                0.0F, voice.sourceFilterDrive);
            voice.sourceFilterCombDelay = ampRouted (
                RuntimeModulationDestination::SourceFilterCombDelay, 0, 0,
                0.0F, voice.sourceFilterCombDelay);
            voice.sourceFilterCombMix = ampRouted (
                RuntimeModulationDestination::SourceFilterCombMix, 0, 0,
                0.0F, voice.sourceFilterCombMix);
            voice.sourceFilterCombFeedback = ampRouted (
                RuntimeModulationDestination::SourceFilterCombFeedback, 0, 0,
                0.0F, voice.sourceFilterCombFeedback);
            voice.sourceFilterWaveshaperBias = ampRouted (
                RuntimeModulationDestination::SourceFilterWaveshaperBias, 0, 0,
                0.0F, voice.sourceFilterWaveshaperBias);
            voice.sourceFilterWaveshaperLevel = ampRouted (
                RuntimeModulationDestination::SourceFilterWaveshaperLevel, 0, 0,
                0.0F, voice.sourceFilterWaveshaperLevel);
            voice.sourceFilterToneHpf = ampRouted (
                RuntimeModulationDestination::SourceFilterToneHpf, 0, 0,
                0.0F, voice.sourceFilterToneHpf);
            voice.sourceFilterToneLpf = ampRouted (
                RuntimeModulationDestination::SourceFilterToneLpf, 0, 0,
                0.0F, voice.sourceFilterToneLpf);
            for (std::size_t filter = 0; filter < voice.filterOffsets.size(); ++filter)
                for (std::size_t control = 1; control < voice.filterOffsets[filter].size(); ++control)
                    voice.filterOffsets[filter][control] = ampRouted (
                        sharedFilterDestination (filter, control), filter, 0,
                        0.0F, voice.filterOffsets[filter][control]);
            voice.coarseValue = std::clamp (
                ampRouted (RuntimeModulationDestination::SourceCoarse,
                             0, 0, config.coarseValue, voice.coarseValue),
                -coarseLimit(), coarseLimit());
            voice.fineValue = std::clamp (
                ampRouted (RuntimeModulationDestination::SourceFine,
                             0, 0, config.fineValue, voice.fineValue),
                -fineLimit(), fineLimit());
            voice.pan = std::clamp (
                ampRouted (RuntimeModulationDestination::SourcePan,
                             0, 0, config.pan, voice.pan),
                -1.0F, 1.0F);
            if (config.source == SourceType::WavetableAsset)
            {
                if (movingUnison && (ampRoutes[static_cast<std::size_t> (RuntimeModulationDestination::WavetableSymmetry)]
                    || ampRoutes[static_cast<std::size_t> (RuntimeModulationDestination::WavetableUnison)]
                    || ampRoutes[static_cast<std::size_t> (RuntimeModulationDestination::WavetableDetune)]
                    || ampRoutes[static_cast<std::size_t> (RuntimeModulationDestination::WavetableStereoSpread)]))
                    updateWavetableModulation (voice, values, level);
                voice.fmAmounts = {{
                    std::clamp (
                        routedValue (RuntimeModulationDestination::SourceFmAmount1,
                                     0, 0, values, config.fmAmounts[0],
                                     0.0F, level),
                        0.0F, 1.0F),
                    std::clamp (
                        routedValue (RuntimeModulationDestination::SourceFmAmount2,
                                     0, 0, values, config.fmAmounts[1],
                                     0.0F, level),
                        0.0F, 1.0F)}};
                voice.wavetableDetune = std::clamp (
                    ampRouted (RuntimeModulationDestination::WavetableDetune,
                                 0, 0, config.wavetableDetune, voice.wavetableDetune),
                    0.0F, 1.0F);
                voice.wavetablePulseWidth = std::clamp (
                    ampRouted (RuntimeModulationDestination::WavetablePulseWidth,
                                 0, 0, config.wavetablePulseWidth, voice.wavetablePulseWidth),
                    0.0F, 1.0F);
                if (ampRoutes[static_cast<std::size_t> (RuntimeModulationDestination::WavetablePosition)])
                    voice.sourceOffset =
                        routedValue (RuntimeModulationDestination::WavetablePosition,
                                     0, 0, values, config.wavetablePosition, 0.0F, level)
                        - config.wavetablePosition + continuousSourceOffset;
            }
            else if (config.source == SourceType::Granular)
            {
                voice.granularRate = std::clamp (
                    ampRouted (RuntimeModulationDestination::GranularRate,
                                 0, 0, config.performance.normalizedRate, voice.granularRate),
                    0.0F, 1.0F);
                voice.granularSize = std::clamp (
                    ampRouted (RuntimeModulationDestination::GranularSize,
                                 0, 0, config.performance.normalizedSize, voice.granularSize),
                    0.0F, 1.0F);
                voice.granularPosition = std::clamp (
                    ampRouted (RuntimeModulationDestination::GranularPosition,
                                 0, 0, config.grainPosition, voice.granularPosition),
                    0.0F, 1.0F);
                voice.granularPitchRandom = std::clamp (
                    ampRouted (
                        RuntimeModulationDestination::GranularPitchRandom,
                        0, 0, config.grainRandomDepth, voice.granularPitchRandom),
                    0.0F, 1.0F);
                voice.granularShape = std::clamp (
                    ampRouted (
                        RuntimeModulationDestination::GranularShape,
                        0, 0, config.grainShape, voice.granularShape),
                    0.0F, 1.0F);
                voice.granularStartRandom = std::clamp (
                    ampRouted (
                        RuntimeModulationDestination::GranularStartRandom,
                        0, 0, config.grainStartRandomDepth, voice.granularStartRandom),
                    0.0F, 1.0F);
                voice.granularStereoWidth = std::clamp (
                    ampRouted (
                        RuntimeModulationDestination::GranularStereoWidth,
                        0, 0, config.grainWidth, voice.granularStereoWidth),
                    0.0F, 1.0F);
                voice.granularSamplerIndex = std::clamp (
                    ampRouted (
                        RuntimeModulationDestination::GranularSamplerIndex,
                        0, 0, config.granularSamplerIndex, voice.granularSamplerIndex),
                    0.0F, 1.0F);
                voice.granularDirection = std::clamp (
                    ampRouted (
                        RuntimeModulationDestination::GranularDirection,
                        0, 0, 1.0F - config.grainReverseChance, voice.granularDirection),
                    0.0F, 1.0F);
                if (ampRoutes[static_cast<std::size_t> (RuntimeModulationDestination::GranularTilt)])
                    voice.sourceOffset =
                        routedValue (RuntimeModulationDestination::GranularTilt,
                                     0, 0, values, config.grainTilt, 0.0F, level)
                        - config.grainTilt + continuousSourceOffset;
            }
            else if (config.source == SourceType::Noise)
            {
                voice.noiseWidth = std::clamp (
                    routedValue (RuntimeModulationDestination::SourceNoiseWidth,
                                 0, 0, values, config.noiseWidth,
                                 0.0F, level),
                    0.0F, 1.0F);
                voice.noiseDensity = std::clamp (
                    routedValue (RuntimeModulationDestination::SourceNoiseDensity,
                                 0, 0, values, config.noiseDensity,
                                 0.0F, level),
                    0.0F, 1.0F);
            }
            updateVoicePitch (voice);
            for (std::size_t send = 0; send < voice.sourceSendValues.size(); ++send)
                if (ampRoutes[static_cast<std::size_t> (RuntimeModulationDestination::SourceSend)])
                    voice.sourceSendValues[send] = routedValue (
                        RuntimeModulationDestination::SourceSend, 0, send,
                        values, config.sourceSendValues[send], 0.0F, level)
                        - config.sourceSendValues[send];
            for (std::size_t filter = 0; filter < voice.filterSendValues.size(); ++filter)
                for (std::size_t send = 0; send < voice.filterSendValues[filter].size(); ++send)
                {
                    const auto destination = filter == 0 ? RuntimeModulationDestination::Filter1Send
                                                         : RuntimeModulationDestination::Filter2Send;
                    if (ampRoutes[static_cast<std::size_t> (destination)])
                        voice.filterSendValues[filter][send] = routedValue (
                            destination, filter, send, values, config.filterSendValues[filter][send], 0.0F, level)
                            - config.filterSendValues[filter][send];
                }
                // tropic (control): this working-out is where the line goes next; it starts from the last one
                controlFresh = false;
                voice.sourceOffset -= continuousSourceOffset;
                std::size_t k = 0;
                const bool started = voice.controlStarted;
                const auto* base = reinterpret_cast<const unsigned char*> (&voice);
                voice.controlLineCount = 0;
                controlFields (voice, [&] (float& x)
                {
                    const float from = started ? voice.controlTo[k] : x;
                    // only a value that moves needs its line (the source offset gets the strike's share anew each sample)
                    if (from != x || k == 0)
                        voice.controlLines[voice.controlLineCount++] = {
                            static_cast<std::uint16_t> (reinterpret_cast<const unsigned char*> (&x) - base), from, x - from};
                    voice.controlTo[k] = x;
                    x = from;
                    ++k;
                });
                voice.controlPhaseFrom = started ? voice.controlPhaseTo : voice.phaseStep;
                voice.controlPhaseTo = voice.phaseStep;
                voice.phaseStep = voice.controlPhaseFrom;
                voice.controlSampleFrom = started ? voice.controlSampleTo : voice.sampleStep;
                voice.controlSampleTo = voice.sampleStep;
                voice.controlSampleKey = voice.pitchKey;
                voice.sampleStep = voice.controlSampleFrom;
                voice.controlStarted = true;
                voice.sourceOffset += continuousSourceOffset;
            }
            const auto audible = envelope > 0.0 || legacyRings (voice)
                || (stepsEnvelope (voice) && (voice.envelopeSteps < 3 || voice.envelopeTo > 0.0));
            float phaseModulation = 0.0F;
            for (std::size_t source = 0; source < fmSources.size(); ++source)
            {
                if (fmSources[source] == nullptr)
                    continue;
                const auto& input = (*fmSources[source])[i];
                if (input.serial == voice.serial)
                {
                    phaseModulation += voice.fmAmounts[source]
                        * (config.legacyLevel ? input.fmLeft != 0.0F ? input.fmLeft : input.fmRight   // tropic: before its pan (fixes.py, "Equator 1's FM")
                                              : 0.5F * (input.fmLeft + input.fmRight));
                }
            }
            // tropic: a grain starts with its settings as they were at the last step before it, a note's first with those of its
            // first sample (fixes.py, "grains: settings in steps")
            const bool stepsGrains = config.source == SourceType::Granular && voice.inPreset;
            if (stepsGrains && voice.grainAge == 0)
                readGrainSettings (voice, noteValues[i], level);
            const auto frame = renderFilteredVoice (
                voice, audible, level, phaseModulation);
            if (stepsGrains && voice.grainAge++ != 0 && (voice.grainAge - 1) % (5 * controlInterval) == 0)
                readGrainSettings (voice, noteValues[i], level);
            // The reference plays Noise at unity velocity when an output route sets its level.
            const auto velocity = config.mpe.strikeAmpEnvelopeRouted
                    || (hasRoutes && config.source == SourceType::Noise)
                ? 1.0F : voice.velocityGain;
            auto& out = output[i];
            out.serial = voice.serial;
            out.sourceRendered = !usesSampleRegions (config.source)
                || (voice.sample != nullptr && !voice.sampleEnded);
            out.note = voice.note;
            out.slide = voice.slideValue;
            const bool lead = (leads >> i & 1U) != 0;   // tropic (speed): the others' are not read
            if (lead && ! config.legacyLevel)
            {
                out.stepBegins = noteValues[i].stepBegins || ! voice.cutoffsRead;   // (a held note goes on after a settings change)
                if (out.stepBegins)
                    readCutoffs (voice, noteValues[i], modulation, out);
            }
            else if (lead)
            {
            out.cutoffOffsets[0] = routedValue (
                RuntimeModulationDestination::Filter1Cutoff, 0, 0, noteValues[i], 0.0F, 0.0F, level)
                + modulation.filter1Cutoff.offset (voice.strikeValue, envelope2)
                + (config.mpeSlideRelative && modulation.slideCutoff.weight != 0.0F   // tropic: both ways, as every
                    ? evaluateBipolarModulationRoute (                                   // other slide route
                        modulation.slideCutoff.curve, modulation.slideCutoff.weight, out.slide)
                    : modulation.slideCutoff.offset (out.slide));
            out.cutoffOffsets[1] = routedValue (
                RuntimeModulationDestination::Filter2Cutoff, 1, 0, noteValues[i], 0.0F, 0.0F, level);
            }
            out.filterOffsets = voice.filterOffsets;
            out.left = frame.left;
            out.right = frame.right;
            panGains (voice);
            const auto leftPan = voice.panLeft, rightPan = voice.panRight;
            out.fmLeft = audible && leftPan > 0.0F
                ? fmInputGain * frame.left / leftPan : 0.0F;
            out.fmRight = audible && rightPan > 0.0F
                ? fmInputGain * frame.right / rightPan : 0.0F;
            out.dry = leftPan > 0.0F ? frame.left / leftPan : rightPan > 0.0F ? frame.right / rightPan : 0.0F;   // tropic: (fixes.py, "the ring's product panned once")
            if (lead)
            {
            // tropic (speed): the routes from the amp envelope to the outputs, kept while the level stands
            const auto outputLevel = level * voice.envelopeRise;
            if (voice.outputMemoEpoch != configEpoch || std::memcmp (&voice.outputMemoLevel, &outputLevel, sizeof (float)) != 0)
            {
                for (std::size_t bus = 0; bus < out.outputGains.size(); ++bus)
                    voice.outputMemo[bus] = modulation.routed[bus]
                        ? evaluateModulationRoute (modulation.curves[bus], modulation.weights[bus], outputLevel) : 0.0F;
                voice.outputMemoLevel = outputLevel;
                voice.outputMemoEpoch = configEpoch;
            }
            for (std::size_t bus = 0; bus < out.outputGains.size(); ++bus)
            {
                auto gain = modulation.bases[bus];
                if (modulation.routed[bus])
                {
                    const auto routed = voice.outputMemo[bus];
                    // tropic: the amp envelope's route as key tracking's Scale and limits shape it (fixes.py, "key
                    // tracking's four kinds, on the outputs")
                    gain = std::clamp (gain + voice.keyShaped (bus, routed), 0.0F, 1.0F);
                }
                if (voice.outputValues[bus] != 0.0F)
                {
                    // tropic: every wire adds to the gain itself, past the knob's law (fixes.py, "wires to a mixer add to its
                    // gain"); the key tracking as above
                    gain = std::clamp (modulation.bases[bus] + voice.outputValues[bus]
                        + (modulation.routed[bus] ? voice.keyShaped (bus, voice.outputMemo[bus]) : 0.0F), 0.0F, 1.0F);
                }
                // tropic: the amp envelope shapes an output only where a route says so; without one it only says how long
                // the voice lives (fixes.py, "the amp envelope is only what is wired")
                out.outputGains[bus] = velocity * gain;
            }
            }
            out.ringModAmount = std::clamp (
                routedValue (
                    RuntimeModulationDestination::SourceRingModAmount,
                    0, 0, values, config.ringModAmount, 0.0F, level),
                0.0F, 1.0F);
            out.sourceSendOffsets = voice.sourceSendValues;
            out.filterSendOffsets = voice.filterSendValues;
            voice.legacySeconds += 1.0 / sampleRate;   // tropic: as above
        }
    }

    [[nodiscard]] bool voiceSnapshot (
        const std::size_t index, MpeVoiceSnapshot& output) const noexcept
    {
        if (index >= voices.size())
        {
            output = {};
            return false;
        }
        const auto& voice = voices[index];
        output = {
            voice.active,
            voice.channel,
            voice.note,
            voice.mpe,
            voice.tuningCents
        };
        return true;
    }

    // Audio thread. A held voice keeps its phase, envelope, and filter state
    // when the source type and the sample region stay the same. Another held
    // note starts again in the same slot with the new settings. A note in its
    // release does not start again.
    void adoptPresetVoices (const Impl* same, const std::array<const Impl*, 6>& peers) noexcept
    {
        if (same != nullptr && same->sampleRate != sampleRate)
            return;
        for (const auto* peer : peers)
            if (peer != nullptr)
                nextVoiceSerial = std::max (nextVoiceSerial, peer->nextVoiceSerial);
        const Impl* slidePeer = same;
        if (slidePeer == nullptr)
        {
            const auto peer = std::find_if (
                peers.begin(), peers.end(),
                [this] (const Impl* peer)
                {
                    return peer != nullptr && peer->sampleRate == sampleRate;
                });
            if (peer != peers.end())
                slidePeer = *peer;
        }
        if (slidePeer != nullptr)
        {
            channelSlide = slidePeer->channelSlide;
            channelGlide = slidePeer->channelGlide;
            channelPress = slidePeer->channelPress;
        }
        for (std::size_t slot = 0; slot < voices.size(); ++slot)
        {
            const Voice* held = same != nullptr && same->voices[slot].active ? &same->voices[slot] : nullptr;
            const bool continues = held != nullptr && canContinue (*same, *held);
            for (std::size_t peer = 0; held == nullptr && peer < peers.size(); ++peer)
                if (peers[peer] != nullptr && peers[peer]->sampleRate == sampleRate
                    && peers[peer]->voices[slot].active)
                    held = &peers[peer]->voices[slot];
            if (held == nullptr)
                continue;
            auto& voice = voices[slot];
            if (continues)
            {
                voice = *held;
                voice.pitchValid = false;
                if (voice.sample != nullptr)
                    voice.sample = &regions[static_cast<std::size_t> (voice.sample - same->regions.data())];
                if (filters)
                {
                    auto& filter = *(*filters)[slot];
                    if (same->filters)
                        filter.continueFrom (*(*same->filters)[slot], voice.note);
                    else
                        filter.startNote (voice.note);
                }
                updateVoiceTiming (voice);
                continue;
            }
            if (! held->gate || held->envelopeStage == EnvelopeStage::Release
                || held->envelopeStage == EnvelopeStage::Pluck)
                continue;
            const auto velocity = static_cast<int> (std::lround (held->velocity * 127.0F));
            const PreparedRegion* sample = nullptr;
            if (! matchRegion (held->note, velocity, held->inPreset, sample))
                continue;
            startVoice (voice, held->serial, held->channel, held->note, velocity, held->local,
                        held->inPreset, held->routedEnvelope, held->routedAttack, sample,
                        held->tuningCents);
            voice.strikeInput = held->strikeInput;
            voice.envelope2 = held->envelope2;
            voice.mpe = held->mpe;
            voice.touch = held->touch;   // tropic: (fixes.py, "touch glide")
            voice.slideOrigin = held->slideOrigin;
            voice.slideOriginPending = held->slideOriginPending;
            voice.slideValue = transferCurveValue (config.mpe.curves.slide[0], voice.mpe.slide);
            updateVoicePitch (voice);
        }
    }

private:
    bool canContinue (const Impl& previous, const Voice& voice) const noexcept
    {
        if (previous.config.source != config.source)
            return false;
        if (voice.sample == nullptr)
            return true;
        const auto index = static_cast<std::size_t> (voice.sample - previous.regions.data());
        if (index >= previous.regions.size() || index >= regions.size())
            return false;
        const auto& before = previous.regions[index];
        const auto& after = regions[index];
        return before.left == after.left && before.right == after.right
            && before.start == after.start && before.end == after.end;
    }

    struct CyclePair
    {
        const float* first = nullptr;
        const float* next = nullptr;
        float blend = 0.0F;
    };

    CyclePair selectCycles (const float* data, std::size_t stride, float value) const noexcept
    {
        const auto last = config.wavetable->waveformCount() - 1;
        auto position = value * static_cast<double> (last);
        if (! config.wavetableMorph)
            position = std::round (position);
        const auto index = static_cast<std::size_t> (position);
        return {data + index * stride, data + std::min (index + 1, last) * stride,
                static_cast<float> (position - static_cast<double> (index))};
    }

    void prepareWavetable (const DecodedWavetable* table)
    {
        cycles = {};
        wavetableBands.clear();
        pulseCycle.clear();
        if (table == nullptr || table->waveformCount() == 0)
            return;
        cycleLength = table->cycleLength;
        movingUnison = false;
        for (std::size_t i = 0; i < config.noteModulationRouteCount; ++i)
        {
            const auto& route = config.noteModulationRoutes[i];
            if (route.target == config.noteModulationTarget
                && route.destination >= RuntimeModulationDestination::WavetableSymmetry
                && route.destination <= RuntimeModulationDestination::WavetableStereoSpread)
                movingUnison = true;
        }
        movingPosition = config.sourceControl.strike.weight != 0.0F
            || config.sourceControl.envelope2.weight != 0.0F
            || std::any_of (
                config.noteModulationRoutes,
                config.noteModulationRoutes == nullptr
                    ? config.noteModulationRoutes
                    : config.noteModulationRoutes
                        + config.noteModulationRouteCount,
                [] (const RuntimeModulationRoute& route)
                {
                    return route.destination
                        == RuntimeModulationDestination::WavetablePosition;
                });
        // Equator 1 code 0 is the same pulse at the height of its built-in table.
        const bool pulse = table->id == "pulse"
            || (config.wavetablePulse && table->id == "0");
        if (pulse)
        {
            const auto height = std::abs (table->samples.front());
            pulseHeight = height;   // tropic: as above
            pulseCycle.resize (cycleLength);
            for (std::size_t index = 0; index < cycleLength; ++index)
                pulseCycle[index] =
                    static_cast<double> (index) / static_cast<double> (cycleLength)
                        < studioPulseDuty (config.wavetablePulseWidth)   // tropic: as Studio's
                    ? height : -height;
        }
        cycles = selectCycles (
            pulse ? pulseCycle.data() : table->samples.data(),
            cycleLength, config.wavetablePosition);
        if (cycleLength != storedCycleSize)
            return;

        // A moving position needs the pitch bands of each cycle before the callback starts.
        const auto count = movingPosition ? table->waveformCount() : 1;
        wavetableBands.resize (count * bandStride);
        for (std::size_t i = 0; i < count; ++i)
        {
            const auto* cycle =
                (pulse ? pulseCycle.data() : table->samples.data()) + i * cycleLength;
            prepareBands (wavetableBands.data() + i * bandStride,
                          movingPosition ? CyclePair {cycle, cycle, 0.0F} : cycles);
        }
        cycles = {wavetableBands.data(), nullptr, 0.0F};
    }

    static void prepareBands (float* bands, CyclePair pair)
    {
        double mean = 0.0;
        for (std::size_t i = 0; i < storedCycleSize; ++i)
        {
            bands[i] = interpolate (pair.first[i], pair.next[i], pair.blend);
            mean += bands[i];
        }
        mean /= static_cast<double> (storedCycleSize);
        for (std::size_t i = 0; i < storedCycleSize; ++i)
            bands[i] -= static_cast<float> (mean);

        std::vector<std::complex<double>> spectrum (bands, bands + storedCycleSize);
        transformCycle (spectrum, false);
        std::vector<std::complex<double>> filtered (spectrum.size());
        for (std::size_t band = 0; band < wavetableBandSteps.size(); ++band)
        {
            const auto lastHarmonic = static_cast<std::ptrdiff_t> (
                wavetableHarmonicLimit / wavetableBandSteps[band]);
            filtered = spectrum;
            std::fill (filtered.begin() + lastHarmonic + 1, filtered.end() - lastHarmonic, 0.0);
            transformCycle (filtered, true);
            for (std::size_t i = 0; i < storedCycleSize; ++i)
                bands[(band + 1) * storedCycleSize + i] =
                    static_cast<float> (filtered[i].real() / storedCycleSize);
        }
    }

    void updatePreparedState (const bool updateVoices = false)
    {
        normalizedLevel = config.performance.normalizedLevel;
        pinkBassStep = static_cast<float> (1.0 - std::exp (-2.0 * pi * 150.0 / sampleRate));
        const auto pitch = std::exp2 (static_cast<double> (config.pitchSemitones) / 12.0);
        for (int note = 0; note < 128; ++note)
            phaseSteps[static_cast<std::size_t> (note)] =
                noteFrequencies[static_cast<std::size_t> (note)] * pitch / sampleRate;

        const auto rate = config.grainBpmSync
            ? granularRateHz (config.performance.normalizedRate, currentTempoBpm, true)
            : config.grainRateHz;
        const auto seconds = config.grainBpmSync
            ? grainSpanSeconds (config.performance.normalizedSize, rate)
            : config.grainSizeSeconds;
        updateGrains (static_cast<float> (rate), static_cast<float> (seconds));
        updateLevel (config.level);

        if (updateVoices)
        {
            for (auto& voice : voices)
                updateVoiceTiming (voice);
        }
    }

    // tropic: a wave with any FM on its knobs has its unison in the middle, however far the Stereo Spread is turned; an amount
    // that only comes over a wire leaves it spread (fixes.py, "FM closes the unison")
    float unisonSpread (const float spread) const noexcept
    {
        return config.fmAmounts[0] > 0.0F || config.fmAmounts[1] > 0.0F ? 0.0F : spread;
    }

    static void tuneOscillators (Voice& voice, int oscillatorCount, float detune, float spread) noexcept
    {
        if (voice.unison == oscillatorCount && voice.detune == detune && voice.spread == spread)
            return;
        voice.unison = oscillatorCount;
        voice.detune = detune;
        voice.spread = spread;
        for (int i = 0; i < oscillatorCount; ++i)
        {
            const auto offset = oscillatorCount == 1 ? 0.0F
                : 2.0F * static_cast<float> (i) / static_cast<float> (oscillatorCount - 1) - 1.0F;
            // tropic: the first voice is the note itself, the next one step above it, one below, two above, two below, from left
            // to right; a step is a twentieth of the Detune in ratio (fixes.py, "unison goes out from the note")
            const auto stepAway = 1.0 + 0.05 * static_cast<double> (detune) * ((i + 1) / 2);
            const auto angle = (1.0 + offset * spread) * (pi / 4.0);
            voice.oscillators[static_cast<std::size_t> (i)] = {
                i % 2 != 0 ? stepAway : 1.0 / stepAway,
                singleWavetableGain
                    * static_cast<float> (std::cos (angle)) / inverseSqrt2,
                singleWavetableGain
                    * static_cast<float> (std::sin (angle)) / inverseSqrt2
            };
        }
    }

    void updateGrains (float rate, float seconds) noexcept
    {
        grainRate = std::min (sampleRate, static_cast<double> (rate));
        grainSpan = std::max (2.0, std::round (seconds * sampleRate) + 1.0);   // tropic: fixes.py, "grains: Studio's length"
        grainGain = 1.0F / std::clamp (rate * seconds, 2.0F, static_cast<float> (grainsPerVoice));   // tropic: as above
    }

    static double granularRateHz (
        const double normalizedRate, const double tempoBpm, const bool sync) noexcept
    {
        if (! sync)
            return 1.0 + 99.0 * std::clamp (normalizedRate, 0.0, 1.0);
        // tropic: a synced grain rate has 22 stops, a thirty-second note at the top and four beats at the bottom, and never
        // stands still (fixes.py, "grains: the rate in step with the tempo")
        const auto stop = 21.0 - std::round (21.0 * std::clamp (normalizedRate, 0.0, 1.0));   // tropic: halfway is the faster
        const auto beats = envelopeBeats ((stop + 1.0) / 28.0);
        if (beats <= 0.0)
            return 0.0;
        return tempoBpm / (60.0 * beats);
    }

    static double grainSpanSeconds (
        const double normalizedSize, const double rate) noexcept
    {
        const auto intervals = 0.1 + 15.9 * std::clamp (normalizedSize, 0.0, 1.0);
        return rate > 0.0 ? intervals / rate : 0.0;
    }

    void updateLevel (float gain) noexcept
    {
        const float level = gain
            * (config.source == SourceType::Sampler
                ? samplerLevelGain * (config.normalizeSample ? 3.9810717F : 1.0F)
                : 1.0F);
        leftBaseGain = level * sourcePanGain (-config.pan);
        rightBaseGain = level * sourcePanGain (config.pan);
    }

    // tropic: Equator 1 lets a route push an oscillator's pitch past 48 semitones (fixes.py, "Equator 1's highest pitch");
    // samples are not measured and keep the old limit
    float coarseLimit() const noexcept
    {
        return config.legacyLevel && config.source != SourceType::Sampler ? 3.0F : 1.0F;
    }

    float fineLimit() const noexcept { return 8.0F; }   // tropic: routes go past the knob's own end (fixes.py, "what is wired to the fine tuning")

    void updateVoicePitch (Voice& voice) const noexcept
    {
        double pitchBend = 0.0;
        if (config.mpe.glidePitchRouted)
        {
            if (voice.glideMemoEpoch == configEpoch
                && std::memcmp (&voice.glideMemoInput, &voice.mpe.glide, sizeof (float)) == 0)
                pitchBend = voice.glideMemoBend;
            else
            {
            // tropic: Studio bends the pitch by the whole bend, through neither the glide's own curve nor the
            // connection's weight (fixes.py, "glide tracking unshaped")
            const auto expression = std::clamp (voice.mpe.glide, -1.0F, 1.0F);
            const auto routeValue = evaluateModulationCurve (
                config.mpe.glidePitch, 0.5F + 0.5F * expression);
            pitchBend = static_cast<double> (config.mpePitchBendRange)
                * static_cast<double> (2.0F * routeValue - 1.0F);
                voice.glideMemoInput = voice.mpe.glide;
                voice.glideMemoBend = pitchBend;
                voice.glideMemoEpoch = configEpoch;
            }
        }
        if (config.pitchKeytracking)   // tropic: a legato key's glide, where the pitch follows the key (fixes.py, "mono and the voice cap")
            pitchBend += voice.portamento;
        const auto baseFineCents = 99.0 * static_cast<double> (config.fineValue)
            * static_cast<double> (config.fineValue) * static_cast<double> (config.fineValue);
        const auto fineCents = baseFineCents   // tropic: a route adds cents (fixes.py, "what is wired to the fine tuning")
            + 99.0 * (static_cast<double> (voice.fineValue) - static_cast<double> (config.fineValue));
        const auto coarse = 48.0 * static_cast<double> (voice.coarseValue)
            - static_cast<double> (std::round (
                48.0 * static_cast<double> (config.coarseValue)));
        const auto key = coarse + 0.01 * (fineCents - baseFineCents);
        const auto note = config.pitchKeytracking ? voice.note : middleC;
        if (voice.pitchValid && voice.pitchKey == key
            && voice.pitchBend == pitchBend && voice.pitchNote == note)
            return;
        voice.pitchKey = key;
        voice.pitchBend = pitchBend;
        voice.pitchNote = note;
        voice.pitchValid = true;
        const auto pitch = std::exp2 (
            (static_cast<double> (config.pitchSemitones)
                + key + pitchBend) / 12.0);
        voice.phaseStep =
            noteFrequencies[static_cast<std::size_t> (note)] * pitch / sampleRate;
        if (config.pitchKeytracking && voice.tuningCents)
            voice.phaseStep *= std::exp2 (
                static_cast<double> (voice.tuningCents) / 1200.0);
        if (config.legacyLevel)   // tropic: as high as Equator 1's oscillators go (fixes.py, "Equator 1's highest pitch")
            voice.phaseStep = std::min (voice.phaseStep, 12600.0 / sampleRate);
        if (! wavetableBands.empty())
        {
            for (int i = 0; i < voice.unison; ++i)
            {
                const auto index = static_cast<std::size_t> (i);
                // tropic: Studio picks a table's band as at 48 kHz, whatever the rate (fixes.py, "wavetable bands as at 48 kHz")
                voice.wavetableReads[index] = selectWavetableBand (
                    voice.phaseStep * voice.oscillators[index].pitchRatio * sampleRate / 48000.0);
            }
        }
        if (voice.sample != nullptr)
        {
            const auto keyOffset = config.pitchKeytracking ? voice.note - voice.sample->rootNote : 0;
            const auto semitones = keyOffset + static_cast<double> (config.pitchSemitones)
                + key
                + voice.sample->pitchSemitones + pitchBend;
            voice.sampleStep = (voice.sample->sampleRate / sampleRate) * std::exp2 (semitones / 12.0);
            if (config.pitchKeytracking && voice.tuningCents)
                voice.sampleStep *= std::exp2 (
                    static_cast<double> (voice.tuningCents) / 1200.0);
        }
    }

    // tropic: Equator 2's volume envelope goes in steps of 100 samples of 44.1 kHz with a line between, as its others do
    // (fixes.py, "the volume envelope goes in steps")
    bool stepsEnvelope (const Voice& voice) const noexcept
    {
        return voice.routedEnvelope && ! config.legacyLevel;
    }

    double wholeSteps (const double seconds) const noexcept
    {
        return std::max (1.0, std::floor (seconds / legacyStepSeconds + 1.0e-4)) * routedEnvelopeStep;
    }

    double decayDuration (const Voice& voice) const noexcept
    {
        if (stepsEnvelope (voice))
            return wholeSteps (voice.ampDecaySeconds);
        const auto samples = voice.ampDecaySeconds * sampleRate;
        return config.envelopeSync && samples <= 0.0 ? 1.0 : samples;
    }

    bool attacksAtOnce (const Voice& voice) const noexcept
    {
        return stepsEnvelope (voice) && voice.ampAttackSeconds < legacyStepSeconds
            && voice.envelopeRepeat != EnvelopeRepeat::AdAdr;
    }

    double shownEnvelope (const Voice& voice) const noexcept
    {
        return stepsEnvelope (voice) ? voice.envelopeOut : voice.envelope;
    }

    // tropic: where the step that begins now will end. A note's first two are silent, or at the top with an attack shorter
    // than a step; the Level and Sustain knobs come in meanwhile (fixes.py, "a note's envelopes fade in")
    double envelopeStepEnd (const Voice& voice) const noexcept
    {
        if (voice.envelopeSteps > 2)
            return voice.envelope;
        auto value = voice.envelopeSteps == 2 ? voice.envelope : attacksAtOnce (voice) ? 1.0 : 0.0;
        if (voice.envelopeSteps == 2
            && (voice.envelopeStage == EnvelopeStage::Decay || voice.envelopeStage == EnvelopeStage::Sustain))
        {
            const double fallen = voice.envelopeStage == EnvelopeStage::Sustain ? 1.0
                : config.decayCurve.progress (voice.decayPosition / voice.decaySamples);
            const auto sustain = std::max (0.0, std::min (1.0, knobShare (2) * config.sustainLevel + voice.sustainWire));
            value = 1.0 + (sustain - 1.0) * fallen;
        }
        const auto level = ampEnvelopeLevel (voice);
        return level > 0.0F ? value * ampEnvelopeLevel (voice, knobShare (voice.envelopeSteps)) / level : 0.0;
    }

    void stepEnvelope (Voice& voice) const noexcept
    {
        if (voice.envelopeStepPosition == 0.0)
        {
            voice.envelopeFrom = voice.envelopeTo;
            voice.envelopeTo = envelopeStepEnd (voice);
            voice.envelopeSteps = std::min (3, voice.envelopeSteps + 1);
        }
        const auto along = voice.envelopeStepPosition / routedEnvelopeStep;
        voice.envelopeOut = voice.envelopeFrom + (voice.envelopeTo - voice.envelopeFrom) * along;
        // an output that opens from nothing does so as the square
        voice.envelopeRise = voice.routedAttack && voice.envelopeFrom == 0.0 ? static_cast<float> (along) : 1.0F;
    }

    double attackDuration (const Voice& voice) const noexcept
    {
        if (stepsEnvelope (voice))
            return wholeSteps (voice.ampAttackSeconds);
        if (config.envelopeSync && voice.ampAttackSeconds <= 0.0)
            return 1.0;
        return voice.ampAttackSeconds * sampleRate;
    }

    double attackLevel (const Voice& voice) const noexcept
    {
        if (attacksAtOnce (voice))
            return 1.0;
        const auto level = voice.attackSamples > 0.0
            ? std::max (0.0, voice.attackPosition) / voice.attackSamples : 1.0;
        const auto progress = config.attackCurve.progress (
            std::clamp (level, 0.0, 1.0));
        return voice.attackStartEnvelope + (1.0 - voice.attackStartEnvelope) * progress;
    }

    double decayLevel (const Voice& voice) const noexcept
    {
        const auto progress = std::max (0.0, voice.decayPosition) / voice.decaySamples;
        return 1.0 + (voice.sustainLevel - 1.0)
            * config.decayCurve.progress (progress);
    }

    double releaseLevel (const Voice& voice) const noexcept
    {
        const auto progress = std::max (0.0, voice.releasePosition) / voice.releaseSamples;
        return voice.releaseStartEnvelope * (1.0 - config.releaseCurve.progress (progress));
    }

    double pluckLevel (const Voice& voice) const noexcept
    {
        const auto progress = std::clamp (
            voice.pluckSamples > 0.0
                ? voice.pluckPosition / voice.pluckSamples
                : 1.0,
            0.0, 1.0);
        const auto rising = progress <= 0.5;
        const auto fraction = rising ? 2.0 * progress : 2.0 * (1.0 - progress);
        const auto peak = voice.pluckStartEnvelope
            + (1.0 - voice.pluckStartEnvelope) * voice.ampPluckLevel;
        // tropic: fixes.py, "a pluck comes down again": the second half is the first one turned round
        return voice.pluckStartEnvelope + (peak - voice.pluckStartEnvelope) * fraction;
    }

    double releaseDuration (const Voice& voice) const noexcept
    {
        const auto samples = voice.ampReleaseSeconds * sampleRate;
        if (config.envelopeSync && samples <= 0.0)
            return 1.0;
        if (! voice.routedEnvelope)
            return samples;
        return samples < routedEnvelopeStep ? samples
            : std::floor (samples / routedEnvelopeStep) * routedEnvelopeStep;
    }

    bool legacyRings (const Voice& voice) const noexcept
    {
        return config.legacyLevel && voice.legacyStep >= 0 && (voice.legacyFrom > 0.0F || voice.legacyTo > 0.0F);
    }

    // tropic: fixes.py, "Equator 1's note starts": it works a level out every 100 samples at 44.1 kHz and gets there in a
    // straight line by the next time; a note begins at the first
    float legacyOnset (Voice& voice, const float value) const noexcept
    {
        if (! config.legacyLevel)
            return value;
        const auto place = voice.legacySeconds * 441.0 + 1.0e-6;
        const auto step = static_cast<int> (std::min (place, 1.0e9));
        if (step != voice.legacyStep)
        {
            // once its release is over the last step goes to nothing, whatever else would hold the level up
            const auto over = voice.envelopeStage == EnvelopeStage::Release
                && voice.releasePosition >= voice.releaseSamples && voice.legacyTail <= 0.0;
            const auto next = over ? 0.0F : value;
            voice.legacyFrom = voice.legacyStep < 0 ? next : voice.legacyTo;
            voice.legacyTo = next;
            voice.legacyStep = step;
        }
        return voice.legacyFrom + (voice.legacyTo - voice.legacyFrom) * static_cast<float> (place - step);
    }

    double pluckDuration (const Voice& voice) const noexcept
    {
        return std::max (1.0, voice.ampPluckWidthSeconds * sampleRate);
    }

    void updateVoiceTiming (Voice& voice) const noexcept
    {
        if (! voice.active)
            return;

        voice.strikeValue = transferCurveValue (config.mpe.curves.strike[0], voice.strikeInput);
        voice.slideValue = transferCurveValue (config.mpe.curves.slide[0], voice.mpe.slide);
        if (config.source == SourceType::WavetableAsset)
        {
            voice.symmetry = config.wavetableSymmetry;
            voice.wavetablePulseWidth = config.wavetablePulseWidth;
            tuneOscillators (voice, config.wavetableUnison, config.wavetableDetune, unisonSpread (config.wavetableStereoSpread));
        }
        updateVoicePitch (voice);
        if (voice.envelopeStage == EnvelopeStage::Pluck)
        {
            const double progress =
                voice.pluckSamples > 0.0
                    ? voice.pluckPosition / voice.pluckSamples
                    : 1.0;
            if (! config.ampPluckWidthRouted)
                voice.ampPluckWidthSeconds = config.pluckWidthSeconds;
            voice.pluckSamples = pluckDuration (voice);
            voice.pluckPosition = std::clamp (progress, 0.0, 1.0) * voice.pluckSamples;
            voice.envelope = pluckLevel (voice);
            return;
        }
        if (voice.envelopeStage == EnvelopeStage::Release)
        {
            if (config.legacyLevel && voice.releasePosition >= voice.releaseSamples)
                return;   // tropic: its own release is over, the rest is the tail
            const double progress =
                voice.releaseSamples > 0.0
                    ? voice.releasePosition / voice.releaseSamples
                    : 1.0;
            voice.releaseSamples = releaseDuration (voice);
            if (voice.releaseSamples <= 0.0)
            {
                voice.active = false;
                return;
            }
            if (voice.releasePosition >= 0.0)
                voice.releasePosition = std::clamp (progress, 0.0, 1.0) * voice.releaseSamples;
            voice.envelope = releaseLevel (voice);
            return;
        }

        if (voice.envelopeStage == EnvelopeStage::Attack)
        {
            const double progress =
                voice.attackSamples > 0.0
                    ? voice.attackPosition / voice.attackSamples
                    : 1.0;
            voice.attackSamples = attackDuration (voice);
            voice.attackPosition = std::clamp (progress, 0.0, 1.0) * voice.attackSamples;
            voice.envelope = attackLevel (voice);
            return;
        }
        if (voice.envelopeStage == EnvelopeStage::Decay)
        {
            const double progress =
                voice.decaySamples > 0.0
                    ? voice.decayPosition / voice.decaySamples
                    : 1.0;
            voice.decaySamples = decayDuration (voice);
            if (voice.decayPosition >= 0.0)   // tropic: before that Equator 1 waits at the top (fixes.py, "Equator 1's note starts")
                voice.decayPosition = std::clamp (progress, 0.0, 1.0) * voice.decaySamples;
            if (! config.ampSustainRouted)
                voice.sustainLevel = config.sustainLevel;
            voice.envelope = voice.decaySamples > 0.0
                ? decayLevel (voice)
                : voice.sustainLevel;
        }
        else
            voice.envelope = voice.sustainLevel;
    }

    void processEvent (const MidiEvent& event, bool inPreset = false,
                       bool routedEnvelope = false, bool routedAttack = false) noexcept
    {
        if (! event.touch())
            invalidateRoutes();
        if (event.type == MidiEvent::Type::MidiOverflow)
        {
            for (auto& voice : voices)
                if (voice.active && voice.local == event.local)
                    voice = {};
            return;
        }
        if (event.type == MidiEvent::Type::Reset)
        {
            reset();
            return;
        }
        if (event.channel < 1 || event.channel > 16)
            return;

        switch (event.type)
        {
        case MidiEvent::Type::NoteOff:
            if (event.note >= 0 && event.note <= 127
                && event.velocity >= 0 && event.velocity <= 127)
                noteOff (
                    event.channel, event.note, event.velocity, event.local, event.performanceSerial);
            return;
        case MidiEvent::Type::NoteOn:
            if (event.note < 0 || event.note > 127
                || event.velocity < 0 || event.velocity > 127)
                return;
            if (event.velocity == 0)
            {
                noteOff (
                    event.channel, event.note, event.velocity, event.local, event.performanceSerial);
                return;
            }
            noteOn (
                event.channel, event.note, event.velocity, event.local, inPreset,
                routedEnvelope, routedAttack, event.presetVoice, event.presetSerial,
                event.tuningCents);
            return;
        case MidiEvent::Type::PitchBend:
            if (event.value >= 0 && event.value <= 16383)
                pitchBend (event.channel, event.value, event.performanceSerial);
            return;
        case MidiEvent::Type::ControlChange:
            if (event.controller == 74 && event.value >= 0 && event.value <= 127)
                slide (event.channel, event.value, event.performanceSerial);
            return;
        case MidiEvent::Type::ChannelPressure:
            if (event.value >= 0 && event.value <= 127)
                pressure (event.channel, event.value, event.performanceSerial);
            return;
        case MidiEvent::Type::AllNotesOff:
            if (event.performanceSerial != 0)
            {
                for (auto& voice : voices)
                    if (voice.active && voice.serial == event.performanceSerial)
                        releaseVoice (voice, std::clamp (event.velocity, 0, 127));
                return;
            }
            noteOffChannel (event.channel, event.velocity);
            return;
        case MidiEvent::Type::AllSoundOff:
            if (event.performanceSerial != 0)
            {
                for (auto& voice : voices)
                    if (voice.active && voice.serial == event.performanceSerial)
                        voice = {};
                return;
            }
            allSoundOffChannel (event.channel);
            return;
        case MidiEvent::Type::Reset:
        case MidiEvent::Type::MidiOverflow:
            return;
        }
    }

    void allSoundOffChannel (const int channel) noexcept
    {
        for (auto& voice : voices)
            if (voice.active && voice.channel == channel)
                voice = {};
        channelSlide[static_cast<std::size_t> (channel - 1)] =
            detail::defaultMpeSlide;
    }

    void noteOffChannel (const int channel, const int velocity) noexcept
    {
        for (auto& voice : voices)
            if (voice.active && voice.gate && voice.channel == channel)
                releaseVoice (voice, std::clamp (velocity, 0, 127));
        resetSlideChannelIfIdle (channel);
    }

    void noteOn (
        const int channel,
        const int note,
        const int velocity,
        const bool local, const bool inPreset, const bool routedEnvelope,
        const bool routedAttack, const std::int8_t presetVoice,
        const std::uint64_t presetSerial, const int tuningCents) noexcept
    {
        const PreparedRegion* sample = nullptr;
        if (! matchRegion (note, velocity, inPreset, sample, true))   // tropic: round robin
            return;

        Voice* selected = presetVoice >= 0
            && static_cast<std::size_t> (presetVoice) < voices.size()
                ? &voices[static_cast<std::size_t> (presetVoice)] : nullptr;
        for (auto& voice : voices)
        {
            if (selected != nullptr)
                break;
            if (voice.active
                && voice.gate
                && voice.envelopeStage != EnvelopeStage::Release
                && voice.channel == channel && voice.note == note
                && voice.local == local)
            {
                selected = &voice;
                break;
            }
        }
        if (selected == nullptr)
        {
            for (auto& voice : voices)
            {
                if (! voice.active)
                {
                    selected = &voice;
                    break;
                }
            }
        }
        if (selected == nullptr)
        {
            selected = &voices[0];
            for (auto& voice : voices)
                if (voice.serial < selected->serial)
                    selected = &voice;
        }

        const auto serial = presetSerial != 0 ? presetSerial : ++nextVoiceSerial;
        nextVoiceSerial = std::max (nextVoiceSerial, serial);
        startVoice (*selected, serial, channel, note, velocity, local, inPreset,
                    routedEnvelope, routedAttack, sample, tuningCents);
    }

    // tropic: the sample a grain source picks by number: the zones the hardest strike would reach, over every key and in the
    // set's own order, are what the number counts, however hard the note is struck (fixes.py, "grains: a sample by number")
    [[nodiscard]] const PreparedRegion* indexedRegion (const float index) const noexcept
    {
        const auto counts = [] (const PreparedRegion& region) { return region.highVelocity >= 127; };
        const auto matches = std::count_if (regions.begin(), regions.end(), counts);
        const auto last = static_cast<double> ((matches > 0 ? matches : static_cast<std::ptrdiff_t> (regions.size())) - 1);
        auto left = static_cast<std::ptrdiff_t> (std::nearbyint (index * last));   // tropic: a tie goes to the even one (fixes.py, "a sample halfway between two")
        for (const auto& region : regions)
            if ((matches == 0 || counts (region)) && left-- == 0)
                return &region;
        return &regions.back();
    }

    bool matchRegion (const int heldNote, const int velocity, const bool inPreset,
                      const PreparedRegion*& sample, const bool advance = false) const noexcept
    {
        sample = nullptr;
        if (! usesSampleRegions (config.source))
            return true;
        // tropic: the zone of the key that sounds, the key held moved by Coarse in whole semitones (Fine is not
        // counted: unmeasured). The preset's Octave Shift and Transpose have moved the key held already (fixes.py,
        // "Octave Shift and Transpose move the key")
        const auto note = std::clamp (heldNote + static_cast<int> (std::lround (48.0F * config.coarseValue)), 0, 127);
        if (config.source == SourceType::Granular && config.grainUseIndex && ! regions.empty())
        {
            sample = indexedRegion (config.grainSamplerIndex);
            return true;
        }
        if (config.source == SourceType::Granular)
        {
            // tropic: grains play the hardest layer of the key held, however it is struck and wherever Coarse moves it,
            // and the first of the zones that take turns, note after note (fixes.py, "grains play the hardest layer")
            for (const auto& region : regions)
                if (heldNote >= region.lowNote && heldNote <= region.highNote
                    && (sample == nullptr || region.highVelocity > sample->highVelocity))
                    sample = &region;
            return sample != nullptr || inPreset;
        }
        const auto match = std::find_if (regions.begin(), regions.end(),
            [note, velocity] (const PreparedRegion& region)
            {
                return note >= region.lowNote && note <= region.highNote
                       && velocity >= region.lowVelocity && velocity <= region.highVelocity;
            });
        if (match != regions.end())
            sample = &*match;
        if (match != regions.end() && advance && seqTurns.size() == regions.size())
        {
            // tropic: zones that take turns (a round robin). Each zone counts the notes that reach it, as in SFZ; the
            // count of the first such zone picks the zone whose place it is, and every such zone the note reaches counts.
            const auto fits = [note, velocity] (const PreparedRegion& region)
            {
                return note >= region.lowNote && note <= region.highNote
                       && velocity >= region.lowVelocity && velocity <= region.highVelocity;
            };
            int turn = 0;
            for (std::size_t i = 0; i < regions.size(); ++i)
                if (regions[i].seqLength > 0 && fits (regions[i]))
                {
                    if (turn == 0)
                        turn = static_cast<int> (seqTurns[i] % static_cast<std::uint32_t> (regions[i].seqLength)) + 1;
                    ++seqTurns[i];
                }
            if (turn != 0)
                for (const auto& region : regions)
                    if (fits (region) && (region.seqLength == 0 || region.seqPosition == turn))
                    {
                        sample = &region;
                        break;
                    }
        }
        return match != regions.end() || inPreset;
    }

    void startVoice (
        Voice& voice, const std::uint64_t serial, const int channel, const int note,
        const int velocity, const bool local, const bool inPreset, const bool routedEnvelope,
        const bool routedAttack, const PreparedRegion* sample,
        const int tuningCents = 0) noexcept
    {
        auto* selected = &voice;
        *selected = {};
        auto& played = legacyPlayed[static_cast<std::size_t> (selected - voices.data())];   // tropic: as above
        selected->legacyFirst = ! played;
        played = true;
        if (filters)
            (*filters)[static_cast<std::size_t> (selected - voices.data())]->startNote (note);
        selected->active = true;
        selected->gate = true;
        selected->envelopeRepeat = config.envelopeRepeat;
        selected->fineValue = config.fineValue;
        selected->pan = config.pan;
        selected->note = note;
        selected->channel = channel;
        selected->local = local;
        selected->tuningCents = tuningCents;
        selected->velocity = static_cast<float> (velocity) / 127.0F;
        // tropic: how hard a note is struck turns nothing down but what Strike is wired to, whatever the source
        // (fixes.py, "the strike is only what is wired")
        selected->velocityGain = 1.0F;
        // Preserve the MIDI midpoint when expanding to the Strike curve's 14-bit range.
        const auto strike = velocity == 127 ? 16383 : 128 * velocity + 2 * std::max (0, velocity - 64);
        selected->strikeInput = static_cast<float> (strike) / 16383.0F;
        selected->strikeValue = transferCurveValue (config.mpe.curves.strike[0], selected->strikeInput);
        selected->coarseValue = config.coarseValue;
        selected->wavetablePulseWidth = config.wavetablePulseWidth;
        selected->wavetableDetune = config.wavetableDetune;
        selected->granularRate = config.performance.normalizedRate;
        selected->granularSize = config.performance.normalizedSize;
        selected->granularPosition = config.grainPosition;
        selected->granularPitchRandom = config.grainRandomDepth;
        selected->granularScanRate = config.grainScanRate;
        selected->granularShape = config.grainShape;
        selected->granularStartRandom = config.grainStartRandomDepth;
        selected->granularStereoWidth = config.grainWidth;
        selected->granularSamplerIndex = config.granularSamplerIndex;
        selected->granularDirection = 1.0F - config.grainReverseChance;
        selected->mpe.strike = detail::mpePlace (velocity);   // tropic: 64 is the middle, as above
        selected->mpe.glide =
            channelGlide[static_cast<std::size_t> (channel - 1)];
        selected->slideOrigin = channelSlide[static_cast<std::size_t> (channel - 1)];
        selected->slideOriginPending = true;
        selected->mpe.slide = detail::mpeSlidePosition (
            config.mpeSlideRelative, selected->slideOrigin, selected->slideOrigin);
        selected->slideValue = transferCurveValue (config.mpe.curves.slide[0], selected->mpe.slide);
        selected->mpe.press =
            channelPress[static_cast<std::size_t> (channel - 1)];
        selected->sample = sample;
        selected->inPreset = inPreset;
        selected->routedAttack = routedAttack;
        if (config.source == SourceType::WavetableAsset)
        {
            voice.symmetry = config.wavetableSymmetry;
            tuneOscillators (voice, config.wavetableUnison, config.wavetableDetune, unisonSpread (config.wavetableStereoSpread));
        }
        updateVoicePitch (*selected);
        if (config.source == SourceType::Sampler && sample != nullptr)
        {
            selected->samplePosition = static_cast<double> (sample->start)
                + config.sampleStartOffset * static_cast<double> (sample->end - sample->start - 1);
            selected->looping = selected->samplePosition < static_cast<double> (sample->loopEnd);
        }
        selected->routedEnvelope = routedEnvelope;
        selected->attackStartEnvelope = 0.0;
        selected->ampAttackSeconds = config.attackSeconds;
        selected->ampReleaseSeconds = config.releaseSeconds;
        selected->ampDecaySeconds = config.decaySeconds;
        selected->ampPluckWidthSeconds = config.pluckWidthSeconds;
        selected->ampPluckLevel = config.pluckLevel;
        selected->attackSamples = attackDuration (*selected);
        selected->decaySamples = decayDuration (*selected);
        selected->sustainLevel = config.sustainLevel;
        if (selected->envelopeRepeat == EnvelopeRepeat::AdAdr
            && selected->attackSamples <= 0.0 && selected->decaySamples <= 0.0)
            selected->attackSamples = 1.0;
        selected->envelopeStage = selected->attackSamples > 0.0
            ? EnvelopeStage::Attack : selected->decaySamples > 0.0
                ? EnvelopeStage::Decay : afterDecayStage (*selected);
        selected->envelope = selected->attackSamples > 0.0 ? 0.0
            : selected->decaySamples > 0.0 ? 1.0 : selected->sustainLevel;
        // tropic: fixes.py, "Equator 1's note starts": an attack shorter than one of its steps is at the top at once and
        // stays there for a step
        if (config.legacyLevel && selected->ampAttackSeconds < legacyStepSeconds)
        {
            selected->envelopeStage = EnvelopeStage::Decay;
            selected->envelope = 1.0;
            selected->decaySamples = std::max (1.0, selected->decaySamples);
            selected->decayPosition = -legacyStepSeconds * sampleRate;
        }
        if (selected->envelopeStage == EnvelopeStage::Release)
            beginRelease (*selected);
        selected->noiseState =
            0x9E3779B9U
            ^ static_cast<std::uint32_t> (note) * 0x85EBCA6BU
            ^ static_cast<std::uint32_t> (serial);
        if (config.source == SourceType::Noise)
            selected->noiseState ^= config.noiseSeedSalt;
        else if (config.source == SourceType::Granular)
        {
            selected->noiseState = mixSeed (selected->noiseState);
            selected->grainChances = 1;   // tropic: as above
            selected->grainWays = 0;
        }
        if (selected->noiseState == 0)
            selected->noiseState = 1;
        selected->serial = serial;
    }

    void noteOff (
        const int channel,
        const int note,
        const int velocity,
        const bool local,
        const std::uint64_t serial = 0) noexcept
    {
        for (auto& voice : voices)
        {
            if (! voice.active || ! voice.gate
                || voice.channel != channel || voice.note != note
                || voice.local != local || (serial != 0 && voice.serial != serial))
                continue;
            releaseVoice (voice, velocity);
        }
        if (! std::any_of (
                voices.begin(), voices.end(),
                [channel] (const Voice& voice)
                {
                    return voice.active && voice.gate && voice.channel == channel;
                }))
            channelPress[static_cast<std::size_t> (channel - 1)] = 0.0F;
        resetSlideChannelIfIdle (channel);
    }

    void releaseVoice (Voice& voice, const int velocity) noexcept
    {
        if (! voice.gate)
            return;
        voice.mpe.lift = static_cast<float> (velocity == 127 ? 16383
            : 128 * velocity + 2 * std::max (0, velocity - 64)) / 16383.0F;   // tropic: as above
        voice.gate = false;
        voice.legacyTail = config.legacyLevel ? config.legacyTailSeconds * sampleRate : 0.0;
        if (config.source != SourceType::WavetableAsset
            && config.source != SourceType::Sampler
            && config.pitchKeytracking && config.mpe.strikeAmpEnvelopeRouted
            && static_cast<float> (velocity) >= voice.velocity * 127.0F)
        {
            voice.active = false;
            return;
        }
        if (voice.envelopeRepeat == EnvelopeRepeat::AdsPr)
        {
            voice.pluckSamples = pluckDuration (voice);
            voice.pluckPosition = 0.0;
            voice.pluckStartEnvelope = shownEnvelope (voice);
            voice.releaseSamples = releaseDuration (voice);
            voice.envelopeStage = EnvelopeStage::Pluck;
            return;
        }
        if (voice.envelopeStage == EnvelopeStage::Release)
            return;
        beginRelease (voice);
    }

    void beginRelease (Voice& voice) const noexcept
    {
        voice.releaseSamples = releaseDuration (voice);
        if (voice.releaseSamples <= 0.0
            || (voice.envelope <= 0.0 && shownEnvelope (voice) <= 0.0))
        {
            if (config.legacyLevel && voice.legacyTail > 0.0)
            {
                voice.envelopeStage = EnvelopeStage::Release;
                voice.releaseSamples = voice.releasePosition = 1.0;
                voice.releaseStartEnvelope = voice.envelope = 0.0;
                return;
            }
            voice.active = false;
            return;
        }
        voice.envelopeStage = EnvelopeStage::Release;
        const auto toNextStep = voice.envelopeStepPosition == 0.0 ? 0.0
            : routedEnvelopeStep - voice.envelopeStepPosition;
        voice.releasePosition = voice.routedEnvelope
            ? -(toNextStep + routedEnvelopeStep - 1.0) : 0.0;
        voice.releaseStartEnvelope = voice.envelope;
    }

    void pitchBend (const int channel, const int value, const std::uint64_t serial = 0) noexcept
    {
        const auto bend = static_cast<float> (value - 8192) / 8192.0F;
        if (serial == 0)
            channelGlide[static_cast<std::size_t> (channel - 1)] = bend;
        for (auto& voice : voices)
            if (voice.active && voice.gate && voice.channel == channel && (serial == 0 || voice.serial == serial))
            {
                voice.touch[0].start (voice.mpe.glide, bend, sampleRate, config.legacyLevel);   // tropic: glides there (fixes.py, "touch glide")
                updateVoicePitch (voice);
            }
    }

    void slide (const int channel, const int value, const std::uint64_t serial = 0) noexcept
    {
        if (serial == 0)
            channelSlide[static_cast<std::size_t> (channel - 1)] = value;
        for (auto& voice : voices)
            if (voice.active && voice.gate && voice.channel == channel && (serial == 0 || voice.serial == serial))
            {
                if (voice.slideOriginPending)
                    voice.slideOrigin = value;
                voice.touch[1].start (voice.mpe.slide, detail::mpeSlidePosition (   // tropic: glides there (fixes.py, "touch glide")
                    config.mpeSlideRelative, voice.slideOrigin, value), sampleRate, config.legacyLevel);
                voice.slideValue = transferCurveValue (config.mpe.curves.slide[0], voice.mpe.slide);
            }
    }

    void resetSlideChannelIfIdle (const int channel) noexcept
    {
        const auto held = std::any_of (
            voices.begin(), voices.end(),
            [channel] (const Voice& voice)
            {
                return voice.active && voice.gate && voice.channel == channel;
            });
        if (! held)
            channelSlide[static_cast<std::size_t> (channel - 1)] =
                detail::defaultMpeSlide;
    }

    void pressure (const int channel, const int value, const std::uint64_t serial = 0) noexcept
    {
        const auto amount = detail::mpePlace (value);   // tropic: 64 is the middle (fixes.py, "touches read 64 as the middle")
        if (serial == 0)
            channelPress[static_cast<std::size_t> (channel - 1)] = amount;
        for (auto& voice : voices)
            if (voice.active && voice.gate && voice.channel == channel && (serial == 0 || voice.serial == serial))
                voice.mpe.press = amount;
    }

    [[nodiscard]] float noteSourceValue (
        const RuntimeModulationRoute& route,
        const VoiceModulationFrame& values,
        const float ampEnvelope, bool& bipolar) const noexcept
    {
        bipolar = false;
        switch (route.source)
        {
        case RuntimeModulationSource::AmpEnvelope:
            return ampEnvelope;
        case RuntimeModulationSource::Macro1:
        case RuntimeModulationSource::Macro2:
        case RuntimeModulationSource::Macro3:
        case RuntimeModulationSource::Macro4:
        case RuntimeModulationSource::Macro5:
            return performanceValues[
                static_cast<std::size_t> (route.source)
                - static_cast<std::size_t> (RuntimeModulationSource::Macro1)];
        case RuntimeModulationSource::Strike:
            return route.sourceTarget < values.strike.size()
                ? values.strike[route.sourceTarget] : 0.0F;
        case RuntimeModulationSource::Glide:
            bipolar = true;
            return route.sourceTarget < values.glide.size()
                ? values.glide[route.sourceTarget] : values.glideTracking;
        case RuntimeModulationSource::Slide:
            bipolar = values.slideBipolar;
            return route.sourceTarget < values.slide.size()
                ? values.slide[route.sourceTarget] : 0.0F;
        case RuntimeModulationSource::Press:
            return route.sourceTarget < values.press.size()
                ? values.press[route.sourceTarget] : 0.0F;
        case RuntimeModulationSource::Lift:
            return route.sourceTarget < values.lift.size()
                ? values.lift[route.sourceTarget] : 0.0F;
        case RuntimeModulationSource::Keytracking:
            if (config.keytracking == nullptr || route.sourceTarget >= 4)
                return 0.0F;
            return evaluateModulationCurve (
                config.keytracking[route.sourceTarget].curve,
                std::min ((static_cast<float> (values.note) + 0.0225F) / 127.0F, 1.0F));   // tropic: Studio's key place (fixes.py, "key tracking reads the key out of 127"), and a hair above it ("key tracking reads a hair above the key")
        case RuntimeModulationSource::Randomise:
            if (route.sourceTarget >= values.randomise.size())
                return 0.0F;
            bipolar = config.randomiseBipolar[route.sourceTarget];
            return bipolar ? 2.0F * values.randomise[route.sourceTarget] - 1.0F
                           : values.randomise[route.sourceTarget];
        case RuntimeModulationSource::MultiMod:
            if (route.sourceTarget >= values.multiMod.size())
                return 0.0F;
            bipolar = config.multiModBipolar != nullptr
                && config.multiModBipolar[route.sourceTarget];
            return values.multiMod[route.sourceTarget];
        case RuntimeModulationSource::FlipFlop:
            bipolar = config.flipFlopBipolar;
            return config.flipFlopBipolar
                ? (values.flipFlop ? 1.0F : -1.0F)
                : (values.flipFlop ? 1.0F : 0.0F);
        case RuntimeModulationSource::Envelope:
            return route.sourceTarget < values.envelopes.size()
                ? values.envelopes[route.sourceTarget] : 0.0F;
        case RuntimeModulationSource::Lfo:
            bipolar = route.sourceTarget < config.lfoBipolar.size()
                && config.lfoBipolar[route.sourceTarget];
            return route.sourceTarget < values.lfos.size()
                ? values.lfos[route.sourceTarget] : 0.0F;
        case RuntimeModulationSource::Math:
            return route.sourceTarget < values.maths.size()
                ? values.maths[route.sourceTarget] : 0.0F;
        default:
            return 0.0F;
        }
    }

    [[nodiscard]] float routedValue (
        const RuntimeModulationDestination destination,
        const std::size_t target,
        const std::size_t parameter,
        const VoiceModulationFrame& values,
        const float base,
        const float existingOffset = 0.0F,
        const float ampEnvelope = 0.0F) const noexcept
    {
        const auto index = routeCacheIndex (destination, parameter);
        if (index < routedTargets.size() && (routedTargets[index]
                >> std::min<std::size_t> (sourceSpecific (destination) ? config.noteModulationTarget : target, 31) & 1U) == 0)
            return base + existingOffset;
        return evaluateRoutedValue (
            destination, target, parameter, values, base, existingOffset, ampEnvelope);
    }

    [[nodiscard]] float evaluateRoutedValue (
        const RuntimeModulationDestination destination,
        const std::size_t target,
        const std::size_t parameter,
        const VoiceModulationFrame& values,
        const float base,
        const float existingOffset,
        const float ampEnvelope) const noexcept
    {
        const auto first = routeGroups.begin (destination);
        const auto last = routeGroups.end (destination);
        const auto slot = static_cast<std::size_t> (destination);
        const auto index = routeCacheIndex (destination, parameter);
        RuntimeRouteCache::Entry* cached = nullptr;
        std::uint64_t generation = 0;
        std::uint64_t frame = 0, boundary = 0, change = 0;
        std::size_t phase = 0;
        const bool dynamic = dynamicRoutes[slot] && ! ampRoutes[slot];
        if (values.active && routeVoice != nullptr && index < (*routeCache)[0].size())
        {
            const auto voice = static_cast<std::size_t> (routeVoice - voices.data());
            if (config.globalRouteCache != nullptr && ! sourceSpecific (destination)
                && ! ampRoutes[slot])
            {
                cached = &config.globalRouteCache->voices[voice][index];
                generation = config.globalRouteCache->change;
            }
            else if (! dynamicRoutes[slot])
            {
                cached = &(*routeCache)[voice][index];
                generation = routeGeneration;
            }
            else if (dynamic && config.globalRouteCache != nullptr)
                cached = &(*routeCache)[voice][index];
            if (cached != nullptr)
            {
                if (dynamic)
                {
                    frame = config.globalRouteCache->generation;
                    change = config.globalRouteCache->change;
                    const std::size_t interval = sampleEnvelopeRoutes[slot] ? 1 : controlInterval;
                    if (frame != phaseFrame)   // tropic (speed): the same for every value of a sample
                    {
                        phaseFrame = frame;
                        framePhase = static_cast<std::size_t> ((frame - 1) % controlInterval);
                    }
                    phase = interval == 1 ? 0 : framePhase;
                    boundary = frame - phase;
                    if (cached->frame == boundary && cached->change == change
                        && cached->base == base && cached->existing == existingOffset)
                        return controlFresh ? cached->result : cached->previous + (cached->result - cached->previous)
                            * (static_cast<float> (phase) * (interval == 1 ? 1.0F : controlScale));
                }
                else if (cached->generation == generation && cached->base == base
                         && cached->existing == existingOffset)
                    return cached->result;
            }
        }
        double additive = existingOffset;
        float scale = 1.0F;
        float minimum = -std::numeric_limits<float>::infinity();
        float maximum = std::numeric_limits<float>::infinity();
        // tropic: Studio's key tracking kinds (fixes.py, "key tracking's four kinds"): Scale and the limits work on the
        // depth of the other sources wired to this control, and with no other source they add as Add does
        bool keyOthers = existingOffset != 0.0F, keyShaping = false;
        // tropic: fixes.py, "Equator 1's levels": what is wired to a level adds up to how much of the level there is
        // (nothing wired: all of it), an LFO multiplies, the key scales or limits
        const bool share = config.legacyLevel && destination == RuntimeModulationDestination::SourceLevel;
        double shareSum = 0.0, shareScale = 1.0;
        bool shared = false;
        double keyAlone = 0.0, keyDepthMax = std::numeric_limits<double>::infinity(),
               keyDepthMin = -std::numeric_limits<double>::infinity();
        const auto wanted = sourceSpecific (destination) ? config.noteModulationTarget : target;
        for (std::size_t position = first; position < last; ++position)
        {
            if (! routeGroups.meets (position, wanted, parameter))   // tropic (speed): nothing below reads it
                continue;
            const auto& route = config.noteModulationRoutes[routeGroups.route (position)];
            if (route.destination != destination
                || (share && values.released && route.source >= RuntimeModulationSource::Strike   // tropic: a level lets go of the
                    && route.source <= RuntimeModulationSource::Lift))   // finger with the key; nothing else does (fixes.py, "Equator 1's key-up")
                continue;
            if (route.weight != 0.0F
                && route.target == (sourceSpecific (destination) ? config.noteModulationTarget : target)
                && route.parameter == parameter
                && ! (route.source == RuntimeModulationSource::Keytracking && config.keytracking != nullptr
                      && route.sourceTarget < 4 && config.keytracking[route.sourceTarget].mode != KeytrackingMode::Add))
                keyOthers = true;   // tropic: as above
            const bool ampInput =
                destination == RuntimeModulationDestination::AmpAttack
                || destination == RuntimeModulationDestination::AmpEnvelopeDecay
                || destination == RuntimeModulationDestination::AmpEnvelopeRelease
                || destination == RuntimeModulationDestination::AmpEnvelopeSustain
                || destination == RuntimeModulationDestination::AmpEnvelopeLevel
                || destination == RuntimeModulationDestination::AmpEnvelopePluckLevel
                || destination == RuntimeModulationDestination::AmpEnvelopePluckWidth;
            const bool macro = route.source >= RuntimeModulationSource::Macro1
                && route.source <= RuntimeModulationSource::Macro5;
            const bool gesture = route.source >= RuntimeModulationSource::Strike
                && route.source <= RuntimeModulationSource::Lift;
            const bool ampSource = route.source
                == RuntimeModulationSource::AmpEnvelope;
            if (! ampInput && ! macro && ! gesture && ! ampSource
                && route.source < RuntimeModulationSource::Keytracking)
                continue;
            // PresetProcessor applies these gesture routes through dedicated controls. Strike and Slide
            // lanes 2 to 4 move Filter 1 Cutoff here, so they do not replace the lane 1 route.
            if ((destination == RuntimeModulationDestination::Filter1Cutoff
                 && (route.source == RuntimeModulationSource::Slide
                     || route.source == RuntimeModulationSource::Strike)
                 && route.sourceTarget == 0)
                || ((destination == RuntimeModulationDestination::WavetablePosition
                     || destination == RuntimeModulationDestination::GranularTilt)
                    && route.source == RuntimeModulationSource::Strike))
                continue;
            if (destination == RuntimeModulationDestination::AmpEnvelopeLevel
                && route.source == RuntimeModulationSource::Strike
                && route.sourceTarget == 0
                && config.mpe.strikeAmpEnvelopeRouted)
                continue;
            if (destination == RuntimeModulationDestination::SourceCoarse
                && route.source == RuntimeModulationSource::Glide
                && (route.sourceTarget == 4 || config.legacyLevel)   // tropic: fixes.py, "Equator 1's bend"
                && config.mpe.glidePitchRouted)
                continue;
            if (route.target != (sourceSpecific (destination)
                    ? config.noteModulationTarget : target)
                || route.parameter != parameter)
                continue;
            bool bipolar = false;
            const auto source = noteSourceValue (route, values, ampEnvelope, bipolar);
            auto value = route.macro.active
                ? route.macro.offset (route.curve, route.weight, source)
                : bipolar
                ? evaluateBipolarModulationRoute (route.curve, route.weight, source)
                : evaluateModulationRoute (route.curve, route.weight, source);
            if (destination == RuntimeModulationDestination::SourceCoarse && route.macro.active)
                value *= route.macro.scale * config.mpePitchBendRange;
            if (share && (route.source != RuntimeModulationSource::Keytracking || config.keytracking == nullptr
                          || route.sourceTarget >= 4 || config.keytracking[route.sourceTarget].mode == KeytrackingMode::Add))
            {
                if (route.source == RuntimeModulationSource::Lfo)
                    shareScale *= std::max (0.0, static_cast<double> (route.weight > 0.0F ? value : 1.0F + value));
                else
                {
                    shareSum += value;
                    shared = true;
                }
                continue;
            }
            if (route.source == RuntimeModulationSource::Keytracking
                && config.keytracking != nullptr && route.sourceTarget < 4)
            {
                switch (config.keytracking[route.sourceTarget].mode)
                {
                case KeytrackingMode::Scale:   // tropic: as above
                    scale *= value;
                    keyAlone += value;
                    keyShaping = true;
                    break;
                case KeytrackingMode::LimitMax:
                    keyDepthMax = std::min (keyDepthMax, static_cast<double> (value));
                    keyAlone += value;
                    keyShaping = true;
                    break;
                case KeytrackingMode::LimitMin:
                    keyDepthMin = std::max (keyDepthMin, static_cast<double> (value));
                    keyAlone += value;
                    keyShaping = true;
                    break;
                case KeytrackingMode::Add:
                    additive += value;
                    break;
                }
            }
            else
                additive += value;
        }
        if (share)
        {
            const auto part = std::max (std::min (shared ? shareSum : 1.0, keyDepthMax), std::max (keyDepthMin, 0.0));
            additive = static_cast<double> (base) * (part * shareScale * scale - 1.0);
            scale = 1.0F;
        }
        else if (keyShaping && ! keyOthers)   // tropic: as above
        {
            additive += keyAlone;
            scale = 1.0F;
        }
        else if (keyShaping)
            additive = std::min (std::max (additive, keyDepthMin), std::max (keyDepthMax, keyDepthMin));
        const auto result = static_cast<double> (base) + additive * scale;
        const auto limited = std::clamp (static_cast<float> (result), minimum, maximum);
        if (cached != nullptr)
        {
            if (dynamic)
            {
                const auto previous = cached->frame != 0 && cached->change == change
                    && phase == 0 && cached->base == base && cached->existing == existingOffset
                    ? cached->result : limited;
                *cached = {0, boundary, change, base, existingOffset, limited, previous};
                return controlFresh ? limited : previous;
            }
            *cached = {generation, 0, 0, base, existingOffset, limited, 0.0F};
        }
        return limited;
    }

    // tropic: what Lift alone adds to the amp envelope's level (fixes.py, "Equator 1's lift")
    float ampLiftLevel (const VoiceModulationFrame& values) const noexcept
    {
        constexpr auto destination = RuntimeModulationDestination::AmpEnvelopeLevel;
        float offset = 0.0F;
        for (auto position = routeGroups.begin (destination); position < routeGroups.end (destination); ++position)
        {
            const auto& route = config.noteModulationRoutes[routeGroups.route (position)];
            bool bipolar = false;
            if (route.destination == destination && route.source == RuntimeModulationSource::Lift
                && route.target == (sourceSpecific (destination) ? config.noteModulationTarget : 0))
                offset += evaluateModulationRoute (route.curve, route.weight, noteSourceValue (route, values, 0.0F, bipolar));
        }
        return offset;
    }

    void updateAmpEnvelopeTargets (
        Voice& voice, const VoiceModulationFrame& values) noexcept
    {
        const auto normalizedAttack = std::clamp (
            routedValue (RuntimeModulationDestination::AmpAttack, 0, 0,
                         values, config.normalizedAttack),
            0.0F, 1.0F);
        const auto attackSeconds = config.envelopeSync
            ? static_cast<float> (syncedEnvelopeSeconds (
                normalizedAttack, currentTempoBpm))
            : static_cast<float> (0.0001 + (config.longestEnvelopeSeconds - 0.0001)
                * normalizedAttack * normalizedAttack);
        if (voice.ampAttackSeconds != attackSeconds
            && voice.envelopeStage == EnvelopeStage::Attack)
        {
            const auto progress = voice.attackSamples > 0.0
                ? std::max (0.0, voice.attackPosition) / voice.attackSamples
                : 1.0;
            voice.ampAttackSeconds = attackSeconds;
            voice.attackSamples = attackDuration (voice);
            if (voice.attackPosition >= 0.0)
                voice.attackPosition = config.legacyLevel ? std::min (voice.attackPosition, voice.attackSamples)
                    : std::clamp (progress, 0.0, 1.0)   // tropic: the time spent stays (fixes.py, "Equator 1's moved envelopes")
                    * voice.attackSamples;
            voice.envelope = attackLevel (voice);
        }
        else
            voice.ampAttackSeconds = attackSeconds;
        // tropic: whether an attack is shorter than a step counts what is wired to it, not the knob alone (fixes.py,
        // "Equator 1's note starts")
        if (config.legacyLevel && config.ampAttackRouted && ! voice.ampDecayInitialized)
        {
            const bool atTop = voice.envelopeStage == EnvelopeStage::Decay && voice.decayPosition < 0.0;
            if (atTop && attackSeconds >= legacyStepSeconds)
            {
                voice.envelopeStage = EnvelopeStage::Attack;
                voice.attackPosition = 0.0;
                voice.attackSamples = attackDuration (voice);
                voice.decayPosition = 0.0;
                voice.envelope = attackLevel (voice);
            }
            else if (voice.envelopeStage == EnvelopeStage::Attack && attackSeconds < legacyStepSeconds)
            {
                voice.envelopeStage = EnvelopeStage::Decay;
                voice.envelope = 1.0;
                voice.decaySamples = std::max (1.0, voice.decaySamples);
                voice.decayPosition = -legacyStepSeconds * sampleRate;
            }
        }

        const auto normalizedDecay = std::clamp (
            routedValue (RuntimeModulationDestination::AmpEnvelopeDecay, 0, 0,
                         values, config.normalizedDecay), 0.0F, 1.0F);
        const auto decaySeconds = ! config.ampDecayRouted ? config.decaySeconds
            : config.envelopeSync
            ? syncedEnvelopeSeconds (normalizedDecay, currentTempoBpm)
            : 0.0001 + (config.longestEnvelopeSeconds - 0.0001) * static_cast<double> (normalizedDecay) * normalizedDecay;
        if (voice.ampDecaySeconds != decaySeconds && voice.envelopeStage == EnvelopeStage::Decay)
        {
            const auto progress = voice.decaySamples > 0.0
                ? std::max (0.0, voice.decayPosition) / voice.decaySamples : 1.0;
            voice.ampDecaySeconds = decaySeconds;
            voice.decaySamples = decayDuration (voice);
            if (voice.decayPosition >= 0.0)
                voice.decayPosition = config.legacyLevel ? std::min (voice.decayPosition, voice.decaySamples)   // tropic: as above
                    : std::clamp (progress, 0.0, 1.0) * voice.decaySamples;
            voice.envelope = voice.decaySamples > 0.0 ? decayLevel (voice) : voice.sustainLevel;
        }
        else
        {
            if (voice.ampDecaySeconds != decaySeconds)
            {
                if (voice.envelopeStage == EnvelopeStage::Sustain && voice.gate
                    && ! voice.ampDecayInitialized && voice.decaySamples == 0.0
                    && decaySeconds > 0.0)
                {
                    voice.envelopeStage = EnvelopeStage::Decay;
                    voice.decayPosition = 0.0;
                    voice.envelope = 1.0;
                }
                voice.ampDecaySeconds = decaySeconds;
                if (voice.envelopeStage == EnvelopeStage::Attack
                    || voice.envelopeStage == EnvelopeStage::Decay)
                    voice.decaySamples = decayDuration (voice);
            }
        }
        voice.ampDecayInitialized = true;

        const auto normalizedRelease = std::clamp (
            routedValue (RuntimeModulationDestination::AmpEnvelopeRelease, 0, 0,
                         values, config.normalizedRelease),
            0.0F, 1.0F);
        const auto releaseSeconds = 0.005 + (config.longestEnvelopeSeconds - 0.005)
            * static_cast<double> (normalizedRelease)
            * static_cast<double> (normalizedRelease);
        if (voice.ampReleaseSeconds != releaseSeconds
            && voice.envelopeStage == EnvelopeStage::Release
            && ! (config.legacyLevel && voice.releasePosition >= voice.releaseSamples))
        {
            const auto progress = voice.releaseSamples > 0.0
                ? std::max (0.0, voice.releasePosition) / voice.releaseSamples
                : 1.0;
            voice.ampReleaseSeconds = releaseSeconds;
            voice.releaseSamples = releaseDuration (voice);
            if (voice.releasePosition >= 0.0)
                voice.releasePosition = std::clamp (progress, 0.0, 1.0)
                    * voice.releaseSamples;
            voice.envelope = releaseLevel (voice);
        }
        else
            voice.ampReleaseSeconds = releaseSeconds;

        voice.ampPluckLevel = std::clamp (
            routedValue (RuntimeModulationDestination::AmpEnvelopePluckLevel, 0, 0,
                         values, config.pluckLevel), 0.0F, 1.0F);
        const auto normalizedPluckWidth = std::clamp (
            routedValue (RuntimeModulationDestination::AmpEnvelopePluckWidth, 0, 0,
                         values, config.normalizedPluckWidth), 0.0F, 1.0F);
        const auto pluckWidth = config.ampPluckWidthRouted ? 0.0001 + 1.9999
            * static_cast<double> (normalizedPluckWidth) * normalizedPluckWidth
            : static_cast<double> (config.pluckWidthSeconds);
        if (voice.ampPluckWidthSeconds != pluckWidth && voice.envelopeStage == EnvelopeStage::Pluck)
        {
            const auto progress = voice.pluckSamples > 0.0
                ? std::max (0.0, voice.pluckPosition) / voice.pluckSamples : 1.0;
            voice.ampPluckWidthSeconds = pluckWidth;
            voice.pluckSamples = pluckDuration (voice);
            voice.pluckPosition = std::clamp (progress, 0.0, 1.0) * voice.pluckSamples;
        }
        else
            voice.ampPluckWidthSeconds = pluckWidth;
        if (voice.envelopeStage == EnvelopeStage::Pluck)
            voice.envelope = pluckLevel (voice);

        if (voice.gate && voice.envelopeStage != EnvelopeStage::Release
            && voice.envelopeStage != EnvelopeStage::Pluck)
        {
            const auto sustain = routedValue (RuntimeModulationDestination::AmpEnvelopeSustain, 0, 0, values, config.sustainLevel);
            voice.sustainWire = sustain - config.sustainLevel;
            voice.sustainLevel = config.legacyLevel && voice.envelopeRepeat == EnvelopeRepeat::AdAdr ? 0.0   // tropic: as above
                : std::clamp (sustain, 0.0F, 1.0F);
            if (voice.envelopeStage == EnvelopeStage::Decay)
                voice.envelope = decayLevel (voice);
            else if (voice.envelopeStage == EnvelopeStage::Sustain)
                voice.envelope = voice.sustainLevel;
        }
    }

    // tropic (control): every value the voice's modulation sets, in one fixed order (67 floats)
    template <typename Visit>
    static void controlFields (Voice& v, Visit&& visit) noexcept
    {
        visit (v.sourceOffset); visit (v.coarseValue); visit (v.fineValue); visit (v.pan);
        visit (v.wavetablePulseWidth); visit (v.wavetableDetune); visit (v.noiseWidth); visit (v.noiseDensity);
        visit (v.granularRate); visit (v.granularSize); visit (v.granularPosition); visit (v.granularPitchRandom);
        visit (v.granularScanRate); visit (v.granularShape); visit (v.granularStartRandom);
        visit (v.granularStereoWidth); visit (v.granularSamplerIndex); visit (v.granularDirection);
        visit (v.ampEnvelopeOffset); visit (v.normalizedLevelOffset);
        visit (v.sourceFilterOffset); visit (v.sourceFilterResonance); visit (v.sourceFilterDrive);
        visit (v.sourceFilterCombDelay); visit (v.sourceFilterCombMix); visit (v.sourceFilterCombFeedback);
        visit (v.sourceFilterWaveshaperBias); visit (v.sourceFilterWaveshaperLevel);
        visit (v.sourceFilterToneHpf); visit (v.sourceFilterToneLpf); visit (v.symmetry);
        for (auto& filter : v.filterOffsets) for (auto& x : filter) visit (x);
        for (auto& x : v.outputValues) visit (x);
        for (auto& x : v.sourceSendValues) visit (x);
        for (auto& filter : v.filterSendValues) for (auto& x : filter) visit (x);
        for (auto& x : v.fmAmounts) visit (x);
    }

    void updateWavetableModulation (
        Voice& voice, const VoiceModulationFrame& values, float ampEnvelope = 0.0F) const noexcept
    {
        const auto control = [&] (RuntimeModulationDestination dest, float base, float low = 0.0F)
        {
            return std::clamp (routedValue (dest, 0, 0, values, base, 0.0F, ampEnvelope), low, 1.0F);
        };
        using Dest = RuntimeModulationDestination;
        voice.symmetry = control (Dest::WavetableSymmetry, config.wavetableSymmetry, -1.0F);
        const auto unison = control (Dest::WavetableUnison, config.normalizedUnison);
        voice.wavetableDetune = control (Dest::WavetableDetune, config.wavetableDetune);
        tuneOscillators (voice, 1 + static_cast<int> (std::round (4.0F * unison)),
            voice.wavetableDetune,
            unisonSpread (control (Dest::WavetableStereoSpread, config.wavetableStereoSpread)));
    }

    // tropic: worked out here and now, past the line between two points of the control grid, which is up to twenty samples late
    // (fixes.py, "grains: settings in steps")
    void readGrainSettings (Voice& voice, const VoiceModulationFrame& values, float ampLevel) noexcept
    {
        using Dest = RuntimeModulationDestination;
        auto* const caching = std::exchange (routeVoice, nullptr);
        auto ahead = values;
        ahead.multiMod = values.multiModAhead;   // tropic: (fixes.py, "grains read a Multi-mod a step ahead")
        ahead.envelopes = values.envelopesAhead;   // tropic: (fixes.py, "a new grain reads the end of a step")
        if (! config.legacyLevel)
            ahead.lfos = values.lfosNow;   // tropic: (fixes.py, "an LFO goes in steps")
        const auto read = [&] (Dest destination, float base)
        {
            return std::clamp (routedValue (destination, 0, 0, ahead, base, 0.0F, ampLevel), 0.0F, 1.0F);
        };
        voice.grainSettings = {read (Dest::GranularSize, config.performance.normalizedSize),
                               read (Dest::GranularPosition, config.grainPosition),
                               read (Dest::GranularPitchRandom, config.grainRandomDepth),
                               read (Dest::GranularStartRandom, config.grainStartRandomDepth),
                               read (Dest::GranularDirection, 1.0F - config.grainReverseChance),
                               read (Dest::GranularSamplerIndex, config.granularSamplerIndex),
                               read (Dest::GranularRate, config.performance.normalizedRate)};   // tropic: (fixes.py, "the grain clock goes in steps")
        // tropic: as worked out at the last point of the grid, where the line is still going (fixes.py, "a grain glides to its
        // pitch")
        voice.grainStep = voice.controlSampleTo;
        // tropic: with a Multi-mod on the pitch where its step goes (fixes.py, "a grain's pitch reads where a Multi-mod is going")
        // and an LFO where it is, not on its line (fixes.py, "an LFO goes in steps")
        if (values.multiModNext != values.multiMod || (! config.legacyLevel && values.lfosNow != values.lfos))
        {
            auto next = values;
            next.multiMod = values.multiModNext;
            if (! config.legacyLevel)
                next.lfos = values.lfosNow;
            const auto at = [&] (Dest destination, float base, float limit)
            {
                return static_cast<double> (std::clamp (routedValue (destination, 0, 0, next, base, 0.0F, ampLevel), -limit, limit));
            };
            const auto key = 48.0 * at (Dest::SourceCoarse, config.coarseValue, coarseLimit())
                - static_cast<double> (std::round (48.0 * static_cast<double> (config.coarseValue)))
                + 0.99 * (at (Dest::SourceFine, config.fineValue, fineLimit()) - static_cast<double> (config.fineValue));
            if (key != voice.controlSampleKey)   // as updateVoicePitch had it
                voice.grainStep *= std::exp2 ((key - voice.controlSampleKey) / 12.0);
        }
        routeVoice = caching;
    }

    // tropic: where each filter's cutoff goes in the step that begins, and where a note's first step comes from: without
    // envelopes and LFOs, while what is wired to a touch is there at once (fixes.py, "a cutoff goes in straight lines of Hz")
    void readCutoffs (Voice& voice, const VoiceModulationFrame& values, const SourceOutputModulation& modulation,
                      SourceVoiceFrame& out) noexcept
    {
        auto* const caching = std::exchange (routeVoice, nullptr);
        const auto touch = modulation.filter1Cutoff.offset (voice.strikeValue, 0.0F)
            + (config.mpeSlideRelative && modulation.slideCutoff.weight != 0.0F   // both ways, as every other slide route
                ? evaluateBipolarModulationRoute (modulation.slideCutoff.curve, modulation.slideCutoff.weight, out.slide)
                : modulation.slideCutoff.offset (out.slide));
        const auto read = [&] (const VoiceModulationFrame& frame, const float level)
        {
            return std::pair<std::array<float, 2>, std::array<float, 2>> {
                {routedValue (RuntimeModulationDestination::Filter1Cutoff, 0, 0, frame, 0.0F, 0.0F, level) + touch,
                 routedValue (RuntimeModulationDestination::Filter2Cutoff, 1, 0, frame, 0.0F, 0.0F, level)},
                {routedValue (RuntimeModulationDestination::Filter1Resonance, 0, 0, frame, 0.0F, 0.0F, level),   // (fixes.py, "a resonance goes in straight lines")
                 routedValue (RuntimeModulationDestination::Filter2Resonance, 1, 0, frame, 0.0F, 0.0F, level)}};
        };
        auto ahead = values;
        ahead.envelopes = values.envelopesAhead;
        ahead.lfos = values.lfosAhead;
        ahead.maths = values.mathsAhead;
        ahead.multiMod = values.multiModEnd;
        ahead.glide = values.touchesAhead[0];
        ahead.slide = values.touchesAhead[1];
        ahead.press = values.touchesAhead[2];
        ahead.glideTracking = values.glideAhead;
        const bool first = ! std::exchange (voice.cutoffsRead, true);
        std::tie (out.cutoffOffsets, out.resonanceEnds) = read (ahead, static_cast<float> ((stepsEnvelope (voice) ? voice.envelopeTo : voice.envelope)
            * ampEnvelopeLevel (voice)));
        if (first)
        {
            ahead.envelopes = {};
            ahead.lfos = {};
            ahead.multiMod = values.multiMod;
            ahead.glide = values.glide;
            ahead.slide = values.slide;
            ahead.press = values.press;
            ahead.glideTracking = values.glideTracking;
            std::tie (out.cutoffStarts, out.resonanceStarts) = read (ahead, 0.0F);
        }
        else
            std::tie (out.cutoffStarts, out.resonanceStarts) = std::tie (out.cutoffOffsets, out.resonanceEnds);
        routeVoice = caching;
    }

    void updateNoteModulation (
        Voice& voice, const VoiceModulationFrame& values,
        const SourceOutputModulation& outputModulation) noexcept
    {
        voice.sourceOffset = 0.0F;
        voice.sourceFilterOffset = 0.0F;
        voice.sourceFilterResonance = 0.0F;
        voice.sourceFilterDrive = 0.0F;
        voice.sourceFilterCombDelay = 0.0F;
        voice.sourceFilterCombMix = 0.0F;
        voice.sourceFilterCombFeedback = 0.0F;
        voice.sourceFilterWaveshaperBias = 0.0F;
        voice.sourceFilterWaveshaperLevel = 0.0F;
        voice.sourceFilterToneHpf = 0.0F;
        voice.sourceFilterToneLpf = 0.0F;
        voice.filterOffsets = {};
        voice.outputValues = {};
        voice.sourceSendValues = {};
        voice.filterSendValues = {};
        voice.coarseValue = config.coarseValue;
        voice.fineValue = config.fineValue;
        voice.pan = config.pan;
        voice.wavetablePulseWidth = config.wavetablePulseWidth;
        voice.wavetableDetune = config.wavetableDetune;
        voice.granularRate = config.performance.normalizedRate;
        voice.granularSize = config.performance.normalizedSize;
        voice.granularPosition = config.grainPosition;
        voice.granularPitchRandom = config.grainRandomDepth;
        voice.granularScanRate = config.grainScanRate;
        voice.granularShape = config.grainShape;
        voice.granularStartRandom = config.grainStartRandomDepth;
        voice.granularStereoWidth = config.grainWidth;
        voice.granularSamplerIndex = config.granularSamplerIndex;
        voice.granularDirection = 1.0F - config.grainReverseChance;
        voice.sampleStartOffset = config.sampleStartOffset;
        const auto holdsAmpLevel = config.legacyLevel && ! voice.gate;   // tropic: a key-up holds it where it is (fixes.py, "Equator 1's key-up")
        if (! holdsAmpLevel)
            voice.ampEnvelopeOffset = 0.0F;
        voice.normalizedLevelOffset = 0.0F;
        if (! values.active)
            return;
        if (config.legacyLevel && values.released)   // tropic: fixes.py, "how long an Equator 1 voice lives"
            for (std::size_t lane = 0; lane < config.legacyTailLanes.size(); ++lane)
                if (config.legacyTailLanes[lane] && values.envelopes[lane] > 0.0F)
                    voice.legacyTail = std::max (voice.legacyTail, 0.02 * sampleRate);

        voice.fineValue = std::clamp (
            routedValue (RuntimeModulationDestination::SourceFine, 0, 0,
                         values, config.fineValue),
            -fineLimit(), fineLimit());
        voice.pan = std::clamp (
            routedValue (RuntimeModulationDestination::SourcePan, 0, 0,
                         values, config.pan),
            -1.0F, 1.0F);
        voice.coarseValue = std::clamp (
            routedValue (RuntimeModulationDestination::SourceCoarse, 0, 0,
                         values, config.coarseValue),
            -coarseLimit(), coarseLimit());
        if (config.source == SourceType::WavetableAsset && movingUnison)
            updateWavetableModulation (voice, values);
        updateVoicePitch (voice);

        const auto baseLevel = config.performance.normalizedLevel;
        voice.normalizedLevelOffset =
            std::clamp (routedValue (RuntimeModulationDestination::SourceLevel,
                                     0, 0, values, baseLevel), 0.0F, 1.0F) - baseLevel;
        updateAmpEnvelopeTargets (voice, values);
        const auto strikeLevel = config.mpe.strikeAmpEnvelopeRouted
            ? evaluateModulationCurve (
                config.mpe.strikeAmpEnvelope, voice.strikeValue)
                * config.mpe.strikeAmpEnvelopeWeight
            : 0.0F;
        const auto ampTop = config.envelopeLevel + strikeLevel;
        if (! holdsAmpLevel)
        {
            const auto routed = routedValue (RuntimeModulationDestination::AmpEnvelopeLevel,
                                             0, 0, values, config.envelopeLevel, strikeLevel);
            // tropic: while its Level knob comes in, it stops at the top only after adding (fixes.py, "a note's envelopes
            // fade in", "Equator 1's note starts")
            voice.ampEnvelopeOffset = routed - config.envelopeLevel - strikeLevel;
        }
        else if (voice.ampLiftOffset == 0.0F)
            voice.ampEnvelopeOffset = std::clamp (ampTop + voice.ampEnvelopeOffset, 0.0F, 1.0F) - ampTop;
        if (config.legacyLevel)   // tropic: Lift comes with the key-up and moves the level held there (fixes.py, "Equator 1's lift")
        {
            const auto lift = ampLiftLevel (values);
            if (holdsAmpLevel)
                voice.ampEnvelopeOffset += lift - voice.ampLiftOffset;
            voice.ampLiftOffset = lift;
        }
        voice.sourceFilterOffset =
            routedValue (RuntimeModulationDestination::SourceFilterCutoff,
                         0, 0, values, 0.0F);
        voice.sourceFilterResonance =
            routedValue (RuntimeModulationDestination::SourceFilterResonance,
                         0, 0, values, 0.0F);
        voice.sourceFilterDrive =
            routedValue (RuntimeModulationDestination::SourceFilterDrive,
                         0, 0, values, 0.0F);
        voice.sourceFilterCombDelay =
            routedValue (RuntimeModulationDestination::SourceFilterCombDelay,
                         0, 0, values, 0.0F);
        voice.sourceFilterCombMix =
            routedValue (RuntimeModulationDestination::SourceFilterCombMix,
                         0, 0, values, 0.0F);
        voice.sourceFilterCombFeedback =
            routedValue (RuntimeModulationDestination::SourceFilterCombFeedback,
                         0, 0, values, 0.0F);
        voice.sourceFilterWaveshaperBias =
            routedValue (RuntimeModulationDestination::SourceFilterWaveshaperBias,
                         0, 0, values, 0.0F);
        voice.sourceFilterWaveshaperLevel =
            routedValue (RuntimeModulationDestination::SourceFilterWaveshaperLevel,
                         0, 0, values, 0.0F);
        voice.sourceFilterToneHpf =
            routedValue (RuntimeModulationDestination::SourceFilterToneHpf,
                         0, 0, values, 0.0F);
        voice.sourceFilterToneLpf =
            routedValue (RuntimeModulationDestination::SourceFilterToneLpf,
                         0, 0, values, 0.0F);
        if (config.source == SourceType::Sampler)
        {
            voice.sampleStartOffset = std::clamp (
                routedValue (
                    RuntimeModulationDestination::SourceSampleStartOffset,
                    0, 0, values, config.sampleStartOffset),
                0.0F, 1.0F);
            if (! voice.sampleStartApplied && voice.sample != nullptr)
            {
                voice.samplePosition =
                    static_cast<double> (voice.sample->start)
                    + voice.sampleStartOffset
                        * static_cast<double> (
                            voice.sample->end - voice.sample->start - 1);
                voice.sampleStartApplied = true;
            }
        }
        for (std::size_t filter = 0; filter < voice.filterOffsets.size(); ++filter)
            for (std::size_t control = 1; control < voice.filterOffsets[filter].size(); ++control)
                voice.filterOffsets[filter][control] = routedValue (
                    sharedFilterDestination (filter, control), filter, 0, values, 0.0F);

        if (config.source == SourceType::WavetableAsset)
        {
            voice.wavetablePulseWidth = std::clamp (
                routedValue (
                    RuntimeModulationDestination::WavetablePulseWidth,
                    0, 0, values, config.wavetablePulseWidth),
                0.0F, 1.0F);
            voice.sourceOffset = routedValue (
                RuntimeModulationDestination::WavetablePosition, 0, 0,
                values, config.wavetablePosition) - config.wavetablePosition;
        }
        else if (config.source == SourceType::Granular)
        {
            // tropic: a grain source hears an LFO where it is, not on its line (fixes.py, "an LFO goes in steps")
            VoiceModulationFrame live;
            const bool lines = ! config.legacyLevel && values.lfosNow != values.lfos;
            if (lines)
            {
                live = values;
                live.lfos = values.lfosNow;
            }
            const auto& heard = lines ? live : values;
            auto* const cache = routeVoice;
            if (lines)
                routeVoice = nullptr;
            voice.sourceOffset = routedValue (
                RuntimeModulationDestination::GranularTilt, 0, 0,
                heard, config.grainTilt) - config.grainTilt;
            voice.granularRate = std::clamp (
                routedValue (RuntimeModulationDestination::GranularRate, 0, 0,
                             heard, config.performance.normalizedRate),
                0.0F, 1.0F);
            voice.granularSize = std::clamp (
                routedValue (RuntimeModulationDestination::GranularSize, 0, 0,
                             heard, config.performance.normalizedSize),
                0.0F, 1.0F);
            voice.granularPosition = std::clamp (
                routedValue (RuntimeModulationDestination::GranularPosition, 0, 0,
                             heard, config.grainPosition),
                0.0F, 1.0F);
            voice.granularPitchRandom = std::clamp (
                routedValue (RuntimeModulationDestination::GranularPitchRandom, 0, 0,
                             heard, config.grainRandomDepth),
                0.0F, 1.0F);
            voice.granularScanRate = std::clamp (
                routedValue (RuntimeModulationDestination::GranularScanRate, 0, 0,
                             heard, config.grainScanRate),
                0.0F, 1.0F);
            voice.granularShape = std::clamp (
                routedValue (RuntimeModulationDestination::GranularShape,
                             0, 0, heard, config.grainShape),
                0.0F, 1.0F);
            voice.granularStartRandom = std::clamp (
                routedValue (RuntimeModulationDestination::GranularStartRandom,
                             0, 0, heard, config.grainStartRandomDepth),
                0.0F, 1.0F);
            voice.granularStereoWidth = std::clamp (
                routedValue (RuntimeModulationDestination::GranularStereoWidth,
                             0, 0, heard, config.grainWidth),
                0.0F, 1.0F);
            voice.granularSamplerIndex = std::clamp (
                routedValue (RuntimeModulationDestination::GranularSamplerIndex,
                             0, 0, heard, config.granularSamplerIndex),
                0.0F, 1.0F);
            voice.granularDirection = std::clamp (
                routedValue (
                    RuntimeModulationDestination::GranularDirection,
                    0, 0, heard, 1.0F - config.grainReverseChance),
                0.0F, 1.0F);
            routeVoice = cache;
        }

        for (std::size_t send = 0; send < voice.sourceSendValues.size(); ++send)
            voice.sourceSendValues[send] = routedValue (
                RuntimeModulationDestination::SourceSend, 0, send,
                values, config.sourceSendValues[send]) - config.sourceSendValues[send];
        for (std::size_t filter = 0; filter < voice.filterSendValues.size(); ++filter)
            for (std::size_t send = 0; send < voice.filterSendValues[filter].size(); ++send)
            {
                const auto destination = filter == 0 ? RuntimeModulationDestination::Filter1Send
                                                     : RuntimeModulationDestination::Filter2Send;
                voice.filterSendValues[filter][send] = routedValue (
                    destination, filter, send, values, config.filterSendValues[filter][send])
                    - config.filterSendValues[filter][send];
            }
        for (std::size_t output = 0; output < voice.outputValues.size(); ++output)
        {
            voice.outputValues[output] = routedValue (
                static_cast<RuntimeModulationDestination> (output), 0, 0,
                values, outputModulation.normalizedBases[output])
                - outputModulation.normalizedBases[output];
            // tropic: (fixes.py, "key tracking's four kinds, on the outputs")
            voice.outputKeyShaped[output] = false;
            voice.outputKeyScale[output] = 1.0F;
            voice.outputKeyMin[output] = -1.0e30F;
            voice.outputKeyMax[output] = 1.0e30F;
            const auto destination = static_cast<RuntimeModulationDestination> (output);
            if (config.keytracking == nullptr || ! outputModulation.routed[output])
                continue;
            for (auto position = routeGroups.begin (destination); position < routeGroups.end (destination); ++position)
            {
                const auto& route = config.noteModulationRoutes[routeGroups.route (position)];
                if (route.destination != destination || route.source != RuntimeModulationSource::Keytracking
                    || route.sourceTarget >= 4 || route.weight == 0.0F
                    || route.target != (sourceSpecific (destination) ? config.noteModulationTarget : 0)
                    || route.parameter != 0)
                    continue;
                const auto mode = config.keytracking[route.sourceTarget].mode;
                if (mode == KeytrackingMode::Add)
                    continue;
                bool bipolar = false;
                const auto source = noteSourceValue (route, values, 0.0F, bipolar);
                const auto value = bipolar ? evaluateBipolarModulationRoute (route.curve, route.weight, source)
                                           : evaluateModulationRoute (route.curve, route.weight, source);
                voice.outputKeyShaped[output] = true;
                if (mode == KeytrackingMode::Scale)
                    voice.outputKeyScale[output] *= value;
                else if (mode == KeytrackingMode::LimitMax)
                    voice.outputKeyMax[output] = std::min (voice.outputKeyMax[output], value);
                else
                    voice.outputKeyMin[output] = std::max (voice.outputKeyMin[output], value);
            }
        }
    }

    [[nodiscard]] float ampEnvelopeLevel (const Voice& voice, const float share = 1.0F) const noexcept
    {
        // tropic: the first note a voice ever plays brings Equator 1's Level knob in over four steps; what is wired to it is
        // there at once, and so is everything when the voice has played before (fixes.py, "Equator 1's note starts")
        auto level = share * config.envelopeLevel;
        if (config.legacyLevel && voice.legacyFirst && voice.legacySeconds < 3.0 * legacyStepSeconds)
            level *= 0.25F * static_cast<float> (1 + static_cast<int> (voice.legacySeconds * 441.0 + 1.0e-6));
        if (config.mpe.strikeAmpEnvelopeRouted)
            level += evaluateModulationCurve (
                config.mpe.strikeAmpEnvelope, voice.strikeValue)
                * config.mpe.strikeAmpEnvelopeWeight;
        level += voice.ampEnvelopeOffset;
        return std::clamp (level, 0.0F, 1.0F);
    }

    [[nodiscard]] double advanceEnvelope (Voice& voice) const noexcept
    {
        double output = voice.envelope;
        // tropic: a key-up lets the line it is on run out, and the one after it, before the release
        const bool runsOut = stepsEnvelope (voice) && voice.envelopeStage == EnvelopeStage::Release && voice.releasePosition < 0.0;
        if (runsOut || (voice.routedEnvelope && voice.envelopeStage != EnvelopeStage::Pluck
            && voice.envelopeStage != EnvelopeStage::Release))
        {
            if (! config.legacyLevel)
            {
                stepEnvelope (voice);
                output = voice.envelopeOut;
            }
            if (++voice.envelopeStepPosition >= routedEnvelopeStep)
                voice.envelopeStepPosition = 0.0;
        }
        else
        {
            voice.envelopeOut = output;
            voice.envelopeRise = 1.0F;
        }
        if (voice.envelopeStage == EnvelopeStage::Pluck)
        {
            voice.pluckPosition += 1.0;
            if (voice.pluckPosition >= voice.pluckSamples)
            {
                voice.envelope = voice.pluckStartEnvelope;
                beginRelease (voice);
            }
            else
                voice.envelope = pluckLevel (voice);
        }
        else if (voice.envelopeStage == EnvelopeStage::Release)
        {
            voice.releasePosition += 1.0;
            voice.legacyTail -= 1.0;
            if (runsOut && voice.releasePosition >= 0.0)
                voice.releaseStartEnvelope = voice.envelopeTo;
            if (voice.releasePosition >= voice.releaseSamples
                && (voice.legacyTail > 0.0 || legacyRings (voice)))   // tropic: its tail, and its last step runs out
                voice.envelope = 0.0;
            else if (voice.releasePosition >= voice.releaseSamples)
            {
                voice.active = false;
                voice.envelope = 0.0;
            }
            else
            {
                voice.envelope = releaseLevel (voice);
            }
        }
        else if (voice.envelopeStage == EnvelopeStage::Attack)
        {
            voice.attackPosition += 1.0;
            if (voice.attackPosition >= voice.attackSamples)
            {
                voice.envelope = 1.0;
                voice.envelopeStage = voice.decaySamples > 0.0
                    ? EnvelopeStage::Decay : afterDecayStage (voice);
                voice.attackPosition = 0.0;
                voice.decayPosition = config.legacyLevel   // tropic: Equator 1's steps; its loop has no such wait
                    ? (voice.envelopeRepeat == EnvelopeRepeat::AdAdr ? 0.0 : -legacyStepSeconds * sampleRate)
                    : 0.0;
                if (voice.envelopeStage == EnvelopeStage::Attack)
                    restartAttack (voice);
                else if (voice.envelopeStage == EnvelopeStage::Release)
                {
                    beginRelease (voice);
                    return output;
                }
            }
            else
                voice.envelope = attackLevel (voice);
        }
        else if (voice.envelopeStage == EnvelopeStage::Decay)
        {
            voice.decayPosition += 1.0;
            if (voice.decayPosition >= voice.decaySamples)
            {
                voice.envelope = voice.sustainLevel;
                voice.decayPosition = 0.0;
                voice.envelopeStage = afterDecayStage (voice);
                if (voice.envelopeStage == EnvelopeStage::Attack)
                    restartAttack (voice);
                else if (voice.envelopeStage == EnvelopeStage::Release)
                    beginRelease (voice);
            }
            else
                voice.envelope = decayLevel (voice);
        }
        else
            voice.envelope = voice.sustainLevel;
        return output;
    }

    [[nodiscard]] EnvelopeStage afterDecayStage (const Voice& voice) const noexcept
    {
        if (voice.envelopeRepeat == EnvelopeRepeat::Adr)
            return EnvelopeStage::Release;
        if (voice.envelopeRepeat == EnvelopeRepeat::AdAdr)
            return EnvelopeStage::Attack;
        return EnvelopeStage::Sustain;
    }

    void restartAttack (Voice& voice) const noexcept
    {
        voice.attackStartEnvelope = voice.envelope;
        voice.attackPosition = 0.0;
        voice.decayPosition = 0.0;
        voice.attackSamples = attackDuration (voice);
    }

    static StereoFrame renderSample (Voice& voice) noexcept
    {
        const auto& region = *voice.sample;
        const auto frame = readFrames (region, voice.samplePosition, voice.looping);
        voice.samplePosition += voice.sampleStep;
        if (voice.looping && voice.samplePosition >= static_cast<double> (region.loopEnd))
        {
            voice.samplePosition = static_cast<double> (region.loopStart)
                + std::fmod (voice.samplePosition - static_cast<double> (region.loopEnd),
                             static_cast<double> (region.loopEnd - region.loopStart));
        }
        else if (voice.samplePosition >= static_cast<double> (region.end))
        {
            voice.sampleEnded = true;
            if (! voice.inPreset)
                voice.active = false;
        }
        return frame;
    }

    [[nodiscard]] const PreparedRegion* granularRegion (
        const Voice& voice) const noexcept
    {
        if (voice.sample == nullptr || regions.empty())
            return voice.sample;
        // tropic: only the switch says number; a route to the number leaves the key to pick (fixes.py, "grains: a collection by
        // number")
        if (config.grainUseIndex)
            return indexedRegion (voice.inPreset ? voice.grainSettings.samplerIndex : voice.granularSamplerIndex);
        // tropic: the sample its note began with (matchRegion, "grains play the hardest layer")
        return voice.sample;
    }

    void startGrain (Voice& voice, double grainPeak) const noexcept
    {
        const auto grain = std::find_if (voice.grains.begin(), voice.grains.end(),
                                        [] (const Grain& g) { return g.age >= g.span; });
        // Skip launches when all sixteen grains are active.
        if (grain == voice.grains.end())
            return;

        // tropic: every launch is a pair of grains, one for each ear, with its own chances; Stereo Width mixes their sound,
        // not their chances (fixes.py, "grains: a pair at a time"). A launch takes seven numbers of the first list, one for
        // both ears' shift, then place, pitch and one unused for the left and for the right, and two of the second, by which
        // each goes backwards where its number is not under the direction (fixes.py, "grains: Studio's own chances")
        std::array<float, 7> chance {};
        for (auto& value : chance)
            value = detail::nextVoiceRandom (voice.grainChances);
        const auto way = detail::nextVoiceRandom (voice.grainWays), wayRight = detail::nextVoiceRandom (voice.grainWays);
        const auto forward = voice.inPreset ? voice.grainSettings.direction
            : config.grainDirection == GrainDirection::Reverse ? 0.0F
            : config.grainDirection == GrainDirection::Random ? 1.0F - config.grainReverseChance : 1.0F;
        const bool reverse = way >= forward, reverseRight = wayRight >= forward;
        const auto depth = static_cast<double> (voice.inPreset
            ? voice.grainSettings.pitchRandom : config.grainRandomDepth);
        // tropic: the speed, not the pitch, is spread evenly, from 1 / (1 + depth) to 1 + depth (as above)
        const auto speedOf = [depth] (float drawn)
        {
            const auto least = 1.0 / (1.0 + depth);
            return least + static_cast<double> (drawn) * (1.0 + depth - least);
        };
        double octaves = 0.0;
        if (config.mpe.lfoPitch.weight != 0.0F)
        {
            // With Update Grain Pitch off, each launch keeps the current pitch through its window.
            const auto level = config.mpe.slideLfoLevel.apply (config.mpe.lfoLevel, voice.slideValue);
            const auto triangle = static_cast<float> (1.0 - 4.0 * std::abs (voice.lfoPhase - 0.5));
            const auto& route = config.mpe.lfoPitch;
            const auto value = evaluateModulationCurve (route.curve, 0.5F + 0.5F * level * triangle);
            octaves += 4.0 * route.weight * (2.0F * value - 1.0F);
        }
        const auto& region = *granularRegion (voice);
        // tropic: a grain read from another sample than the one the note began with (its index moved by a macro or a
        // touch) is tuned by that sample's own root, tune and rate
        const auto retune = &region == voice.sample ? 1.0
            : (region.sampleRate / voice.sample->sampleRate)
              * std::exp2 (((config.pitchKeytracking ? voice.sample->rootNote - region.rootNote : 0)
                            + region.pitchSemitones - voice.sample->pitchSemitones) / 12.0);
        const auto pitch = std::exp2 (octaves) * retune;
        const auto own = pitch * (speedOf (chance[2]) - 1.0), ownRight = pitch * (speedOf (chance[5]) - 1.0);
        const auto last = static_cast<double> (region.end - region.start - 1);
        const auto routedGrainRate = config.grainBpmSync
            ? granularRateHz (voice.grainSettings.rate, currentTempoBpm, true)
            : 1.0 + 99.0 * static_cast<double> (voice.grainSettings.rate);
        const auto routedGrainSpan = std::max (
            2.0, std::round ((config.grainBpmSync
                ? grainSpanSeconds (voice.grainSettings.size, routedGrainRate)
                : (0.1 + 15.9 * static_cast<double> (voice.grainSettings.size))
                    / routedGrainRate)
                * sampleRate) + 1.0);   // tropic: Studio's grain is two samples longer (fixes.py, "grains: Studio's length")
        // tropic: no longer than the sample is at its own speed (fixes.py, "grains: placed at natural speed"), less a thousandth,
        // in which its position still counts (fixes.py, "the longest grain leaves a thousandth")
        const auto voiceSpan = std::min (voice.inPreset ? routedGrainSpan : grainSpan,
                                         std::max (2.0, std::floor (0.999 * (last + 1.0) * sampleRate / region.sampleRate)));
        // tropic: a grain is placed as if it played at the sample's own speed, whatever its pitch (fixes.py, "grains: placed at
        // natural speed")
        // tropic: the longest leaves exactly a thousandth of the whole recording, which Scan goes round (as above)
        const auto travel = std::min (std::max (0.0, last - 0.001 * static_cast<double> (region.end)),
                                      voiceSpan * region.sampleRate / sampleRate);
        // tropic: only ever later than the position, by up to the depth's share of what is left after it (fixes.py, "grains: a
        // random start only goes forward"), and both ears by up to a thousandth of it at any depth (as above)
        const auto placed = static_cast<double> (voice.inPreset ? voice.grainSettings.position : config.grainPosition);
        const auto startRandom = static_cast<double> (voice.inPreset ? voice.grainSettings.startRandom : config.grainStartRandomDepth);
        const auto startOf = [&] (float drawn)
        {
            // tropic: earlier by as much when Scan goes back (fixes.py, "grains: a random start goes with Scan")
            const auto moved = (1.0 - placed) * (0.001 * chance[0] + 0.999 * startRandom * drawn);
            return voice.grainScansBack ? placed - moved : placed + moved;
        };
        const auto offsetOf = [&] (double from, double along, bool backwards)
        {
            // tropic: Scan goes round in the room a grain has to start in (fixes.py, "grains: Scan and the sample's end")
            const auto free = last - along;
            auto offset = from * free + voice.grainScanOffset;
            if (offset < 0.0 || offset > free)
                offset = free >= 1.0 ? offset - free * std::floor (offset / free) : 0.0;
            return offset + (backwards ? along : 0.0);
        };
        const auto offset = offsetOf (startOf (chance[1]), travel, reverse);
        const auto offsetRight = offsetOf (startOf (chance[4]), travel, reverseRight);
        const auto position = static_cast<double> (region.start) + offset;
        // tropic: a grain that comes to the sample's end stops there; its window keeps its length (fixes.py, "grains: Scan and
        // the sample's end")
        const auto span = voiceSpan;
        // tropic: a grain launched on the clock sounds from that very sample, a note's first (launched after it) from the
        // next; the window's first sample is silent either way (fixes.py, "grains: Studio's window")
        const auto age = sampleRate >= 40000.0 && ! voice.firstGrain ? 0.0 : 1.0;
        voice.firstGrain = false;
        *grain = {age, span, position, reverse ? -pitch : pitch, voice.grainStep,
                  static_cast<double> (region.start) + offsetRight, reverseRight ? -pitch : pitch,
                  &region};
        const auto shape = static_cast<double> (std::clamp (
            voice.inPreset ? voice.granularShape : config.grainShape, 0.0F, 1.0F));
        // tropic: as a wire's curve bends: 20 at a Shape of 1, 1/20 at 0 (fixes.py, "a grain's shape bends as a wire does")
        const auto bent = std::abs (2.0 * shape - 1.0);
        const auto sharp = (1.0 + bent) / (1.0 - 0.9 * bent);
        const auto fade = 0.001 * sampleRate;
        grain->travel = age * voice.grainStep;
        grain->chance = reverse ? -own : own;
        grain->chanceRight = reverseRight ? -ownRight : ownRight;
        grain->step = grain->stepTo = voice.grainStep;
        grain->length = span;
        grain->rise = std::max (grainPeak * span, std::min (fade, span));   // tropic: it falls once it has faded in (as above)
        grain->bend = shape < 0.5 ? 1.0 / sharp : sharp;
        if (grain->rise >= span)
        {
            // ending at its peak, it fades out over one more millisecond, which must fit in the sample too: where less is
            // left, the grain ends that much sooner, faded all the same
            const auto roomOf = [&] (double from, bool backwards)
            {
                return std::floor ((backwards ? from : last - from) * sampleRate / region.sampleRate);
            };
            const auto room = std::min (roomOf (offset, reverse), roomOf (offsetRight, reverseRight));
            const auto tail = std::ceil (fade);
            if (room < span + tail)
                grain->length = grain->rise = std::max (1.0, room - tail);
            grain->span = grain->length + tail;
        }
        const auto m = grain->bend - 1.0;
        const auto area = std::abs (m) < 1.0e-3 ? 0.5 - m / 6.0 + m * m / 12.0
            : -1.0 / m + grain->bend * std::log (grain->bend) / (m * m);
        auto lost = 0.0;
        for (auto a = 0.0; grain->rise > fade && a < std::min (fade, grain->length); a += 1.0)
            lost += grainMain (*grain, a) * (1.0 - grainCurve (a / fade, grain->bend));
        grain->norm = std::min (0.5 * grain->length / std::max (grain->length * area - lost, 1.0e-9), grainLoudest);
        // tropic: set by the Size it was born with, and kept (fixes.py, "a grain keeps its loudness")
        grain->level = voice.inPreset
            ? 1.0F / std::clamp (static_cast<float> (0.1 + 15.9 * static_cast<double> (voice.grainSettings.size)),
                                 2.0F, static_cast<float> (grainsPerVoice))   // tropic: fixes.py, "grains: no louder than two at once"
            : grainGain;
    }

    // tropic: Studio's grain window (fixes.py, "grains: Studio's window"): on each side of its peak a hyperbola
    // u / (K - (K - 1) u), K from the Shape (1 at 50 %, 20 at 100 %, 1/20 at 0 %); faded in over its first millisecond, which
    // is the rise itself at Tilt 0, and, where it ends at its peak (Tilt 1), out over one more, with the same bend; scaled to
    // the area of a straight one, but by no more than 1.5
    static constexpr double grainLoudest = 1.5;

    static double grainCurve (double u, double bend) noexcept
    {
        return u / (bend - (bend - 1.0) * u);
    }

    static double grainMain (const Grain& grain, double age) noexcept
    {
        if (age < grain.rise)
            return grainCurve (age / grain.rise, grain.bend);
        if (age < grain.length)
            return grainCurve ((grain.length - age) / (grain.length - grain.rise), grain.bend);
        return grain.rise >= grain.length ? 1.0 : 0.0;
    }

    static float grainWindow (const Grain& grain, double fade) noexcept
    {
        const auto age = grain.age;
        const auto in = age < fade && grain.rise > fade ? grainCurve (age / fade, grain.bend) : 1.0;
        const auto out = age < grain.length ? 1.0
            : grainCurve (std::max (0.0, grain.length + fade - age) / fade, grain.bend);
        return static_cast<float> (grain.norm * grainMain (grain, age) * in * out);
    }

    StereoFrame renderGrains (Voice& voice, float ampLevel) const noexcept
    {
        // tropic: Studio's grain peaks at Tilt along its length: at its start at Tilt 0, at its end at Tilt 1 (with the fades
        // of "grains: Studio's window" at both ends)
        const auto grainPeak = static_cast<double> (std::clamp (config.grainTilt + voice.sourceOffset, 0.0F, 1.0F));
        const auto noteGrainRate = voice.inPreset
            ? std::min (
                sampleRate,
                config.grainBpmSync
                    ? granularRateHz (voice.grainSettings.rate, currentTempoBpm, true)
                    : 1.0 + 99.0 * static_cast<double> (voice.grainSettings.rate))   // tropic: (fixes.py, "the grain clock goes in steps")
            : grainRate;
        const bool running = voice.active && noteGrainRate > 0.0;
        // tropic: the clock counts samples to the next grain; a shorter gap counts from the moment the rate rises, a longer one
        // from the next grain (fixes.py, "grains: a new rate counts from now")
        const auto grainGap = running ? std::max (1.0, std::floor (sampleRate / noteGrainRate + 1.0e-6) - 1.0) - 0.5 : 0.0;
        if (running)
            voice.grainClock = std::min (voice.grainClock, grainGap);
        const bool launch = running && voice.grainClock <= 0.0;
        if (! voice.inPreset)
            voice.grainStep = voice.sampleStep;
        // The first grain starts after the silent onset. Later grains sound on the clock tick.
        const bool onTick = sampleRate >= 40000.0 && ! voice.firstGrain;
        if (running)
        {
            // tropic: Scan has moved before a grain starts, so with Scan going back and Position 0 even a note's first grain
            // begins at the far end (fixes.py, "grains: Scan moves first")
            const auto scan = std::clamp (
                (voice.inPreset ? voice.granularScanRate : config.grainScanRate)
                    + config.ampEnvelopeScan.offset (ampLevel),
                0.0F, 1.0F);
            voice.grainScanOffset += 4.0 * (scan - 0.5);
            voice.grainScansBack = scan < 0.5F;
        }
        if (launch && onTick)
            startGrain (voice, grainPeak);
        StereoFrame output;
        for (auto& grain : voice.grains)
        {
            if (grain.age >= grain.span)
                continue;
            const auto& region = *grain.sample;
            // tropic: a pitch that moves counts from now on; it does not move what the grain has played (fixes.py, "grains add up
            // their steps")
            const auto travelled = config.updateGrainPitch ? grain.travel : grain.age * grain.launchStep;
            // tropic: what chance gave it stays as many samples a step as at its launch (fixes.py, "a grain's own pitch stays as much")
            const auto ownTravel = grain.age * grain.launchStep;
            const auto position = grain.start + travelled * grain.pitch + ownTravel * grain.chance;
            const auto positionRight = grain.startRight + travelled * grain.pitchRight + ownTravel * grain.chanceRight;
            if (config.updateGrainPitch)
            {
                // tropic: a straight line of ten milliseconds to each new pitch, from where the grain is (fixes.py, "a grain
                // glides to its pitch")
                if (std::abs (grain.stepTo - voice.grainStep) > 1.0e-9 * voice.grainStep)   // the same pitch worked out twice is no new one
                {
                    grain.stepTo = voice.grainStep;
                    grain.stepsLeft = std::max (1, static_cast<int> (0.01 * sampleRate));
                    grain.stepBy = (grain.stepTo - grain.step) / grain.stepsLeft;
                }
                if (grain.stepsLeft > 0)
                    grain.step = --grain.stepsLeft == 0 ? grain.stepTo : grain.step + grain.stepBy;
                grain.travel += grain.step;
            }
            const auto inside = [&region] (double at)
            {
                return at >= static_cast<double> (region.start) && at < static_cast<double> (region.end);
            };
            if (! inside (position) && ! inside (positionRight))
            {
                grain.age = grain.span;
                continue;
            }

            // tropic: Studio's grain window, fixed at the grain's launch (fixes.py, "grains: Studio's window")
            const auto grainWidth = voice.inPreset
                ? voice.granularStereoWidth : config.grainWidth;
            const auto window = grainWindow (grain, 0.001 * sampleRate) * grain.level;
            const auto frame = inside (position) ? readFrames (region, position, false) : StereoFrame {};
            // tropic: the first of the pair plays the sample's left side and the second its right (fixes.py, "grains: a pair
            // at a time")
            auto other = frame.right;
            if (! (grain.startRight == grain.start && grain.pitchRight == grain.pitch && grain.chanceRight == grain.chance))
                other = inside (positionRight) ? readFrames (region, positionRight, false).right : 0.0F;
            const auto mid = (frame.left + other) * 0.5F;
            const auto side = (frame.left - other) * (0.5F * grainWidth * granularSideGain);
            output.left += granularLevelGain * (mid + side) * window;
            output.right += granularLevelGain * (mid - side) * window;

            grain.age += 1.0;
        }

        if (running)
        {
            if (launch)
            {
                if (! onTick)
                    startGrain (voice, grainPeak);
                // tropic: Studio starts a grain every whole number of samples: the whole samples in the rate's period, less one
                voice.grainClock = grainGap;
            }
            // Count in rate units. Adding 16 / 48000 to a fraction can miss frame 3000.
            voice.grainClock -= 1.0;
            if (config.mpe.lfoPitch.weight != 0.0F)
            {
                voice.lfoPhase += config.mpe.lfoHz / sampleRate;
                voice.lfoPhase -= std::floor (voice.lfoPhase);
            }
        }
        return output;
    }

    static float pinkSample (float uniform, NoiseChannel& channel) noexcept
    {
        auto sum = 0.5362F * uniform + 0.115926F * channel.previousWhite;
        for (std::size_t i = 0; i < pinkPoles.size(); ++i)
        {
            auto& state = channel.pinkState[i];
            state = pinkPoles[i] * state + pinkInputs[i] * uniform;
            sum += state;
        }
        channel.previousWhite = uniform;
        return sum * pinkGain;
    }

    float renderCrackle (std::uint32_t& seed, float density) const noexcept
    {
        const auto uniform = noiseSample (seed);
        const auto threshold = interpolate (0.99875F, 0.96F, density);
        return std::abs (uniform) > threshold ? uniform * crackleGain : 0.0F;
    }

    StereoFrame projectNoise (
        float left, float right, float width) const noexcept
    {
        const auto mono = (left + right) * inverseSqrt2;
        return {interpolate (mono, left, width), interpolate (mono, right, width)};
    }

    StereoFrame renderPinkNoise (Voice& voice) const noexcept
    {
        const auto first = noiseSample (voice.noiseState);
        const auto second = noiseSample (voice.noiseState);
        // Pink Noise shares bass between channels. A broadband mix narrows the high-pass output.
        auto& lowLeft = voice.leftNoise.bass;
        auto& lowRight = voice.rightNoise.bass;
        lowLeft += pinkBassStep * (first - lowLeft);
        lowRight += pinkBassStep * (second - lowRight);
        // Roll off the common signal below the crossover to keep the mono bass level.
        const auto bass = lowLeft + lowRight;
        voice.sharedBass += pinkBassStep * (bass - voice.sharedBass);
        const auto common = 0.55F * bass - 0.17F * voice.sharedBass;
        // tropic: Equator 1's sides share nothing (fixes.py, "Equator 1's pink noise")
        const auto left = pinkSample (config.legacyLevel ? first : 1.07F * first - 0.7F * lowLeft + common, voice.leftNoise);
        const auto right = pinkSample (config.legacyLevel ? second : 1.07F * second - 0.7F * lowRight + common, voice.rightNoise);
        const auto threshold = pinkGateMaximum * (1.0F - voice.noiseDensity);
        return projectNoise (std::abs (left) > threshold ? left : 0.0F,
                             std::abs(right) > threshold ? right : 0.0F,
                             voice.noiseWidth);
    }

    StereoFrame renderWhiteNoise (
        std::uint32_t& seed, float width, float density) const noexcept
    {
        auto left = noiseSample (seed);
        auto right = noiseSample (seed);
        const auto densitySquared = density * density;
        const auto threshold = 1.0F - densitySquared * densitySquared;
        if (threshold > 0.0F)
        {
            if (std::abs (left) <= threshold)
                left = 0.0F;
            if (std::abs (right) <= threshold)
                right = 0.0F;
        }
        const auto output = projectNoise (left, right, width);
        return {output.left * whiteNoiseGain, output.right * whiteNoiseGain};
    }

    StereoFrame renderWavetable (
        Voice& voice, bool audible, float phaseModulation) noexcept
    {
        StereoFrame output;
        auto pair = cycles;
        if (movingPosition && pair.first != nullptr)
        {
            const auto position = std::clamp (config.wavetablePosition + voice.sourceOffset, 0.0F, 1.0F);
            pair = wavetableBands.empty()
                ? selectCycles (config.wavetable->samples.data(), cycleLength, position)
                : selectCycles (wavetableBands.data(), bandStride, position);
        }
        for (int i = 0; i < voice.unison; ++i)
        {
            const auto index = static_cast<std::size_t> (i);
            const auto& oscillator = voice.oscillators[index];
            auto& phase = voice.phases[index];
            if (audible && pair.first != nullptr)
            {
                auto warped = phase;
                if (phaseModulation != 0.0F)
                {
                    warped = std::fmod (phase + 16.5 * static_cast<double> (phaseModulation), 1.0);
                    if (warped < 0.0)
                        warped += 1.0;
                }
                const auto width = studioPulseDuty (voice.wavetablePulseWidth);   // tropic: as Studio's
                if (config.wavetablePulse || config.squareWave)   // tropic: the turn starts low, in both Equators (fixes.py, "the pulse starts low")
                {
                    warped += config.wavetablePulse ? static_cast<double> (width) : 0.5;
                    if (warped >= 1.0)
                        warped -= 1.0;
                }
                if (config.wavetablePulse)
                {
                    const auto baseWidth = studioPulseDuty (config.wavetablePulseWidth);
                    warped = width <= 0.0F ? baseWidth
                        : width >= 1.0F ? 0.0F
                        : warped < width
                            ? baseWidth * warped / width
                            : baseWidth + (1.0F - baseWidth)
                                * (warped - width) / (1.0F - width);
                }
                warped = warp (voice.symmetry, warped);
                const auto read = wavetableBands.empty() ? WavetableRead {} : voice.wavetableReads[index];
                const auto sampleAt = [&] (const float* cycle)
                {
                    const auto* wider = cycle + read.band * cycleLength;
                    auto sample = readCycle (wider, cycleLength, warped);
                    if (read.blend > 0.0F)
                        sample = interpolate (sample, readCycle (wider + cycleLength, cycleLength, warped), read.blend);
                    return sample;
                };
                auto sample = sampleAt (pair.first);
                if (pair.blend > 0.0F)
                    sample = interpolate (sample, sampleAt (pair.next), pair.blend);
                auto& dc = voice.wavetableDc[index];
                dc += wavetableDcStep * (sample - dc);
                if (voice.symmetry != 0.0F)
                    sample -= dc;
                else if (config.wavetablePulse)   // tropic: a moved pulse keeps no steady part, as Studio's (fixes.py)
                    sample -= 2.0F * pulseHeight * (width - studioPulseDuty (config.wavetablePulseWidth));
                output.left += sample * oscillator.left;
                output.right += sample * oscillator.right;
            }
            // Round the accumulated phase before the wrap.
            phase = static_cast<float> (phase + voice.phaseStep * oscillator.pitchRatio);
            if (phase >= 1.0)
                phase -= std::floor (phase);
        }
        return output;
    }

    double warp (float symmetry, double phase) const noexcept
    {
        if (symmetry == 0.0F)
            return phase;
        const auto kneePhase = 0.5 + 0.3 * static_cast<double> (symmetry);
        const auto kneeAddress = 0.5 - 0.3 * static_cast<double> (symmetry);
        if (phase <= kneePhase)
            return phase * kneeAddress / kneePhase;
        return kneeAddress
            + (phase - kneePhase) * (1.0 - kneeAddress) / (1.0 - kneePhase);
    }

    static std::unique_ptr<VoiceFilters> prepareFilters (const FilterConfig& config, double rate)
    {
        if (! config.enabled)
            return {};
        auto result = std::make_unique<VoiceFilters>();
        for (auto& filter : *result)
            filter.emplace (config, rate);
        return result;
    }

    // tropic (speed): the gains of a voice's pan and level, kept while what they come from stands
    static void panGains (Voice& voice) noexcept
    {
        if (voice.gainsPan == voice.pan)
            return;
        voice.gainsPan = voice.pan;
        voice.panLeft = sourcePanGain (-voice.pan);
        voice.panRight = sourcePanGain (voice.pan);
    }

    float levelGain (Voice& voice) const noexcept
    {
        const auto value = std::clamp (normalizedLevel + voice.normalizedLevelOffset, 0.0F, 1.0F);
        if (voice.gainLevel != value)
        {
            voice.gainLevel = value;
            voice.levelGain = mixerGain (value);
        }
        return voice.levelGain;
    }

    StereoFrame renderFilteredVoice (
        Voice& voice, bool audible, float ampLevel,
        float phaseModulation = 0.0F) noexcept
    {
        auto frame = renderVoice (voice, audible, ampLevel, phaseModulation);
        if (voice.normalizedLevelOffset != 0.0F || voice.pan != config.pan)
        {
            auto level = levelGain (voice);
            if (config.source == SourceType::Sampler)
                level *= samplerLevelGain * (config.normalizeSample ? 3.9810717F : 1.0F);
            panGains (voice);
            frame.left *= level * voice.panLeft;
            frame.right *= level * voice.panRight;
        }
        else
        {
            frame.left *= leftBaseGain;
            frame.right *= rightBaseGain;
        }
        if (config.source == SourceType::WavetableAsset && voice.note - config.keyShift <= 48   // tropic: the key pressed
            && voice.samplesSinceNote < 4096)
        {
            const auto scale = [] (float sample)
            {
                return 0.90F + 0.08F * std::clamp (
                    std::abs (sample) / 0.14F, 0.0F, 1.0F);
            };
            frame.left *= scale (frame.left);
            frame.right *= scale (frame.right);
            ++voice.samplesSinceNote;
        }
        if (config.source == SourceType::WavetableAsset && voice.note - config.keyShift <= 48   // tropic: the key pressed
            && sampleRate >= 40000.0)
            for (std::size_t filter = 0; filter < wavetableShape.size(); ++filter)
            {
                frame.left = static_cast<float> (wavetableShape[filter].process (
                    frame.left, voice.wavetableShape[filter * 2]));
                frame.right = static_cast<float> (wavetableShape[filter].process (
                    frame.right, voice.wavetableShape[filter * 2 + 1]));
            }
        // tropic: Solstice lifted its grains by 19 and 21 dB at 17 and 34 Hz and 3 dB at 2.2 kHz; the two low peaks rang on
        // for some 50 ms after every grain, where Studio's gaps between short grains are exact silence
        if (config.source == SourceType::Granular && sampleRate >= 40000.0 && ! studioGrains)
            for (std::size_t filter = 0; filter < granularLow.size(); ++filter)
            {
                frame.left = static_cast<float> (granularLow[filter].process (
                    frame.left, voice.granularLow[filter * 2]));
                frame.right = static_cast<float> (granularLow[filter].process (
                    frame.right, voice.granularLow[filter * 2 + 1]));
            }
        if (filters)
        {
            auto& filter =
                *(*filters)[static_cast<std::size_t> (&voice - voices.data())];
            // tropic: 0.446 of what is wired to it reaches the shaper's level in a source's own filter, all of it in the
            // shared ones (fixes.py, "what is wired to the shaper's level")
            filter.modulate ({voice.sourceFilterOffset, voice.sourceFilterResonance, voice.sourceFilterDrive,
                voice.sourceFilterCombDelay, voice.sourceFilterCombMix, voice.sourceFilterCombFeedback,
                voice.sourceFilterWaveshaperBias, 0.446F * voice.sourceFilterWaveshaperLevel,
                voice.sourceFilterToneHpf, voice.sourceFilterToneLpf});
            // tropic: Studio's source filter comes before the source's pan (3 dB down in the middle), which is taken
            // off here and put back after (fixes.py, "a source's own filter before its pan")
            panGains (voice);
            const auto panLeft = voice.panLeft, panRight = voice.panRight;
            frame.left = panLeft > 0.0F ? frame.left / panLeft : 0.0F;
            frame.right = panRight > 0.0F ? frame.right / panRight : 0.0F;
            filter.processBlock (&frame.left, &frame.right, 1);
            frame.left *= panLeft;
            frame.right *= panRight;
        }
        return frame;
    }

    void prepareGranularLowFilters() noexcept
    {
        granularLow[0] = detail::Biquad (
            detail::BiquadResponse::Peaking,
            detail::frequencyAngle (17.0, sampleRate), 1.414, 19.0);
        granularLow[1] = detail::Biquad (
            detail::BiquadResponse::Peaking,
            detail::frequencyAngle (34.0, sampleRate), 1.414, 21.0);
        granularLow[2] = detail::Biquad (
            detail::BiquadResponse::Peaking,
            detail::frequencyAngle (2200.0, sampleRate), 1.414, 3.0);
    }

    void prepareWavetableShapeFilters() noexcept
    {
        wavetableShape[0] = detail::Biquad (
            detail::BiquadResponse::Peaking,
            detail::frequencyAngle (17.0, sampleRate), 1.414, -0.3);
        wavetableShape[1] = detail::Biquad (
            detail::BiquadResponse::Peaking,
            detail::frequencyAngle (33.0, sampleRate), 1.414, 0.69);
    }

    StereoFrame renderVoice (
        Voice& voice, bool audible, float ampLevel,
        float phaseModulation = 0.0F) noexcept
    {
        float mono = 0.0F;
        switch (config.source)
        {
        case SourceType::Sampler:
            return voice.sample != nullptr && ! voice.sampleEnded ? renderSample (voice) : StereoFrame {};
        case SourceType::Granular:
            return voice.sample != nullptr ? renderGrains (voice, ampLevel) : StereoFrame {};
        case SourceType::Noise:
        {
            voice.phases[0] = std::fmod (voice.phases[0] + voice.phaseStep, 1.0);
            if (! audible)
                return {};
            if (config.noiseType == NoiseType::White)
                return renderWhiteNoise (voice.noiseState, voice.noiseWidth, voice.noiseDensity);
            if (config.noiseType == NoiseType::Pink)
                return renderPinkNoise (voice);
            if (voice.crackleFrames++ < crackleStartupFrames)
                return {};
            const auto left = renderCrackle (voice.noiseState, voice.noiseDensity);
            const auto right = renderCrackle (voice.noiseState, voice.noiseDensity);
            return projectNoise (left, right, voice.noiseWidth);
        }
        case SourceType::WavetableAsset:
            return renderWavetable (voice, audible, phaseModulation);
        default:
            if (audible)
            {
                const auto& table = config.source == SourceType::Saw ? sawTable : sineTable;
                mono = readCycle (table.data(), table.size(), voice.phases[0]);
            }
            break;
        }
        voice.phases[0] = std::fmod (voice.phases[0] + voice.phaseStep, 1.0);
        return {mono, mono};
    }

    SourceProcessorConfig config {};
    std::vector<PreparedRegion> regions;
    mutable std::vector<std::uint32_t> seqTurns;   // tropic: round robin, each zone's count of notes
    static constexpr auto bandStride = (wavetableBandSteps.size() + 1) * storedCycleSize;
    CyclePair cycles;
    bool movingPosition = false;
    std::size_t cycleLength = 0;
    std::vector<float> wavetableBands;
    std::vector<float> pulseCycle;
    float pulseHeight = 0.0F;   // tropic: the drawn pulse's height (fixes.py, "a pulse's width as Studio's")
    std::vector<RuntimeModulationRoute> noteRoutes;
    std::array<bool, runtimeDestinationCount> ampRoutes {};
    std::array<bool, runtimeDestinationCount> dynamicRoutes {};
    std::array<bool, runtimeDestinationCount> sampleEnvelopeRoutes {};
    RuntimeRouteGroups routeGroups;
    // tropic (speed): which targets of a destination (and of its parameter, for the sends) have any route, read once per
    // configure instead of on every routed value
    std::array<std::uint32_t, runtimeDestinationCount + 8> routedTargets {};
    using RouteCache = std::array<std::array<RuntimeRouteCache::Entry,
        runtimeDestinationCount + 6>, voiceCount>;
    std::unique_ptr<RouteCache> routeCache;
    std::uint64_t routeGeneration = 1;
    std::size_t controlInterval = 20;   // tropic (control): Studio works modulation out every 20 samples at 44.1 kHz
    float controlScale = 1.0F / 20.0F;
    bool controlFresh = false;
    mutable std::uint64_t phaseFrame = ~std::uint64_t {0};   // tropic (speed): the sample that framePhase, its place on the grid, is for
    mutable std::size_t framePhase = 0;
    std::uint64_t configEpoch = 1;      // tropic (speed): moves on every configure, so a voice's kept results are redone
    Voice* routeVoice = nullptr;
    void clearRouteCache() noexcept
    {
        for (auto& voice : *routeCache)
            for (auto& entry : voice)
                entry = {};
    }
    void invalidateRoutes() noexcept
    {
        if (++routeGeneration == 0)
            ++routeGeneration;
    }
    bool movingUnison = false;
    double grainRate = 0.0;
    double grainSpan = 0.0;
    float grainGain = 1.0F;
    double sampleRate = defaultSampleRate;
    float pinkBassStep = 0.0F;
    double routedEnvelopeStep = routedReleaseStepSeconds * defaultSampleRate;
    std::array<double, 128> phaseSteps {};
    std::array<double, 128> noteFrequencies {};
    std::array<float, wavetableSize> sineTable {};
    std::array<float, wavetableSize> sawTable {};
    std::array<Voice, voiceCount> voices {};
    std::array<bool, voiceCount> legacyPlayed {};   // tropic: which voices have had a note (fixes.py, "Equator 1's note starts")
    std::array<int, 16> channelSlide {};
    std::array<float, 16> channelGlide {};
    std::array<float, 16> channelPress {};
    std::unique_ptr<VoiceFilters> filters;
    std::array<detail::Biquad, 2> wavetableShape;
    std::array<detail::Biquad, 3> granularLow;
    static constexpr bool studioGrains = true;   // tropic: false brings Solstice's peaks back
    std::array<float, 5> performanceValues {};
    double currentTempoBpm = 120.0;
    float leftBaseGain = 0.0F;
    float rightBaseGain = 0.0F;
    float normalizedLevel = 0.0F;
    std::uint64_t nextVoiceSerial = 0;
};

SourceProcessor::SourceProcessor()
    : impl (std::make_unique<Impl>())
{
}

SourceProcessor::~SourceProcessor() = default;

void SourceProcessor::prepare (const double sampleRate)
{
    impl->prepare (sampleRate);
}

void SourceProcessor::configure (
    const SourceProcessorConfig& config)
{
    impl->configure (config);
}

void SourceProcessor::reset() noexcept
{
    impl->reset();
}

void SourceProcessor::processBlock (
    float* left,
    float* right,
    const std::size_t sampleCount,
    const MidiEvent* events,
    const std::size_t eventCount) noexcept
{
    impl->processBlock (
        left,
        right,
        sampleCount,
        events,
        eventCount);
}

void SourceProcessor::beginPresetBlock (
    const std::array<float, 5>& performance, const double tempoBpm) noexcept
{
    impl->beginPresetBlock (performance, tempoBpm);
}

void SourceProcessor::processPresetEvent (
    const MidiEvent& event, const bool hasRoutes, const bool routedAttack) noexcept
{
    impl->processPresetEvent (event, hasRoutes, routedAttack);
}

void SourceProcessor::legatoMove (const std::size_t voice, const std::uint64_t serial, const std::uint64_t newSerial,
                                  const int channel, const int note, const bool local, const int tuningCents,
                                  const double seconds) noexcept   // tropic: (fixes.py, "mono and the voice cap")
{
    impl->legatoMove (voice, serial, newSerial, channel, note, local, tuningCents, seconds);
}

void SourceProcessor::renderPresetFrame (
    const SourceOutputModulation& modulation, bool hasRoutes,
    const std::array<VoiceModulationFrame, mpeVoiceCount>& noteValues,
    const std::array<
        const std::array<SourceVoiceFrame, mpeVoiceCount>*, 2>& fmSources,
    const std::uint32_t leads,
    std::array<SourceVoiceFrame, mpeVoiceCount>& output) noexcept
{
    impl->renderPresetFrame (modulation, hasRoutes, noteValues, fmSources, leads, output);
}

bool SourceProcessor::playsGrains() const noexcept   // tropic: (fixes.py, "an LFO goes in steps")
{
    return impl->playsGrains();
}

std::uint32_t SourceProcessor::grainsDue() const noexcept
{
    return impl->grainsDue();
}

std::uint32_t SourceProcessor::activeVoices() const noexcept
{
    return impl->activeVoices();
}

bool SourceProcessor::voiceSnapshot (
    const std::size_t voice, MpeVoiceSnapshot& output) const noexcept
{
    return impl->voiceSnapshot (voice, output);
}

float SourceProcessor::presetAmpEnvelope (const std::size_t voice) const noexcept
{
    return impl->presetAmpEnvelope (voice);
}

std::optional<float> SourceProcessor::presetFilterCutoff (
    const std::size_t voice) const noexcept
{
    return impl->presetFilterCutoff (voice);
}

std::optional<float> SourceProcessor::presetFilterResonance (
    const std::size_t voice) const noexcept
{
    return impl->presetFilterResonance (voice);
}

std::optional<float> SourceProcessor::presetFilterDrive (
    const std::size_t voice) const noexcept
{
    return impl->presetFilterDrive (voice);
}

std::optional<float> SourceProcessor::presetLevelPosition (
    const std::size_t voice) const noexcept
{
    return impl->presetLevelPosition (voice);
}

std::optional<float> SourceProcessor::presetPanPosition (
    const std::size_t voice) const noexcept
{
    return impl->presetPanPosition (voice);
}

std::optional<float> SourceProcessor::presetWavetablePosition (
    const std::size_t voice) const noexcept
{
    return impl->presetWavetablePosition (voice);
}

std::optional<float> SourceProcessor::presetWavetableSymmetry (
    const std::size_t voice) const noexcept
{
    return impl->presetWavetableSymmetry (voice);
}

void SourceProcessor::adoptPresetVoices (
    const SourceProcessor* same, const std::array<const SourceProcessor*, 6>& peers) noexcept
{
    std::array<const Impl*, 6> peerImpls {};
    for (std::size_t i = 0; i < peers.size(); ++i)
        peerImpls[i] = peers[i] != nullptr ? peers[i]->impl.get() : nullptr;
    impl->adoptPresetVoices (same != nullptr ? same->impl.get() : nullptr, peerImpls);
}

} // namespace solstice::synth
