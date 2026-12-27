#pragma once

#include "EffectRack.h"
#include "FilterProcessor.h"
#include "LiveOutput.h"
#include "MidiTransformer.h"
#include "Modulation.h"
#include "SourceProcessor.h"

#include <array>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace solstice::preset
{
class PresetDocument;
}

namespace solstice::synth
{
/**
 * A borrowed sample or region map. A nonempty map takes priority over the single sample.
 * Any thread can copy this value without failure.
 */
struct ResolvedSample
{
    const DecodedAudio* audio = nullptr;
    const SampleRegion* regions = nullptr;
    std::size_t regionCount = 0;
};

/**
 * Finds immutable decoded assets by their exact preset IDs. Empty results mean unavailable.
 * Only the control thread calls the resolver. The caller owns the resolver and its assets.
 * Keep region maps alive through processor construction. Keep decoded assets alive until the processor stops and is destroyed.
 */
class AssetResolver
{
public:
    virtual ~AssetResolver() = default;

    // The resolver must not retain the ID views. Resolver exceptions propagate to the control thread.
    [[nodiscard]] virtual const DecodedWavetable* resolveWavetable (std::string_view id) const = 0;
    [[nodiscard]] virtual ResolvedSample resolveSample (std::string_view instrumentId) const = 0;
};

/**
 * One source slot. This value owns its IDs and scalar values and borrows its decoded assets.
 * The sends give linear gains in order: Filter 1, Filter 2, FX 1, FX 2, Dry.
 * This value contains no voice state. An ID can remain unresolved on an inactive signal path.
 */
struct RuntimeSource
{
    SourceProcessorConfig config;
    bool enabled = false;
    bool muted = false;
    bool solo = false;
    float coarseSemitones = 0.0F;
    float fineCents = 0.0F;
    std::string wavetableId;
    std::string instrumentId;
    std::array<float, 5> sends {};
    std::array<float, 5> sendValues {};
};

/** Supported graphs for the shared filters. Any thread can copy this value without failure. */
enum class FilterRouting { Serial, Parallel, Summed, Mixed };

/**
 * Copied source shapes and settings shared by RuntimePreset copies.
 * The control thread prepares this value before audio starts and never changes
 * it after publication. Audio threads only read it and cannot fail.
 */
struct RuntimeModulationSources
{
    std::array<RuntimeKeytracking, 4> keytracking;
    std::array<RuntimeMultiMod, 2> multiMods;
    std::array<EnvelopeSettings, 4> envelopes;
    std::array<RuntimeLfo, 5> lfos;
    std::array<RuntimeMath, 4> maths;
    std::array<bool, 4> envelopeCompiled {};
    std::array<bool, 5> lfoCompiled {};
    std::array<bool, 4> mathCompiled {};
    std::array<bool, 4> randomiseBipolar {};
    bool flipFlopBipolar = false;
};

/**
 * The control thread owns these compiled values. The preset does not retain the document or resolver.
 * The filters and their sends use the order Filter 1, then Filter 2.
 * Each filter sends its output to FX 1, FX 2, and Dry in that order.
 * The preset gain is linear and stays separate from the live master level.
 * Effects use slots 1 to 6 for FX 1 and slots 7 to 12 for FX 2.
 * The output gains use FX 1, FX 2, and Dry in that order.
 * Copying the preset can throw std::bad_alloc. Copies borrow the same assets.
 */
struct RuntimePreset
{
    std::array<RuntimeSource, 6> sources;
    std::array<FilterConfig, 2> filters;
    std::array<std::array<float, 3>, 2> filterSends {};
    std::array<std::array<float, 3>, 2> filterSendValues {};
    std::array<float, 2> filterInputGains {};
    bool oneOutput = false;   // tropic: fixes.py, "Equator 1's one chain"
    int keyShift = 0;   // tropic: semitones that Octave Shift and Transpose move each key (fixes.py, "Octave Shift and Transpose move the key")
    std::array<float, 5> ringModSends {};
    std::array<float, 5> ringModSendValues {};
    FilterRouting filterRouting = FilterRouting::Parallel;
    std::array<float, 3> outputGains {};
    std::array<float, 3> outputValues {};
    float presetGain = 1.0F;
    EnvelopeSettings ampEnvelope, envelope2;
    float lfo1Level = 0.0F, lfo1Hz = 4.0F;
    MpeTransferCurves mpeCurves;
    bool mpeSlideRelative = true;
    float mpePitchBendRange = 48.0F;
    // tropic: Studio's Voice Mode (0 poly, 1 mono retrigger, 2 mono legato), Voice Count and Portamento Duration (fixes.py,
    // "mono and the voice cap")
    int voiceMode = 0;
    int voiceCount = 16;
    float portamento = 0.0F;
    std::shared_ptr<RuntimeModulationSources> noteSources;
    std::array<RuntimeModulationRoute, maxRuntimeRoutes> modulationRoutes;
    std::size_t modulationRouteCount = 0;
    std::array<RuntimeModulationModule, 15> modulationOrder {};
    std::size_t modulationOrderCount = 0;
    std::array<float, 5> macroDefaults {};
    RuntimeEffectChain effects;
    // A stable hash of the preset UUID. A different value starts effect state from the new targets.
    std::uint64_t presetIdentity = 0;
    // A hash of the preset values that set the effects. Equal values let a new processor keep the effect state.
    std::uint64_t effectsIdentity = 0;
};

/**
 * Live performance controls and one copied note configuration.
 * The audio thread reads the snapshot at block entry. The value owns no state.
 */
struct PerformanceSnapshot
{
    float macro1 = 0.0F;
    float macro2 = 0.0F;
    float macro3 = 0.0F;
    float x = 0.0F;
    float y = 0.0F;
    // Normalized Volume value. It applies only when masterEnabled is true.
    float master = 1.0F;
    bool masterEnabled = false;
    double tempoBpm = 120.0;
    // The DAW transport at the first frame of this processor block. The desktop application keeps the stopped default.
    PerformanceTransport transport;
    PerformanceConfig config;
    // Active previews replace their bases at block entry. The audio thread ignores stale or invalid updates.
    std::array<EffectSlotPreview, 12> previews {};
    // One resolved pitch table and its mode revision at the audio block boundary.
    TuningSettings tuning;
    bool hasTuning = false;
};

/** Identifies a compile error. Any thread can copy this value without failure. */
enum class RuntimePresetError
{
    InvalidDocument,
    UnsupportedSourceType,
    UnsupportedFilterRouting,
    UnsupportedEffectType,
    UnsupportedEffectRouting,
    UnsupportedEffectSetting,
    EffectStorageLimitExceeded,
    UnsupportedEnvelopeRule,
    UnsupportedEnvelope2Rule,
    UnsupportedCurveShape,
    UnsupportedModulationRule,
    UnsupportedRoute,
    DuplicateRoute,
    RouteLimitExceeded,
    MissingAsset
};

/**
 * The compile result owns its diagnostics and, on success, its runtime preset.
 * A diagnostic gives a one-based source, effect slot, or MODMATRIX route.
 * Zero means the location does not apply. Field names the rejected parameter,
 * expression, route part, or preset import error. A curve error describes the
 * first rejected shape.
 * The asset ID is empty if the preset has no reference. Copying can throw std::bad_alloc.
 */
struct RuntimePresetResult
{
    struct Diagnostic
    {
        RuntimePresetError error;
        std::size_t source;
        std::string assetId;
        std::size_t effectSlot = 0;
        std::size_t route = 0;
        std::string field;
        ModulationCurveError curve = ModulationCurveError::None;
    };

    std::optional<RuntimePreset> preset;
    std::vector<Diagnostic> diagnostics;

    // Control thread. Formats the first diagnostic or a generic failure message.
    // Borrows the compiled document for route IDs. Allocation failures propagate.
    [[nodiscard]] std::string errorMessage (const preset::PresetDocument& document) const;
};

/**
 * Compiles one preset on the control thread. It reads no files. Supported
 * Equator 1 formats translate in memory. Equator2 formats supported by
 * preset::upgradeTo2011 compile from their 2.0.11 copy. Other formats give InvalidDocument.
 * The compiler applies mute and solo before it resolves assets on audible paths.
 * If compilation reports an error, the result has no runtime preset.
 * Allocation and resolver exceptions propagate.
 */
[[nodiscard]] RuntimePresetResult compileRuntimePreset (
    const preset::PresetDocument& document, const AssetResolver& assets);

/**
 * Lists, in sorted order, the parameter IDs that the runtime compiler can read for this document.
 * The list includes the settings of each source, filter, and effect type, not only the current types.
 * Asset, route, and expression curve edits are not parameters and are not in the list.
 * Call it off the audio thread. It reads no files. Allocation errors propagate.
 */
[[nodiscard]] std::vector<std::string> runtimePresetParameterIds (const preset::PresetDocument& document);

/**
 * Returns true if the compiled preset has an active shared filter at index 0
 * (Filter 1) or 1 (Filter 2). It uses the same filter rule as
 * compileRuntimePreset, so a false result means that the processor creates no
 * filter and its fields cannot change the sound. Unplayable documents and
 * other indexes give false. Any thread can call it. It reads no files and
 * resolves no assets. Allocation errors propagate.
 */
[[nodiscard]] bool runtimeFilterEnabled (const preset::PresetDocument& document, std::size_t filter);

/**
 * One stereo block of 512 frames. The caller owns both channels.
 * Any thread can copy the block without failure. Do not read it during writes.
 */
struct StereoBlock
{
    static constexpr std::size_t frames = 512;
    std::array<float, frames> left {};
    std::array<float, frames> right {};
};

/**
 * Six source processors, two shared filter lanes, and three output buses.
 * This object owns the copied configuration, voices, filter and effect state, and buffers.
 * The caller owns the immutable decoded assets.
 * The caller must stop callbacks before reset or destruction.
 */
class PresetProcessor
{
public:
    // Control thread. Copies the runtime configuration and prepares the sources and filters at sampleRate.
    // Rates outside 1 to 384,000 Hz use 48 kHz. Construction can throw std::bad_alloc.
    explicit PresetProcessor (const RuntimePreset& preset, double sampleRate);

    // Control thread. Clears the voices, their random state, and the filter and effect state. It cannot fail.
    void reset() noexcept;

    // tropic: the effects stand still for the first `frames` frames of each block to come
    // (StereoBlock::frames or more: all of it), their clocks and tails held, and the voices pass them as they are;
    // 0, as at first, lets them run. Studio Player's effects stand still in silence after a load (fixes.py, "the
    // effects can stand still"); the lab's renderer uses it to play its takes as they were made. Audio thread.
    void setEffectsStill (std::size_t frames) noexcept { effectsStill = frames; }
    std::size_t effectsStill = 0;
#define TROPIC_FX_STILL 1

    // Audio thread. Overwrites one complete or partial block. It borrows sorted
    // MIDI events for this call. It ignores invalid events and events outside
    // the requested frames. Frame counts above 512 stop at 512. It cannot fail
    // or allocate.
    void processBlock (StereoBlock& output, const MidiEvent* events = nullptr,
                       std::size_t eventCount = 0,
                       std::size_t frameCount = StereoBlock::frames) noexcept;

    // Audio thread. Applies the copied performance snapshot to one block.
    // It never allocates and ignores invalid normalized values.
    void processBlock (StereoBlock& output, const MidiEvent* events,
                       std::size_t eventCount, std::size_t frameCount,
                       const PerformanceSnapshot& performance) noexcept;

    // Audio thread, before the first block of this processor. Takes the held notes of previous
    // after a settings change, so the notes continue with the new settings. Voices and filters keep
    // their state when their type stays the same. Matching effects take their state and tails.
    // Pad settings and histories stay separate from the preset. Previous must stop and is left valid.
    // A different sample rate takes nothing. It cannot fail or allocate.
    void adoptVoicesFrom (PresetProcessor& previous) noexcept;

    // Any thread. Returns the prepared sample rate. It cannot fail.
    [[nodiscard]] double sampleRate() const noexcept { return rate; }
    // Audio thread. Reports a refused key or MIDI batch since reset. It cannot fail.
    [[nodiscard]] bool performanceLimitReached() const noexcept;
    // Audio thread. Copies the layer steps and the scheduled pitches that sound now. It cannot fail or allocate.
    void performanceActivity (PerformanceActivity& out) const noexcept;
    // Audio thread, after a block. Returns the sampled per-voice destinations of the last frame
    // and the applied shared effect mixes. reset clears it. It cannot fail or allocate.
    [[nodiscard]] LiveDestinationValue liveDestination() const noexcept { return stagedDestination; }
    // Audio thread. Returns the number of source cutoff values read for live
    // destination feedback since reset. It cannot fail or allocate.
    [[nodiscard]] std::size_t liveSourceCutoffReadsForTesting() const noexcept
    {
        return liveSourceCutoffReads_;
    }
    // Audio thread. Returns the number of source Resonance values read for live
    // destination feedback since reset. It cannot fail or allocate.
    [[nodiscard]] std::size_t liveSourceResonanceReadsForTesting() const noexcept
    {
        return liveSourceResonanceReads_;
    }
    // Audio thread. Returns the number of source Drive values read for live
    // destination feedback since reset. It cannot fail or allocate.
    [[nodiscard]] std::size_t liveSourceDriveReadsForTesting() const noexcept
    {
        return liveSourceDriveReads_;
    }
    // Audio thread. Returns the number of source Level values read for live
    // destination feedback since reset. It cannot fail or allocate.
    [[nodiscard]] std::size_t liveSourceLevelReadsForTesting() const noexcept
    {
        return liveSourceLevelReads_;
    }
    // Audio thread. Returns the number of source Pan values read for live
    // destination feedback since reset. It cannot fail or allocate.
    [[nodiscard]] std::size_t liveSourcePanReadsForTesting() const noexcept
    {
        return liveSourcePanReads_;
    }
    // Audio thread. Returns the number of source Wavetable Position and
    // Symmetry values read for live feedback since reset. It cannot fail.
    [[nodiscard]] std::size_t liveSourceWavetablePositionReadsForTesting() const noexcept
    {
        return liveSourceWavetablePositionReads_;
    }
    [[nodiscard]] std::size_t liveSourceWavetableSymmetryReadsForTesting() const noexcept
    {
        return liveSourceWavetableSymmetryReads_;
    }

private:
    bool sourceActive (std::size_t source) const noexcept;
    // tropic: every voice starts from the same seed (fixes.py, "random per note")
    static std::array<std::uint64_t, mpeVoiceCount> freshVoiceRandom() noexcept
    {
        std::array<std::uint64_t, mpeVoiceCount> seeds;
        seeds.fill (1);
        return seeds;
    }
    struct StreamModulationState
    {
        bool nextFlipFlop = true;   // tropic: the first note is the high one (fixes.py, "random per note")
    };
    struct MultiModPlayhead
    {
        double position = 0.0;
        bool release = false;
        bool complete = false;
        bool begun = false;   // tropic: (fixes.py, "grains read a Multi-mod a step ahead")
        double ticks = 0.0;   // tropic: since the note began, and the step it is on, from where to where (fixes.py, "a Multi-mod goes in steps")
        double step = -1.0;
        double seen = 0.0;
        float from = 0.0F;
        float to = 0.0F;
    };
    struct LfoPlayhead
    {
        double phase = 0.0;
        double age = 0.0;
        float sample = 0.0F;
        float target = 0.0F;   // tropic: where the Random shape is going (fixes.py, "random LFO shapes")
        double turn = 0.0;   // tropic: what it moves on by in a sample (fixes.py, "an LFO goes in steps")
        float stepped = 0.0F;   // where a random shape stood at the last step (fixes.py, "random LFOs draw from Studio's list")
    };
    struct MathState
    {
        float previous = 0.0F;
        bool valid = false;
    };
    struct MpeCache
    {
        bool valid = false;
        std::array<float, 5> inputs {};
        std::array<std::array<float, 4>, 5> values {};
        // tropic: a touch on its way: what its four curves gave and what they give where it goes (fixes.py, "a touch's curve bends where it goes, not its way")
        std::array<std::array<float, 4>, 3> from {}, to {};
        std::array<float, 3> target {};
        std::array<std::uint32_t, 3> left {};
    };
    struct NoteModulationState
    {
        bool active = false;
        bool release = false;
        int channel = 0;
        int note = 60;
        bool local = false;
        std::uint8_t stream = 0;
        std::uint64_t serial = 0;
        float strike = 0.0F;
        float glide = 0.0F;
        int slideOrigin = 64;
        bool slideOriginPending = false;
        float slide = 0.0F;
        float press = 0.0F;
        float lift = 0.0F;
        std::array<TouchGlide, 3> touch {};   // tropic: glide, slide and press on their way (fixes.py, "touch glide")
        std::array<float, 4> randomise {};
        bool flipFlop = false;
        std::array<MultiModPlayhead, 2> multiMod;
        std::array<VoiceEnvelope, 4> envelopes;
        std::array<float, 4> heldLevels {};   // tropic: as above
        int firstNote = -1;   // tropic: how far into its first note ever this voice is (fixes.py, "Equator 1's note starts")
        double noteTicks = 0.0;   // tropic: samples since the note began (fixes.py, "a note's Multi-mods fade in")
        std::array<float, 4> heldSustains {};   // tropic: fixes.py, "Equator 1's lift"
        std::array<LfoPlayhead, 5> lfos;
        struct LfoLine { double step = -1.0; float shape = 0.0F, fade = 1.0F, from = 0.0F, to = 0.0F; };
        std::array<LfoLine, 5> lfoLines;   // tropic: (fixes.py, "an LFO goes in steps")
        std::array<MathState, 4> maths;
        // tropic: what each modulator gave last, for the wires from one to itself (fixes.py, "a modulator that drives itself")
        std::array<float, 4> lastEnvelopes {};
        std::array<float, 5> lastLfos {};
        std::array<float, 4> lastMaths {};
        std::array<float, 2> lastMultiMods {};
    };

    void stepMultiMod (std::size_t lane, MultiModPlayhead& playhead, float requestedFrequency, double samples) const noexcept;   // tropic: as above
    void settleMultiMod (std::size_t lane, MultiModPlayhead& playhead, float requestedFrequency) const noexcept;   // tropic: (fixes.py, "a Multi-mod goes in steps")
    [[nodiscard]] MidiEvent annotateModulationEvent (const MidiEvent& event) noexcept;
    [[nodiscard]] MidiEvent captureTuningCents (const MidiEvent& event) noexcept;
    void releaseModulationChannel (int channel, bool allSoundOff) noexcept;
    [[nodiscard]] float modulationSourceValue (
        const RuntimeModulationRoute& route, const NoteModulationState* voice,
        const VoiceModulationFrame& values,
        const PerformanceSnapshot& performance, bool& bipolar) const noexcept;
    // tropic (speed): fills frames, which the caller keeps from sample to sample; a voice that does not sound has only
    // its first few fields written, so only one that did a sample ago is cleared
    void modulationFrames (const PerformanceSnapshot& performance, bool effectControl,
                           std::array<VoiceModulationFrame, mpeVoiceCount>& frames) noexcept;
    void advanceModulation (
        const PerformanceSnapshot& performance,
        const std::array<VoiceModulationFrame, mpeVoiceCount>& frames,
        const std::array<float, maxRuntimeRoutes>& globalMacroOffsets) noexcept;

    std::array<SourceProcessor, 6> sources;
    std::array<bool, 6> configuredSources {};
    std::array<bool, 6> sourceWavetableAvailable {};
    std::array<bool, 6> sourceFilterCutoffEnabled {};
    double rate = 48000.0;
    std::uint64_t presetIdentity = 0;
    std::uint64_t effectsIdentity = 0;
    std::unique_ptr<EffectRack> effects;
    std::array<std::array<std::unique_ptr<FilterProcessor>, 2>, mpeVoiceCount> filters;
    std::array<std::uint64_t, mpeVoiceCount> filterVoiceSerials {};
    struct FilterRing   // tropic: fixes.py, "Equator 1's filters ring on"
    {
        int left = 0, note = 60;   // samples still to go once it is quiet
        std::array<float, 3> gains {};
        std::array<float, 2> cutoffOffsets {};
        std::array<std::array<float, 10>, 2> filterOffsets {};
        std::array<std::array<float, 3>, 2> filterSendOffsets {};
    };
    std::array<FilterRing, mpeVoiceCount> filterRings {};
    struct ResonanceLine   // tropic: (fixes.py, "a resonance goes in straight lines")
    {
        float at = 0.0F, to = 0.0F, step = 0.0F;
        int left = 0;
        bool led = false;
    };
    std::array<std::array<ResonanceLine, 2>, mpeVoiceCount> resonanceLines {};
    std::array<StereoBlock, 3> outputBuses;
    std::array<std::array<float, 5>, 6> sourceSends {};
    std::array<std::array<float, 5>, 6> sourceSendValues {};
    std::array<std::array<int, 2>, 6> sourceFmModulators {};
    std::array<std::size_t, 6> ringModSources {};
    std::array<float, 5> ringModSends {};
    std::array<float, 5> ringModSendValues {};
    bool ringModRouted = false;
    std::array<std::size_t, 6> sourceRenderOrder {};
    std::size_t sourceRenderCount = 0;
    // tropic: a modulator played later in the order than a source it modulates (a loop of FM, or a source on itself)
    // is heard as it was a sample before; Solstice heard it as silence
    std::array<bool, 6> sourceFeedsBack {};
    std::array<std::array<SourceVoiceFrame, mpeVoiceCount>, 6> lastSourceFrames {};
    std::array<std::array<float, 3>, 2> filterSends;
    std::array<std::array<float, 3>, 2> filterSendValues;
    std::array<float, 2> filterInputGains;
    bool oneOutput = false;   // tropic: as above
    FilterRouting filterRouting;
    int keyShift = 0;   // tropic: fixes.py, "Octave Shift and Transpose move the key"
    float routingFeedbackBase = 0.0F;
    bool routingFeedbackEnabled = false;
    bool routingFeedbackRouted = false;
    SourceOutputModulation outputModulation;
    struct EffectModulation
    {
        bool routed = false;
        WeightedCurve utilityGain;
        std::array<WeightedCurve, 11> grainDelay;
        std::array<WeightedCurve, 6> bitcrusher;
        std::array<WeightedCurve, 10> modelDelay;
        std::array<WeightedCurve, 7> simpleDistortion;
        WeightedCurve equalizerGain2;
        std::array<WeightedCurve, 6> simpleDelay;
        float baseSpeed = 0.0F, baseMix = 0.0F, baseDecay = 0.0F;
        float baseDepth = 0.0F, baseStereoWidth = 0.0F;
        float baseDensity = 0.0F, baseDampingGain = 0.0F;
        std::array<float, 11> baseGrainDelay {};
        float baseUtilityGain = 0.0F;
        std::array<float, 6> baseBitcrusher {};
        std::array<float, 10> baseModelDelay {};
        std::array<float, 7> baseSimpleDistortion {};
        std::array<float, 7> baseCompressor {};
        float baseEqualizerGain2 = 0.0F;
        std::array<float, 6> baseSimpleDelay {};
        WeightedCurve phaserMix;
        float basePhaserMix = 0.0F;
        WeightedCurve flangerMix;
        float baseFlangerMix = 0.0F;
        EffectType type = EffectType::Empty;
        std::array<std::uint8_t, 122> controls {};
        std::array<float, 122> bases {};
        std::array<float, 122> last {};
        std::size_t controlCount = 0;
    };
    static constexpr std::size_t effectSlotCount = 12;
    std::unique_ptr<EffectModulation[]> effectModulation;
    struct EffectHold { float value = 0.0F; bool valid = false; };
    std::array<std::array<EffectHold, runtimeDestinationCount>, effectSlotCount> effectHolds {};
    std::array<EffectHold, runtimeDestinationCount> feedbackHolds {};
    float lastSlide = 0.0F;
    float presetGain = 1.0F;
    std::array<RuntimeKeytracking, 4> keytracking;
    std::array<RuntimeMultiMod, 2> multiMods;
    std::array<EnvelopeSettings, 4> modulationEnvelopes;
    // tropic (speed): what an envelope that nothing is wired to comes to at a tempo, kept instead of worked out for every
    // voice and sample
    struct StillEnvelope
    {
        EnvelopeSettings settings;
        float wholeLevel = 0.0F, sustainLevel = 0.0F;
        double tempo = std::numeric_limits<double>::quiet_NaN();
        bool moves = false;
    };
    std::array<StillEnvelope, 4> stillEnvelopes;
    // tropic (speed): what a note's modulators gave at the last point of the grid. Nearly all that reads them looks there
    // only, so in between a modulator rests, unless something reads it at every sample (`everySample`: findEverySample)
    struct HeldModulation
    {
        std::array<EnvelopeSettings, 4> envelopes;   // of those that a wire moves
        std::uint64_t change = 0, at = 0;            // the route cache's counts then
    };
    std::array<HeldModulation, mpeVoiceCount> heldModulation;
    std::unique_ptr<std::array<VoiceModulationFrame, mpeVoiceCount>> heldFrames;
    struct EverySample
    {
        std::array<bool, 4> envelopes {}, maths {};
        std::array<bool, 5> lfos {};
        std::array<bool, 2> multiMods {};
        bool touches = false, effects = false;
    } everySample;
    bool cutoffsMove = false;   // tropic: a modulator is wired to a filter's cutoff (fixes.py, "a cutoff goes in straight lines of Hz")
    std::size_t modulationInterval = 20;
    void findEverySample() noexcept;
    std::array<RuntimeLfo, 5> lfos;
    std::array<RuntimeMath, 4> maths;
    std::array<bool, 4> envelopeCompiled {};
    std::array<bool, 5> lfoCompiled {};
    std::array<bool, 4> mathCompiled {};
    std::array<bool, 2> multiModBipolar {};
    bool grainsReadMultiMods = false;   // tropic: as above
    std::array<RuntimeModulationModule, 15> modulationOrder {};
    std::size_t modulationOrderCount = 0;
    std::unique_ptr<std::array<RuntimeModulationRoute, maxRuntimeRoutes>> modulationRoutes;
    std::size_t modulationRouteCount = 0;
    std::unique_ptr<RuntimeRouteCache> globalRouteCache;
    // Groups the routes by destination, so the audio loop reads only the routes of each destination.
    RuntimeRouteGroups routeGroups;
    std::array<bool, 4> randomiseBipolar {};
    bool flipFlopBipolar = false;
    std::array<StreamModulationState, 32> streams;
    std::array<int, 16> channelSlide {};
    std::array<float, 16> channelGlide {};
    std::array<float, 16> channelPress {};
    std::array<bool, 16> channelQuarterTone {};
    TuningSettings tuning;
    std::array<NoteModulationState, mpeVoiceCount> noteModulation;
    std::array<std::uint64_t, mpeVoiceCount> voiceRandom = freshVoiceRandom();   // tropic: each voice's own list of random numbers (fixes.py, "random per note")
    std::array<bool, mpeVoiceCount> modulationPlayed {};   // tropic: which voices have had a note (as above)
    std::unique_ptr<std::array<MpeCache, mpeVoiceCount>> mpeCache;
    std::array<MultiModPlayhead, 2> freeMultiMod;
    std::array<std::uint32_t, mpeVoiceCount> lfoDraws {};   // tropic: where each voice's list for its random LFOs has come to, and
    double freeLfoTicks = 0.0;   // samples since the preset began
    std::uint32_t freeLfoDraws = 0;   // one that no voice owns (fixes.py, "random LFOs draw from Studio's list")
    std::array<LfoPlayhead, 5> freeLfos;
    std::uint64_t nextModulationSerial = 0;
    double lastTempoBpm = 120.0;
    MpeTransferCurves mpeCurves;
    std::array<std::array<std::uint8_t, 4>, 5> mpeTwins {};   // tropic (speed): each touch curve's first equal, worked out in its place
    bool mpeSlideRelative = true;
    int voiceMode = 0, voiceCount = 16;   // tropic: as RuntimePreset's (fixes.py, "mono and the voice cap")
    float portamento = 0.0F;
    struct HeldKey   // tropic: a key a mono sound goes back to (fixes.py, "mono and the voice cap")
    {
        int channel = 0, note = 0, velocity = 0, tuningCents = 0;
        bool local = false;
        std::uint64_t serial = 0;
    };
    std::array<HeldKey, 16> heldKeys {};
    std::size_t heldKeyCount = 0;
    MidiTransformer midiTransformer;
    std::uint64_t performanceFrame = 0;
    std::array<bool, 2> filterCutoffRouted {};
    std::array<bool, 2> filterResonanceRouted {};
    std::array<bool, 2> filterDriveRouted {};
    std::array<bool, 6> sourceFilterCutoffRouted {};
    std::array<bool, 6> sourceFilterResonanceRouted {};
    std::array<bool, 6> sourceFilterDriveRouted {};
    std::array<bool, 6> sourceLevelRouted {};
    std::array<bool, 6> sourcePanRouted {};
    std::array<bool, 6> sourceWavetablePositionRouted {};
    std::array<bool, 6> sourceWavetableSymmetryRouted {};
    std::size_t liveSourceCutoffReads_ { 0 };
    std::size_t liveSourceResonanceReads_ { 0 };
    std::size_t liveSourceDriveReads_ { 0 };
    std::size_t liveSourceLevelReads_ { 0 };
    std::size_t liveSourcePanReads_ { 0 };
    std::size_t liveSourceWavetablePositionReads_ { 0 };
    std::size_t liveSourceWavetableSymmetryReads_ { 0 };
    LiveDestinationValue stagedDestination;
};
} // namespace solstice::synth
