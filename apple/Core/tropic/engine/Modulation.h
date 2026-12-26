#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace solstice::synth
{
inline constexpr std::size_t maxRouteCurvePoints = 16;
inline constexpr std::size_t maxMultiModCurvePoints = 128;
inline constexpr std::size_t maxCurvePoints = maxRouteCurvePoints;

/** Identifies why one modulation curve cannot enter the runtime graph. */
enum class ModulationCurveError
{
    None,
    TooFewPoints,
    TooManyPoints,
    InvalidCoordinate,
    UnorderedPoints,
    UnsupportedCoefficient
};

/**
 * One input point for curve compilation. The caller owns the array and each value.
 * Any thread can copy this value without failure.
 */
struct ModulationCurveInput
{
    float x = 0.0F;
    float y = 0.0F;
    float coefficient = 0.0F;
};

/**
 * One compiled transfer curve in fixed storage.
 * The curve owns all points. The audio thread can evaluate it without allocation or failure.
 */
struct ModulationCurve
{
    std::array<ModulationCurveInput, maxCurvePoints> points {};
    std::size_t pointCount = 0;
    bool expression = false;
    bool straight = false;   // tropic (speed): one straight line from x 0 to x 1, as most wires are (compileModulationCurve sets it)
};

/** One copied Multi-mod shape. Its storage is independent from 16-point route curves. */
struct MultiModCurve
{
    std::array<ModulationCurveInput, maxMultiModCurvePoints> points {};
    std::size_t pointCount = 0;
};

inline constexpr std::size_t maxRuntimeRoutes = 256;

/** The route sources accepted by the runtime compiler. */
enum class RuntimeModulationSource
{
    AmpEnvelope,
    Envelope2,
    Strike,
    Glide,
    Slide,
    Press,
    Lift,
    Lfo1,
    Macro1,
    Macro2,
    Macro3,
    Macro4,
    Macro5,
    Keytracking,
    Randomise,
    MultiMod,
    FlipFlop,
    Envelope,
    Lfo,
    Math
};

/** The route outputs accepted by the runtime compiler. */
enum class RuntimeModulationDestination
{
    OutputFx1,
    OutputFx2,
    OutputDry,
    AmpEnvelopeLevel,
    SourceCoarse,
    Envelope2Level,
    Filter1Cutoff,
    Filter1Resonance,
    Filter1Drive,
    Filter1ToneLpf,
    Filter2CombDelay,
    Filter2Drive,
    Filter2CombMix,
    Filter2CombFeedback,
    Filter2WaveshaperBias,
    Filter2WaveshaperLevel,
    SourceFilterCutoff,
    SourceFilterResonance,
    SourceFilterDrive,
    SourceFilterCombDelay,
    SourceFilterCombMix,
    SourceFilterCombFeedback,
    SourceFilterWaveshaperBias,
    SourceFilterWaveshaperLevel,
    SourceFilterToneHpf,
    SourceFilterToneLpf,
    SourceSampleStartOffset,
    WavetablePosition,
    WavetablePulseWidth,
    WavetableSymmetry,
    WavetableUnison,
    WavetableDetune,
    WavetableStereoSpread,
    GranularTilt,
    GranularScanRate,
    Lfo1Level,
    Filter2Cutoff,
    SourceLevel,
    GranularRate,
    GranularSize,
    GranularPitchRandom,
    AmpAttack,
    Envelope2Attack,
    ChorusSpeed,
    ChorusMix,
    BigReverbMix,
    BigReverbDampingGain,
    BigReverbDecay,
    BigReverbDensity,
    CompressorAttack,
    CompressorRelease,
    CompressorThreshold,
    CompressorRatio,
    CompressorInGain,
    CompressorOutGain,
    CompressorMix,
    GrainDelayTime,
    GrainDelayDry,
    GrainDelayWet,
    GrainDelayRate,
    GrainDelayDensity,
    GrainDelayTilt,
    GrainDelaySpread,
    GrainDelayDetune,
    GrainDelayPitch,
    GrainDelayWidth,
    GrainDelayFeedback,
    UtilityGain,
    BitcrusherReduce,
    BitcrusherDrive,
    BitcrusherCrush,
    BitcrusherTone,
    BitcrusherMix,
    BitcrusherLevel,
    SimpleDistortionDrive,
    SimpleDistortionBass,
    SimpleDistortionTone,
    SimpleDistortionFuzz,
    SimpleDistortionBite,
    SimpleDistortionMix,
    SimpleDistortionLevel,
    ModelDelayInputGain,
    ModelDelayLowPass,
    ModelDelayHighPass,
    ModelDelaySlew,
    ModelDelayDrive,
    ModelDelayFeedback,
    ModelDelayCrossover,
    ModelDelayTone,
    ModelDelayWidth,
    ModelDelayMix,
    EqualizerGain2,
    SimpleDelayTimeLeft,
    SimpleDelayWetLeft,
    SimpleDelayFeedbackLeft,
    SimpleDelayTimeRight,
    SimpleDelayFeedbackRight,
    SimpleDelayWetRight,
    PhaserMix,
    FlangerMix,
    SourceFine,
    SourcePan,
    SourceNoiseWidth,
    SourceSend,
    Filter1Send,
    MultiModFrequency,
    MultiModLevel,
    AmpEnvelopeRelease,
    AmpEnvelopeSustain,
    LfoLevel,
    LfoFrequency,
    MathSource1,
    EnvelopeSustain,
    EnvelopeDecay,
    EnvelopeLevel,
    SourceFmAmount1,
    SourceFmAmount2,
    MathSource2,
    GranularPosition,
    GranularShape,
    GranularStartRandom,
    GranularStereoWidth,
    GranularSamplerIndex,
    GranularDirection,
    SourceRingModAmount,
    ChorusDepth,
    ChorusStereoWidth,
    EffectRoutingFeedback,
    EnvelopeAttack,
    EnvelopeRelease,
    EnvelopePluckLevel,
    EnvelopePluckWidth,
    AmpEnvelopeDecay,
    AmpEnvelopePluckLevel,
    AmpEnvelopePluckWidth,
    SourceNoiseDensity,
    Filter1CombDelay,
    Filter1CombMix,
    Filter1CombFeedback,
    Filter1WaveshaperBias,
    Filter1WaveshaperLevel,
    Filter1ToneHpf,
    Filter2Resonance,
    Filter2ToneHpf,
    Filter2ToneLpf,
    Filter2Send,
    LfoFade,
    MathScale,
    MathQuantise,
    MathLag,
    RoomReverbDelay,
    RoomReverbSize,
    RoomReverbDamping,
    RoomReverbMix,
    BigReverbRoomSize,
    BigReverbDampingFrequency,
    BigReverbPreDelay,
    BigReverbEarlyGain,
    BigReverbLateGain,
    BigReverbStereoWidth,
    EffectFilterCutoff,
    EffectFilterResonance,
    EffectFilterDrive,
    EffectFilterCombDelay,
    EffectFilterCombMix,
    EffectFilterCombFeedback,
    EffectFilterWaveshaperBias,
    EffectFilterWaveshaperLevel,
    EffectFilterToneHpf,
    EffectFilterToneLpf,
    EffectFilterMix,
    ModelDistortionDrive,
    ModelDistortionLowCut,
    ModelDistortionHighCut,
    ModelDistortionInputGain,
    ModelDistortionOutputGain,
    ModelDistortionMix,
    EqualizerFrequency1,
    EqualizerGain1,
    EqualizerQ1,
    EqualizerFrequency2,
    EqualizerQ2,
    EqualizerFrequency3,
    EqualizerGain3,
    EqualizerQ3,
    EqualizerFrequency4,
    EqualizerGain4,
    EqualizerQ4,
    EqualizerFrequency5,
    EqualizerGain5,
    EqualizerQ5,
    FlangerRate,
    FlangerDepth,
    FlangerPosition,
    FlangerFeedback,
    FlangerStereoWidth,
    FlangerPhase,
    PhaserPitch,
    PhaserResonance,
    PhaserDepth,
    PhaserRate,
    PhaserPhase,
    NoiseGateAttack,
    NoiseGateHold,
    NoiseGateRelease,
    NoiseGateThreshold,
    NoiseGateHysteresis,
    NoiseGateMix,
    NoiseGateLowPass,
    NoiseGateHighPass,
    UtilityPan,
    UtilityWidth,
    RingModSend
};

/** Returns the destination for the remaining effect controls and their existing neighbors. */
/** Any thread can call it without allocation or failure. An unhandled index returns runtimeDestinationCount. */
[[nodiscard]] RuntimeModulationDestination effectSlotDestination (std::size_t index) noexcept;
/** Returns the index for the remaining effect controls and their existing neighbors. */
/** Any thread can call it without allocation or failure. Other destinations return 122. */
[[nodiscard]] std::size_t effectSlotIndex (RuntimeModulationDestination destination) noexcept;

/**
 * Maps a shared filter (0 or 1) and parameter (0 to 9). Other inputs return Filter1Cutoff.
 * Any thread can call it without allocation or failure. It owns no data.
 */
// tropic (speed): the table lives once at namespace scope; inside the function it was built anew on every call
inline constexpr RuntimeModulationDestination sharedFilterDestinations[2][10] {
        {RuntimeModulationDestination::Filter1Cutoff, RuntimeModulationDestination::Filter1Resonance,
         RuntimeModulationDestination::Filter1Drive, RuntimeModulationDestination::Filter1CombDelay,
         RuntimeModulationDestination::Filter1CombMix, RuntimeModulationDestination::Filter1CombFeedback,
         RuntimeModulationDestination::Filter1WaveshaperBias, RuntimeModulationDestination::Filter1WaveshaperLevel,
         RuntimeModulationDestination::Filter1ToneHpf, RuntimeModulationDestination::Filter1ToneLpf},
        {RuntimeModulationDestination::Filter2Cutoff, RuntimeModulationDestination::Filter2Resonance,
         RuntimeModulationDestination::Filter2Drive, RuntimeModulationDestination::Filter2CombDelay,
         RuntimeModulationDestination::Filter2CombMix, RuntimeModulationDestination::Filter2CombFeedback,
         RuntimeModulationDestination::Filter2WaveshaperBias, RuntimeModulationDestination::Filter2WaveshaperLevel,
         RuntimeModulationDestination::Filter2ToneHpf, RuntimeModulationDestination::Filter2ToneLpf}};

[[nodiscard]] inline constexpr RuntimeModulationDestination sharedFilterDestination (
    std::size_t filter, std::size_t parameter) noexcept
{
    return filter < 2 && parameter < 10 ? sharedFilterDestinations[filter][parameter] : sharedFilterDestinations[0][0];
}

/** The scope of one macro route. Any thread can copy it without failure. */
enum class MacroRouteScope { Voice, Global };

/**
 * The compiled range and scope of one live macro route. The control thread prepares it.
 * The audio thread can evaluate or limit it without state, allocation or failure.
 */
struct MacroRoute
{
    bool active = false;
    std::size_t index = 0;
    MacroRouteScope scope = MacroRouteScope::Voice;
    float minimum = 0.0F, maximum = 1.0F;
    // The source applies the MPE pitch range to Coarse scale and uses the other scales directly.
    float scale = 1.0F;

    [[nodiscard]] float offset (const ModulationCurve& curve, float weight, float input) const noexcept;
    [[nodiscard]] float limit (float value) const noexcept;
};

/**
 * Resolves macro scope and range from the destination. A nonmacro source gives an inactive route.
 * The control thread supplies whether a clock is shared. It allocates nothing and cannot fail.
 */
[[nodiscard]] MacroRoute compileMacroRoute (
    RuntimeModulationSource source, RuntimeModulationDestination destination,
    bool sharedClock = false) noexcept;

/** Number of fixed route groups, including the last runtime destination. */
inline constexpr std::size_t runtimeDestinationCount =
    static_cast<std::size_t> (RuntimeModulationDestination::RingModSend) + 1;

/** Identifies one fixed modulation lane for runtime dependency ordering. */
enum class RuntimeModulationModuleKind { Envelope, Lfo, Math, MultiMod };

/** One copied modulation module. The audio thread reads the fixed lane order. */
struct RuntimeModulationModule
{
    RuntimeModulationModuleKind kind = RuntimeModulationModuleKind::Envelope;
    std::size_t target = 0;
};

/** Selects how Keytracking combines with another destination contribution. */
enum class KeytrackingMode
{
    Add,
    Scale,
    LimitMax,
    LimitMin
};

/** One copied Keytracking shape. The audio thread owns no preset data. */
struct RuntimeKeytracking
{
    KeytrackingMode mode = KeytrackingMode::Add;
    ModulationCurve curve;
};

/** Selects the playback state of one Multi-mod lane. */
enum class MultiModMode
{
    OneShot,
    Sustain,
    Loop,
    Manual,
    NodeStep
};

/**
 * One copied Multi-mod lane. The control thread prepares the shape and settings.
 * The processor owns the playhead and never writes state into this value.
 */
struct RuntimeMultiMod
{
    MultiModMode mode = MultiModMode::Loop;
    MultiModCurve curve;
    bool trigger = false;
    bool release = false;
    bool sync = false;
    bool bipolar = false;
    float level = 1.0F;
    float frequency = 0.5F;
    float loopStart = 0.0F;
    float loopEnd = 1.0F;
    float sustain = 0.5F;
};

/**
 * Copied LFO source settings.
 * The control thread validates every field. Audio threads only read them and cannot fail.
 */
struct RuntimeLfo
{
    enum class Shape { Square, SawRise, SawFall, Sine, Triangle, Random, SampleHold };
    Shape shape = Shape::Square;
    bool trigger = true;
    bool sync = false;
    bool bipolar = false;
    float frequency = 0.5F;
    float level = 1.0F;
    float fadeSeconds = 0.0001F;
    int syncSteps = 34;   // tropic: fixes.py, "Equator 1's synced LFO": its knob has 29 stops
};

/**
 * Copied Math source settings.
 * The control thread prepares them. The processor owns Lag and Rate Of Change state.
 * Audio threads only read settings and update their own state.
 */
struct RuntimeMath
{
    enum class Mode { Add, Multiply, Quantise, MaxThreshold, MinThreshold, Lag, RateOfChange };
    Mode mode = Mode::Add;
    float first = 0.0F;
    float second = 0.0F;
    float scale = 0.5F;
    float lag = 0.05F;
    float quantise = 0.25F;
};

/**
 * One compiled modulation route in fixed storage.
 * The control thread copies document order. The audio thread can evaluate it without allocation.
 */
struct RuntimeModulationRoute
{
    RuntimeModulationSource source = RuntimeModulationSource::AmpEnvelope;
    RuntimeModulationDestination destination = RuntimeModulationDestination::OutputFx1;
    std::size_t target = 0;
    float weight = 0.0F;
    ModulationCurve curve;
    std::size_t sourceTarget = 0;
    std::size_t parameter = 0;
    bool inherited = false;
    MacroRoute macro;
};

/**
 * Route indices grouped by destination in document order. The owner builds it on the control
 * thread. It copies indices, not routes. The audio thread reads it without allocation or failure.
 * Each destination visits its own routes in document order, so sums match a scan of every route.
 */
class RuntimeRouteGroups
{
public:
    /**
     * Control thread. Borrows routes during the call. A null pointer gives an empty group.
     * More routes than the table holds or a destination outside it keep one full scan.
     */
    void build (const RuntimeModulationRoute* routes, std::size_t routeCount) noexcept;
    /** Audio thread. Returns the first position. An unknown destination is empty when grouped. */
    [[nodiscard]] std::size_t begin (RuntimeModulationDestination destination) const noexcept
    {
        const auto slot = static_cast<std::size_t> (destination);
        return ! grouped ? 0 : slot < slots ? starts[slot] : count;
    }
    /** Audio thread. Returns the position after the last. An unknown destination is empty when grouped. */
    [[nodiscard]] std::size_t end (RuntimeModulationDestination destination) const noexcept
    {
        const auto slot = static_cast<std::size_t> (destination);
        return ! grouped ? count : slot < slots ? starts[slot + 1] : count;
    }
    /** Audio thread. Returns the route index at a position from begin to end. Other positions are invalid. */
    [[nodiscard]] std::size_t route (std::size_t position) const noexcept
    {
        return grouped ? order[position] : position;
    }
    // tropic (speed): whether any route of a destination goes to a target, without opening one
    [[nodiscard]] bool reaches (RuntimeModulationDestination destination, std::size_t target) const noexcept
    {
        const auto slot = static_cast<std::size_t> (destination);
        return ! grouped || (slot < slots && (targets[slot] >> std::min<std::size_t> (target, 31) & 1U) != 0);
    }
    // tropic (speed): false where the route at a position goes to another target or parameter, without opening it
    [[nodiscard]] bool meets (std::size_t position, std::size_t target) const noexcept
    {
        return ! grouped || places[position].target == std::min<std::size_t> (target, 255);
    }
    [[nodiscard]] bool meets (std::size_t position, std::size_t target, std::size_t parameter) const noexcept
    {
        return ! grouped || (places[position].target == std::min<std::size_t> (target, 255)
            && places[position].parameter == std::min<std::size_t> (parameter, 255));
    }

private:
    static constexpr std::size_t slots = runtimeDestinationCount;
    std::array<std::uint16_t, slots + 1> starts {};
    std::array<std::uint16_t, maxRuntimeRoutes> order {};
    struct Place { std::uint8_t target = 0, parameter = 0; };
    std::array<Place, maxRuntimeRoutes> places {};   // tropic (speed): as order, each route's target and parameter
    std::array<std::uint32_t, slots> targets {};   // tropic (speed): a bit for each target, the last for all from 31 up
    std::size_t count = 0;
    bool grouped = false;
};

/** Current note-owned source values used by every active source slot. */
struct VoiceModulationFrame
{
    bool active = false;
    bool released = false;   // tropic: the key is up (fixes.py, "Equator 1's key-up")
    int note = 60;
    std::array<float, 5> performance {};
    std::array<float, 4> strike {};
    std::array<float, 4> glide {};
    std::array<float, 4> slide {};
    std::array<float, 4> press {};
    std::array<float, 4> lift {};
    float glideTracking = 0.0F;
    std::array<float, 4> randomise {};
    bool flipFlop = false;
    std::array<float, 2> multiMod {};
    std::array<float, 2> multiModAhead {};   // tropic: as a new grain reads them (fixes.py, "grains read a Multi-mod a step ahead")
    std::array<float, 2> multiModNext {};   // tropic: as its pitch does (fixes.py, "a grain's pitch reads where a Multi-mod is going")
    std::array<float, 4> envelopes {};
    std::array<float, 4> envelopesAhead {};   // tropic: as a new grain reads them (fixes.py, "a new grain reads the end of a step")
    std::array<float, 5> lfos {};
    std::array<float, 4> maths {};
    // tropic: what the others end the note's step with, which a cutoff goes to (fixes.py, "a cutoff goes in straight lines of Hz")
    std::array<float, 5> lfosAhead {};
    std::array<float, 5> lfosNow {};   // and what a new grain reads (fixes.py, "an LFO goes in steps")
    std::array<float, 4> mathsAhead {};
    std::array<float, 2> multiModEnd {};
    std::array<std::array<float, 4>, 3> touchesAhead {};   // glide, slide and press
    float glideAhead = 0.0F;
    bool stepBegins = false;
    std::array<float, 5> lfoFrequencies {};
    std::array<float, 2> multiModFrequencies {};
    bool slideBipolar = false;
};

/** An envelope curve owns its coefficients. Any thread can copy it without failure. */
class EnvelopeCurve
{
public:
    // Control thread. Limits slope to -1 through 1. A nonfinite slope gives a straight line.
    EnvelopeCurve() = default;
    explicit EnvelopeCurve (double slope) noexcept;

    // Audio thread. Maps elapsed time in 0 through 1 to progress without allocation or failure.
    [[nodiscard]] double progress (double fraction) const noexcept;
    // Audio thread. Returns true when this curve is linear. It cannot fail.
    [[nodiscard]] bool linear() const noexcept;

private:
    double rate = 0.0;
    double scale = 1.0;
};

/** The four Amp Envelope repeat behaviors. */
enum class EnvelopeRepeat
{
    AdsR,
    Adr,
    AdAdr,
    AdsPr
};

/** Copied envelope settings. The compiler bounds values before audio starts. */
struct EnvelopeSettings
{
    float level = 1.0F;
    float attackSeconds = 0.0F;
    float decaySeconds = 0.0F;
    float sustainLevel = 1.0F;
    float releaseSeconds = 0.0F;
    EnvelopeCurve decayCurve;
    EnvelopeCurve releaseCurve;
    float normalizedAttack = 0.0F;
    EnvelopeCurve attackCurve;
    EnvelopeRepeat repeat = EnvelopeRepeat::AdsR;
    float pluckLevel = 1.0F;
    float pluckWidthSeconds = 0.0201F;
    bool sync = false;
    float normalizedDecay = 0.0F;
    float normalizedRelease = 0.0F;
    float normalizedPluckWidth = 0.1F;
    float holdSeconds = 0.0F;   // tropic: fixes.py, "a mod envelope's shortest attack" (last, for positional init)
    float longestSeconds = 32.0F;   // tropic: fixes.py, "Equator 1's envelopes" (5 there)
    float levelKnob = 1.0F, levelWire = 0.0F, sustainKnob = 1.0F, sustainWire = 0.0F;   // tropic: the two apart from what is wired to them (fixes.py, "a note's envelopes fade in")
    bool keepsTime = false;   // tropic: a new length leaves the time already spent alone (fixes.py, "Equator 1's moved envelopes")
};

/**
 * Returns the measured musical division for a raw envelope time.
 * Any thread can call it. It clamps finite values to 0 through 1 and treats a
 * nonfinite value as the first division. It cannot fail or allocate.
 */
[[nodiscard]] double envelopeBeats (double raw) noexcept;

/**
 * Returns the envelope time at one tempo. The raw control selects a measured
 * division. A nonfinite or nonpositive tempo selects 120 BPM. It cannot fail.
 */
[[nodiscard]] double syncedEnvelopeSeconds (double raw, double tempoBpm) noexcept;

// tropic: a synced knob on its nearest step, where Equator 1 puts it before a route adds to it (fixes.py, "Equator 1's moved envelopes")
[[nodiscard]] float envelopeStep (float raw) noexcept;

/**
 * Returns the measured 17-step musical division for one normalized control.
 * The value selects the nearest entry from a 128th note to two beats.
 */
[[nodiscard]] double modulationSyncBeats (double raw) noexcept;

/** One note owns this envelope. A new note starts with a fresh value. */
class VoiceEnvelope
{
public:
    // Audio thread. Borrows compiled settings for one frame at a positive rate.
    // Returns the unscaled envelope. Release starts at the current value. Cannot fail or allocate.
    [[nodiscard]] float next (const EnvelopeSettings& settings, double rate, bool released) noexcept;
    // tropic: Equator 1's looping envelope while its key is down (fixes.py, "Equator 1's envelope loop"); next takes the release.
    [[nodiscard]] float loop (const EnvelopeSettings& settings, double rate) noexcept;
    // tropic: worked out every 100 samples of 44.1 kHz, with a line between (fixes.py, "envelopes go in steps")
    [[nodiscard]] float stepped (const EnvelopeSettings& settings, double rate, bool released) noexcept;
    // tropic: where the step it is on ends (fixes.py, "a new grain reads the end of a step")
    [[nodiscard]] float stepEnd() const noexcept { return static_cast<float> (loopTo); }

private:
    enum class Stage { Attack, Decay, Sustain, Release, Pluck, Complete };
    Stage stage = Stage::Attack;
    double elapsed = 0.0;
    double current = 0.0;
    double attackStart = 0.0;
    double previousAttack = -1.0;
    double releaseStart = -1.0;
    double previousDecay = -1.0;
    double previousRelease = -1.0;
    double previousPluckWidth = -1.0;
    double loopPlace = 0.0;     // tropic: for loop: where it is in the whole turn, and the line it is on
    double loopAlong = -1.0;
    double loopFrom = 0.0;
    int stepsTaken = 0;   // tropic: for "a note's envelopes fade in"
    [[nodiscard]] double fadedIn (double value, bool atOnce, const EnvelopeSettings& settings) noexcept;
    bool steps = false;   // tropic: what is left of a step when a stage ends goes to the next (fixes.py, "envelopes go in steps")
    double loopTo = 0.0;
};

/** A copied route. The audio thread evaluates it without allocation. An empty curve adds zero. */
struct WeightedCurve
{
    ModulationCurve curve;
    float weight = 0.0F;
    [[nodiscard]] float offset (float value) const noexcept { return weight == 0.0F ? 0.0F : weighted (value); }
    [[nodiscard]] float weighted (float value) const noexcept;   // tropic (speed): offset's work where there is any
    // Audio thread. Adds the offset in preset units and limits the result to 0 through 1.
    [[nodiscard]] float apply (float base, float value) const noexcept;
    // Audio thread. Converts the adjusted Attack setting to seconds without allocation.
    [[nodiscard]] float attackSeconds (float base, float value) const noexcept;
};

/** Both routes belong to one destination. The audio thread sums them before it limits the result. */
struct ContinuousModulation
{
    WeightedCurve strike, envelope2;
    // Audio thread. Returns a normalized offset without allocation or failure.
    [[nodiscard]] float offset (float strikeValue, float envelopeValue) const noexcept
    {
        return strike.offset (strikeValue) + envelope2.offset (envelopeValue);
    }
};

/**
 * The result of one curve compilation.
 * The result owns copied points and a fixed error. Any thread can copy it without failure.
 */
struct ModulationCurveResult
{
    ModulationCurve curve;
    ModulationCurveError error = ModulationCurveError::None;
    [[nodiscard]] bool valid() const noexcept;
};

/** The result of one Multi-mod shape compilation. */
struct MultiModCurveResult
{
    MultiModCurve curve;
    ModulationCurveError error = ModulationCurveError::None;
    [[nodiscard]] bool valid() const noexcept;
};

/**
 * Compiles points into fixed runtime storage.
 * The caller keeps the input array alive only for this call. No function in this contract allocates.
 * The coordinate range defaults to 0 to 1. MPE Glide and relative Slide curves use -1 to 1.
 * Expression and route curves accept coefficients from -1 to 1.
 * Two points with the same X value make a step.
 * Invalid coefficients, coordinates outside the range, and decreasing X values return an error.
 */
[[nodiscard]] ModulationCurveResult compileModulationCurve (
    const ModulationCurveInput* points, std::size_t pointCount,
    float minimum = 0.0F, float maximum = 1.0F) noexcept;

/**
 * Compiles one Multi-mod shape with a 128-point limit and nondecreasing X values.
 * The caller owns the points only for this call. The function allocates nothing.
 */
[[nodiscard]] MultiModCurveResult compileMultiModCurve (
    const ModulationCurveInput* points, std::size_t pointCount) noexcept;

/**
 * Evaluates one compiled curve. A zero coefficient gives linear interpolation.
 * Values outside the first and last X coordinates use the nearest endpoint.
 * At a step, the X value of the step gives the Y value before the step.
 * The curve must remain valid for this call. This function cannot fail or allocate.
 */
[[nodiscard]] float evaluateBentCurve (const ModulationCurve& curve, float value) noexcept;
[[nodiscard]] inline float evaluateModulationCurve (
    const ModulationCurve& curve, const float value) noexcept
{
    // tropic (speed): what the walk in evaluateBentCurve comes to on such a line, without the walk and the division by one
    if (curve.straight && value > 0.0F && value <= 1.0F)
        return curve.points[0].y + value * (curve.points[1].y - curve.points[0].y);
    return evaluateBentCurve (curve, value);
}

/** Evaluates one Multi-mod shape with the same bend rule as a route curve. */
[[nodiscard]] float evaluateMultiModCurve (
    const MultiModCurve& curve, float value) noexcept;

/**
 * Applies one route weight to a source value after curve evaluation.
 * The route owns no external state. This function cannot fail or allocate.
 */
[[nodiscard]] float evaluateModulationRoute (
    const ModulationCurve& curve, float weight, float value) noexcept;

/**
 * Applies one bipolar source through a unipolar transfer curve.
 * The source input and result run from -1 through 1. The call cannot fail or allocate.
 */
[[nodiscard]] float evaluateBipolarModulationRoute (
    const ModulationCurve& curve, float weight, float value) noexcept;

namespace detail
{
/**
 * Returns the fixed initial xorshift state for one stream and lane.
 * Any thread can call it without state, allocation or failure.
 */
[[nodiscard]] std::uint32_t noteRandomiseSeed (
    std::size_t stream, std::size_t lane) noexcept;

/**
 * Advances one note-random state. Any thread can call it without allocation or failure.
 */
[[nodiscard]] std::uint32_t nextNoteRandomise (
    std::uint32_t state) noexcept;

/**
 * Maps the high 24 bits of one xorshift state to [0,1).
 * Any thread can call it without allocation or failure.
 */
// tropic: a voice's list for its random LFOs: a 32-bit linear congruential generator that starts at 0 and moves on once a
// step, and the value, 0 to 1, that a state of it stands for (fixes.py, "random LFOs draw from Studio's list")
[[nodiscard]] constexpr std::uint32_t nextLfoRandom (std::uint32_t state) noexcept { return state * 1664525U + 1013904223U; }
[[nodiscard]] float lfoRandomValue (std::uint32_t state) noexcept;
// tropic: the next of a voice's random numbers, 0 to 1: the 48-bit linear congruential generator that Studio's own
// values follow (fixes.py, "random per note")
[[nodiscard]] float nextVoiceRandom (std::uint64_t& state) noexcept;
[[nodiscard]] float noteRandomiseValue (
    std::uint32_t state) noexcept;
}

/**
 * Converts one normalized mixer value to the Equator2 gain curve.
 * Non-finite values become silence. This function cannot allocate or throw.
 */
[[nodiscard]] float mixerGain (float value) noexcept;

/** tropic: How much of an envelope's Level and Sustain knobs is there at the end of a note's step (fixes.py, "a note's envelopes fade in"). */
[[nodiscard]] constexpr float knobShare (const int step) noexcept { return step < 2 ? 0.25F : step == 2 ? 0.75F : 1.0F; }
} // namespace solstice::synth
