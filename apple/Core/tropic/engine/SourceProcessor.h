#pragma once

#include "FilterProcessor.h"

#include "Modulation.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>

namespace solstice::synth
{
struct DecodedAudio;
struct DecodedWavetable;

/**
 * One original source shape. This value owns no asset.
 * Any thread can copy it. It cannot fail.
 */
enum class SourceType
{
    Sine,
    Saw,
    Noise,
    WavetableAsset,
    Sampler,
    Granular
};

/**
 * Selects the read direction of each grain. Random selects it per grain.
 * Any thread can copy this value. It owns no storage and cannot fail.
 */
enum class GrainDirection
{
    Forward,
    Reverse,
    Random
};

/** Selects the noise spectrum. Any thread can copy this value without failure. */
enum class NoiseType
{
    White,
    Pink,
    Crackle
};

/**
 * Maps an immutable decoded sample to inclusive MIDI note and velocity ranges.
 * The first valid matching region wins. Invalid regions do not produce sound.
 * The caller owns the audio. Any thread can copy the region without failure.
 * The source duplicates mono or uses the first two channels.
 * Tune uses cents. Transpose uses semitones. Volume uses dB. Pan runs from -100 to 100.
 */
struct SampleRegion
{
    const DecodedAudio* audio = nullptr;
    int rootNote = 60;
    int lowNote = 0;
    int highNote = 127;
    int lowVelocity = 0;
    int highVelocity = 127;
    std::size_t startFrame = 0;
    std::size_t endFrame = 0; // Exclusive. Zero uses the full sample length.
    bool loop = true; // Sampler repeats a valid loop when playback starts before loopEnd.
    std::size_t loopStart = 0;
    std::size_t loopEnd = 0; // Exclusive. Zero uses both decoded loop markers.
    int tune = 0;
    int transpose = 0;
    float volume = 0.0F;
    float pan = 0.0F;
    int seqLength = 0;      // tropic: zones that take turns (a round robin): how many take turns, 0 = none
    int seqPosition = 1;    // and this zone's place among them, from 1
};
#define TROPIC_ROUND_ROBIN 1
#define TROPIC_SIXTEEN 1

/**
 * Five families of four stored MPE transfer curves.
 * The processor owns copied curve points and evaluates them only on the audio thread.
 * Empty curves use identity transfer. Invalid curves fail runtime compilation.
 */
struct MpeTransferCurves
{
    std::array<ModulationCurve, 4> strike;
    std::array<ModulationCurve, 4> glide;
    std::array<ModulationCurve, 4> slide;
    std::array<ModulationCurve, 4> press;
    std::array<ModulationCurve, 4> lift;
};

/**
 * One compiled MPE route pair for one source processor.
 * The control thread copies curves and weights. The audio thread reads them without allocation.
 * Empty curves and zero weights produce no destination change.
 */
struct MpeSourceModulation
{
    MpeTransferCurves curves;
    ModulationCurve strikeAmpEnvelope;
    float strikeAmpEnvelopeWeight = 0.0F;
    bool strikeAmpEnvelopeRouted = false;
    ModulationCurve glidePitch;
    float glidePitchWeight = 0.0F;
    bool glidePitchRouted = false;
    WeightedCurve slideLfoLevel, lfoPitch, pressPitchRandom;
    float lfoLevel = 0.0F, lfoHz = 4.0F;
};

/**
 * Fixed modulation routes from the five live performance controls.
 * The control thread copies each curve. The audio thread reads the current
 * normalized values without allocation.
 */
struct PerformanceSourceModulation
{
    float normalizedLevel = 0.0F;
    float normalizedRate = 0.0F, normalizedSize = 0.0F;
};

struct RuntimeRouteCache;

/**
 * One source configuration. Any thread can copy it without failure.
 * The region array must be valid for the duration of configure. The processor copies the region data.
 * The caller keeps the decoded assets alive and unchanged until the next successful configure or destruction.
 * The caller keeps note route, Keytracking and Multi-mod polarity arrays alive for the processor.
 * Missing assets produce silence. Configure clamps scalar values to the ranges shown.
 */
struct SourceProcessorConfig
{
    SourceType source = SourceType::Sine;
    float level = 0.2F; // 0 to 1.
    float pan = 0.0F; // -1 to 1.
    // Shared envelope values. Times are 0 to 60 seconds.
    float envelopeLevel = 1.0F; // 0 to 1.
    float attackSeconds = 0.0F;
    float decaySeconds = 0.0F;
    float sustainLevel = 1.0F; // 0 to 1.
    float releaseSeconds = 0.1F;
    EnvelopeCurve attackCurve;
    EnvelopeCurve decayCurve;
    EnvelopeCurve releaseCurve;
    EnvelopeRepeat envelopeRepeat = EnvelopeRepeat::AdsR;
    float pluckLevel = 1.0F;
    float pluckWidthSeconds = 0.0201F;
    bool envelopeSync = false;
    float normalizedAttack = 0.0F;
    float longestEnvelopeSeconds = 32.0F;   // tropic: fixes.py, "Equator 1's envelopes"
    bool legacyLevel = false;               // tropic: fixes.py, "Equator 1's levels"
    bool squareWave = false;                // tropic: fixes.py, "the pulse starts low"
    std::array<bool, 4> legacyTailLanes {}; // tropic: which envelopes those are: a route can lengthen their release
    float legacyTailSeconds = 0.0F;         // tropic: the longest release among the other envelopes on its level (fixes.py, "how long an Equator 1 voice lives")
    float normalizedDecay = 0.0F;
    float normalizedRelease = 0.0F;
    float normalizedPluckWidth = 0.1F;
    const DecodedWavetable* wavetable = nullptr;
    const SampleRegion* sampleRegions = nullptr;
    std::size_t sampleRegionCount = 0;
    float pitchSemitones = 0.0F; // Source and preset tuning combined, -97 to 97.
    float coarseValue = 0.0F; // Stored Coarse value from -1 to 1.
    float fineValue = 0.0F; // Stored Fine value from -1 to 1.
    float wavetablePosition = 0.0F; // First to last cycle (0 to 1).
    float wavetablePulseWidth = 0.25F; // Native Pulse waveform high-time fraction (0 to 1).
    bool wavetablePulse = false; // The selected table is the built-in Pulse waveform.
    float sampleStartOffset = 0.0F; // First to last frame of the region (0 to 1).
    bool grainUseIndex = false;
    float grainSamplerIndex = 0.5F; // First to last region of the instrument (0 to 1).
    float grainPosition = 0.0F; // First to last grain position that fits (0 to 1).
    float grainScanRate = 0.5F; // Backward to forward (0 to 1). The center holds Position.
    WeightedCurve ampEnvelopeScan;
    float grainRateHz = 20.0F; // Grains per second (0 to 200).
    float grainSizeSeconds = 0.08F; // Requested grain duration in seconds (0.001 to 16).
    bool grainBpmSync = false; // Grain Rate and Size use musical launch intervals.
    float grainTilt = 0.5F; // Early to late envelope peak (0 to 1).
    float grainShape = 0.0F; // Triangle to squared triangle (0 to 1).
    float grainRandomDepth = 0.0F; // No pitch variation to one octave in either direction (0 to 1).
    bool updateGrainPitch = false; // Off keeps each grain at its launch pitch.
    float grainWidth = 0.0F; // Mono to stereo with random per-grain pan (0 to 1).
    GrainDirection grainDirection = GrainDirection::Forward;
    float grainReverseChance = 0.5F; // Reverse probability in Random mode (0 to 1).
    const DecodedAudio* sampleAudio = nullptr; // Full-range sample when there is no region map.
    bool normalizeSample = false; // Applies a 12 dB boost in Sampler mode.
    bool wavetableMorph = true; // Blends adjacent cycles. False selects the nearest cycle.
    NoiseType noiseType = NoiseType::White;
    float noiseWidth = 0.0F; // Mono to stereo (0 to 1).
    float noiseDensity = 1.0F; // Sparse to dense (0 to 1).
    std::uint32_t noiseSeedSalt = 0; // Separates Noise streams from different source slots.
    bool pitchKeytracking = true; // False uses middle C or the sample region root note.
    int keyShift = 0; // tropic: Octave Shift and Transpose, which have moved voice.note (fixes.py, "Octave Shift and Transpose move the key")
    float wavetableSymmetry = 0.0F; // Phase warp (-1 to 1).
    int wavetableUnison = 1; // Playback oscillators per note (1 to 5).
    float normalizedUnison = 0.0F; // Apply modulation before rounding the stored value to voices.
    float wavetableDetune = 0.1F; // Up to 85 cents between adjacent playback oscillators.
    float wavetableStereoSpread = 0.0F; // From mono to full stereo spread (0 to 1).
    std::array<int, 2> fmModulators {}; // Zero is None. Other values select source slots 1 to 6.
    std::array<float, 2> fmAmounts {}; // Per-source phase modulation depth (0 to 1).
    std::size_t ringModSource = 0; // Zero-based source slot that supplies the ring carrier.
    float ringModAmount = 0.0F; // Ring modulation depth (0 to 1).
    float grainStartRandomDepth = 0.0F; // Start position variation (0 to 1).
    float granularSamplerIndex = 0.0F; // Normalized region index (0 to 1).
    bool mpeSlideRelative = true;
    float mpePitchBendRange = 48.0F; // Positive semitone limit.
    MpeSourceModulation mpe;
    PerformanceSourceModulation performance;
    ContinuousModulation sourceControl; // Wavetable Position or Granular Grain Tilt for the active type.
    FilterConfig filter; // Copied settings for the filter before the source sends.
    const RuntimeModulationRoute* noteModulationRoutes = nullptr;
    std::size_t noteModulationRouteCount = 0;
    std::size_t noteModulationTarget = 0;
    RuntimeRouteCache* globalRouteCache = nullptr; // Borrowed from the preset processor for audio callbacks.
    const RuntimeKeytracking* keytracking = nullptr;
    const bool* multiModBipolar = nullptr;
    std::array<bool, 4> randomiseBipolar {};
    std::array<bool, 5> lfoBipolar {};
    bool flipFlopBipolar = false;
    std::array<float, 5> sourceSendValues {};
    std::array<std::array<float, 3>, 2> filterSendValues {};
    bool ampAttackRouted = false;
    bool ampReleaseRouted = false;
    bool ampSustainRouted = false;
    bool ampDecayRouted = false;
    bool ampPluckWidthRouted = false;

    // Control thread. Returns false if this source requires an asset and has no usable asset.
    // Reads borrowed data without allocation. It cannot fail.
    [[nodiscard]] bool hasUsableAsset() const noexcept;
};

/**
 * The five normalized MPE values of one voice.
 * Strike, Press, and Lift run from 0 to 1. Glide runs from -1 to 1.
 * Slide runs from 0 to 1 in Absolute mode and from -1 to 1 in Relative mode.
 * Any thread can copy these values without failure.
 */
struct MpeVoiceValues
{
    float strike = 0.0F;
    float glide = 0.0F;
    float slide = 0.0F;
    float press = 0.0F;
    float lift = 0.0F;
};

/**
 * tropic: how a touch (bend, slide or press) reaches a new value, as Studio Player plays it: on a straight line of
 * touchGlideSeconds, started afresh from where it is at each new value (fixes.py, "touch glide"). Equator 1's closes the
 * gap by the same share all the time instead, fast at first (fixes.py, "Equator 1's touches settle").
 */
inline constexpr double touchGlideSeconds = 0.0182, legacyTouchSeconds = 0.010;
struct TouchGlide
{
    float to = 0.0F, step = 0.0F, share = 0.0F;
    std::uint32_t left = 0;
    void start (float& value, const float target, const double sampleRate, const bool legacy) noexcept
    {
        if (left != 0 ? target == to : target == value)
            return;
        if (legacy)
        {
            to = target;
            left = 1;
            share = static_cast<float> (1.0 - std::exp (-1.0 / (legacyTouchSeconds * sampleRate)));
            return;
        }
        share = 0.0F;
        const auto frames = static_cast<std::uint32_t> (touchGlideSeconds * sampleRate + 0.5);
        to = target;
        left = frames;
        if (frames == 0)
            value = target;
        else
            step = (target - value) / static_cast<float> (frames);
    }
    bool next (float& value) noexcept   // one sample on: true while the value moves
    {
        if (left == 0)
            return false;
        if (share != 0.0F)
        {
            value += (to - value) * share;
            if (std::abs (to - value) < 1.0e-3F)   // a tenth of a percent: seven times the time constant after a full move
            {
                value = to;
                left = 0;
            }
            return true;
        }
        value = --left == 0 ? to : value + step;
        return true;
    }
};

/** The fixed MPE voice capacity. Any thread can read it without failure. */
inline constexpr std::size_t mpeVoiceCount = 16;

/**
 * One fixed-voice MPE state snapshot.
 * The processor writes no external state and owns no storage.
 * The caller can copy it from the audio thread without failure.
 */
struct MpeVoiceSnapshot
{
    bool active = false;
    int channel = 0;
    int note = 0;
    MpeVoiceValues values;
    int tuningCents = 0;
};

/**
 * Shared global route results. The preset processor owns it and advances it on the audio thread.
 * Any thread can copy it. Audio access never allocates or fails.
 */
struct RuntimeRouteCache
{
    struct Entry
    {
        std::uint64_t generation = 0;
        std::uint64_t frame = 0, change = 0;
        float base = 0.0F, existing = 0.0F, result = 0.0F, previous = 0.0F;
    };
    std::uint64_t generation = 1;
    std::uint64_t change = 1;
    std::array<float, 5> performance {};
    std::array<std::array<Entry,
        runtimeDestinationCount + 8>, mpeVoiceCount> voices {};
};

/**
 * Fixed output modulation inputs for preset voices.
 * Bases are linear mixer gains. A routed output adds its curve and weight result.
 * The caller owns this value and the audio thread can copy it without failure.
 */
struct SourceOutputModulation
{
    std::array<float, 3> bases {};
    std::array<float, 3> normalizedBases {};
    std::array<ModulationCurve, 3> curves {};
    std::array<float, 3> weights {};
    std::array<bool, 3> routed {};
    EnvelopeSettings envelope2;
    WeightedCurve strikeEnvelope2;
    ContinuousModulation filter1Cutoff;
    WeightedCurve slideCutoff;
    bool usesEnvelope2 = false;
};

/** One source contribution to a preset voice. The audio thread copies it without failure. */
struct SourceVoiceFrame
{
    std::uint64_t serial = 0;
    int note = 60;
    float left = 0.0F, right = 0.0F;
    float fmLeft = 0.0F, fmRight = 0.0F;
    std::array<std::array<float, 10>, 2> filterOffsets {};
    std::array<float, 2> cutoffOffsets {};
    // tropic: Equator 2's are set only where a step of the note begins, for its end (fixes.py, "a cutoff goes in straight lines of Hz")
    std::array<float, 2> cutoffStarts {};
    std::array<float, 2> resonanceEnds {}, resonanceStarts {};   // tropic: (fixes.py, "a resonance goes in straight lines")
    bool stepBegins = false;
    bool sourceRendered = false;
    float slide = 0.0F;
    std::array<float, 3> outputGains {};
    float ringModAmount = 0.0F;
    float dry = 0.0F;   // tropic: the voice's sample before its pan (fixes.py, "the ring's product panned once")
    std::array<float, 5> sourceSendOffsets {};
    std::array<std::array<float, 3>, 2> filterSendOffsets {};
};

/**
 * One channel MIDI event for one process block. The event owns no message storage.
 * Events enter processBlock in sample-offset order. The default channel is MIDI channel 1.
 * NoteOn and NoteOff use note and velocity. ControlChange uses controller and value.
 * PitchBend and ChannelPressure use value. Pitch bend runs from 0 to 16383.
 * local marks a note that the Solstice editor owns. Invalid values are ignored.
 * stream groups member channels or separates Standard channels and local notes.
 * presetVoice and presetSerial are preset-processor annotations for a new strike.
 * performanceSerial and performanceLayer scope scheduled releases and gestures to one strike.
 * NoteOn velocity zero acts as NoteOff for the same owner.
 * localQuarterToneRequest selects the local +50 cent target. capture resolves it
 * into tuningCents once. hasTuningTable preserves the strike's profile for generated
 * notes. tuningCents applies to this strike when pitch keytracking is on.
 */
struct MidiEvent
{
    enum class Type
    {
        NoteOn,
        NoteOff,
        PitchBend,
        ControlChange,
        ChannelPressure,
        AllNotesOff,
        AllSoundOff,
        Reset,
        MidiOverflow
    };

    // tropic (speed): a touch only sets off on its way, and what it drives follows on the grid
    [[nodiscard]] bool touch() const noexcept
    {
        return type == Type::PitchBend || type == Type::ChannelPressure
            || (type == Type::ControlChange && controller == 74);
    }

    Type type = Type::NoteOn;
    std::size_t sampleOffset = 0;
    int note = 60;
    int velocity = 100;
    int channel = 1;
    int controller = 0;
    int value = 0;
    bool local = false;
    std::uint8_t stream = 0;
    std::int8_t presetVoice = -1;
    std::uint64_t presetSerial = 0;
    std::uint64_t performanceSerial = 0;
    std::int8_t performanceLayer = -1;
    bool localQuarterToneRequest = false;
    int tuningCents = 0;
    bool hasTuningTable = false;
    std::array<std::int16_t, 12> tuningCentsTable {};
};

/**
 * Realtime source processor contract. The processor owns all voice state.
 * The caller destroys it after audio callbacks stop. prepare, configure, and
 * reset run outside callbacks. processBlock runs only on the audio thread.
 * prepare and configure clamp invalid values. processBlock never throws and
 * allocates no memory.
 */
class Processor
{
public:
    // Destroys the processor. The owner must stop callbacks first.
    virtual ~Processor() = default;

    // Control thread. Prepares timing at one positive sample rate. Can throw std::bad_alloc.
    virtual void prepare (double sampleRate) = 0;

    // Control thread. Copies config and borrows decoded assets. Can throw std::bad_alloc.
    virtual void configure (const SourceProcessorConfig& config) = 0;

    // Control thread. Clears voices and their random state. It cannot fail.
    virtual void reset() noexcept = 0;

    // Audio thread. Overwrites output. Invalid events are ignored.
    virtual void processBlock (
        float* left,
        float* right,
        std::size_t sampleCount,
        const MidiEvent* events,
        std::size_t eventCount) noexcept = 0;
};

/**
 * Fixed eight-voice processor for generated and decoded sources.
 * The processor owns voice state and borrows decoded assets. The caller owns the output buffers.
 * Control calls run outside audio callbacks. The owner destroys the processor after callbacks stop.
 * Realtime calls never throw.
 */
class SourceProcessor final : public Processor
{
public:
    // Control thread. Allocates fixed processor state and wavetables.
    // Construction can throw std::bad_alloc.
    SourceProcessor();

    // Control thread. Releases state after callbacks stop. Does not throw.
    ~SourceProcessor() override;

    SourceProcessor (const SourceProcessor&) = delete;
    SourceProcessor& operator= (const SourceProcessor&) = delete;

    // Control thread. Rates below 1 Hz or nonfinite rates use 48 kHz.
    // If source filter allocation fails, std::bad_alloc leaves the previous rate active.
    void prepare (double sampleRate) override;

    // Control thread. Changes involving Sampler or Granular clear the voices.
    // If allocation fails, std::bad_alloc leaves the previous configuration active.
    void configure (const SourceProcessorConfig& config) override;

    // Control thread. Clears voices and their random state. It cannot fail.
    void reset() noexcept override;

    // Audio thread. Overwrites stereo output and never allocates.
    void processBlock (
        float* left,
        float* right,
        std::size_t sampleCount,
        const MidiEvent* events,
        std::size_t eventCount) noexcept override;

    // Audio thread. Copies one voice state without allocation. Returns false for an invalid voice index.
    [[nodiscard]] bool voiceSnapshot (
        std::size_t voice, MpeVoiceSnapshot& output) const noexcept;

private:
    friend class PresetProcessor;

    // Audio thread. Copies performance values and updates active voice pitches. Cannot fail.
    void beginPresetBlock (const std::array<float, 5>& performance, double tempoBpm) noexcept;

    // Audio thread. Applies one event annotated by PresetProcessor. It cannot fail or allocate.
    void processPresetEvent (const MidiEvent& event, bool hasRoutes, bool routedAttack) noexcept;

    // tropic: audio thread. A mono legato sound hands a held voice to a new key: its envelopes go on and its pitch glides
    // there in `seconds`, answering from then on to `newSerial` and to the new key's tuning (fixes.py, "mono and the
    // voice cap"). It cannot fail or allocate.
    void legatoMove (std::size_t voice, std::uint64_t serial, std::uint64_t newSerial, int channel, int note, bool local,
                     int tuningCents, double seconds) noexcept;

    // tropic: audio thread. A note's touch moved along its line: what it drives is worked out afresh (fixes.py, "touch glide").

    // Audio thread. Returns the last Amp Envelope output of a preset voice, or zero for an inactive voice.
    [[nodiscard]] float presetAmpEnvelope (std::size_t voice) const noexcept;

    // Audio thread. Returns the cutoff position last applied by this source
    // filter to one voice. No value means that the voice has no enabled filter.
    // It cannot fail or allocate.
    [[nodiscard]] std::optional<float> presetFilterCutoff (
        std::size_t voice) const noexcept;
    // Audio thread. Returns the normalized Resonance and Drive last applied by this
    // source filter. A hidden control gives no value. It cannot fail or allocate.
    [[nodiscard]] std::optional<float> presetFilterResonance (
        std::size_t voice) const noexcept;
    [[nodiscard]] std::optional<float> presetFilterDrive (
        std::size_t voice) const noexcept;

    // Audio thread. Returns the normalized source Level and Pan positions last
    // applied by one voice. No value means that the voice is inactive.
    // It cannot fail or allocate.
    [[nodiscard]] std::optional<float> presetLevelPosition (
        std::size_t voice) const noexcept;
    [[nodiscard]] std::optional<float> presetPanPosition (
        std::size_t voice) const noexcept;

    // Audio thread. Returns the Wavetable Position and Symmetry dial positions
    // last applied by one Wavetable voice. A hidden or inactive control gives
    // no value. It cannot fail or allocate.
    [[nodiscard]] std::optional<float> presetWavetablePosition (
        std::size_t voice) const noexcept;
    [[nodiscard]] std::optional<float> presetWavetableSymmetry (
        std::size_t voice) const noexcept;

    // Audio thread. Fills the fixed voice slots from the current note-owned modulation values.
    // Preset sources keep the same note slots even when a sample ends or has no region.
    // tropic (speed): it writes into output, which the caller keeps from sample to sample and gives back as this call
    // left it: only the slots that sound, or did a sample ago, are cleared. This call cannot allocate or fail.
    // leads has a bit for every slot whose cutoffOffsets and outputGains the caller reads; in the others they are left as they were.
    void renderPresetFrame (
        const SourceOutputModulation& modulation, bool hasRoutes,
        const std::array<VoiceModulationFrame, mpeVoiceCount>& noteValues,
        const std::array<
            const std::array<SourceVoiceFrame, mpeVoiceCount>*, 2>& fmSources,
        std::uint32_t leads,
        std::array<SourceVoiceFrame, mpeVoiceCount>& output) noexcept;
    // tropic (speed): audio thread. A bit for every voice slot that sounds.
    [[nodiscard]] std::uint32_t activeVoices() const noexcept;
    // tropic (speed): audio thread. The voices whose grain settings are read again in this sample (readGrainSettings), as bits.
    [[nodiscard]] std::uint32_t grainsDue() const noexcept;
    [[nodiscard]] bool playsGrains() const noexcept;   // tropic: (fixes.py, "an LFO goes in steps")

    // Audio thread. Takes the held notes of a previous processor after a settings change.
    // same is the previous processor of this source, or null if it was silent. peers are the
    // previous processors of all audible sources. A voice keeps its phase and envelope if its
    // source type and sample region stay the same. Another held note starts again in the same
    // slot. This call cannot allocate or fail.
    void adoptPresetVoices (const SourceProcessor* same,
                            const std::array<const SourceProcessor*, 6>& peers) noexcept;

    class Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace solstice::synth
