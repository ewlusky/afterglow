#pragma once

#include "FilterProcessor.h"
#include "PerformanceConfig.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <memory>

namespace solstice::synth
{
/** Effect type indexes from preset format 2.0.11. Any thread can copy them without failure. */
enum class EffectType
{
    Empty = 0,
    Bitcrusher = 1,
    SimpleDistortion = 2,
    Equalizer = 3,
    Chorus = 4,
    SimpleDelay = 5,
    ModelDelay = 6,
    GrainDelay = 7,
    RoomReverb = 8,
    BigReverb = 9,
    Filter = 10,
    Compressor = 11,
    ModelDistortion = 12,
    Flanger = 13,
    Phaser = 14,
    NoiseGate = 15,
    UtilityGain = 16,
    Unknown = 17
};

/** Effect lane configuration indexes from preset format 2.0.11. */
enum class EffectRouting
{
    Mixed,
    Parallel,
    MixedFeedback,
    ParallelFeedback
};

/** Preset-slot controls that accept a live preview. Any thread can copy them without failure. */
enum class EffectSlotParameter { ChorusSpeed, ChorusMix, BigReverbMix, UtilityGain };

/** One active preview or cancel, with a zero-based slot and its expected type. Any thread can copy it. */
struct EffectSlotPreview
{
    std::uint64_t generation = 0;
    std::size_t slot = 0;
    EffectType type = EffectType::Empty;
    EffectSlotParameter parameter = EffectSlotParameter::ChorusSpeed;
    float value = 0.0F;
    bool active = false;
};

/** One compiled Bitcrusher setting group. Any thread can copy it without failure. */
struct BitcrusherConfig
{
    float drive = 0.0F;
    float crush = 0.0F;
    float reduce = 0.0F;
    float tone = 1.0F;
    float dryWet = 1.0F;
    float level = 1.0F;
};

/** One compiled Simple Distortion setting group. Any thread can copy it without failure. */
struct SimpleDistortionConfig
{
    float drive = 0.2F;
    float bass = 0.5F;
    float tone = 1.0F;
    float fuzz = 0.75F;
    float bite = 0.2F;
    float dryWet = 1.0F;
    float level = 0.4F;
};

/** Supported five-band EQ responses. Any thread can copy the value without failure. */
enum class EqualizerBandType
{
    Peak = 0,
    LowShelf = 1,
    HighShelf = 2
};

/**
 * One compiled EQ band. Frequency stays normalized until the processor prepares the sample rate.
 * Any thread can copy it without failure.
 */
struct EqualizerBandConfig
{
    float frequency = 0.5F;
    float gain = 0.0F;
    float q = 0.2F;
    EqualizerBandType type = EqualizerBandType::Peak;
};

/** One compiled five-band EQ. Bands keep file order, and any thread can copy the value without failure. */
struct EqualizerConfig
{
    std::array<EqualizerBandConfig, 5> bands {{
        {1.0F / 6.0F, 0.0F, 0.2F, EqualizerBandType::Peak},
        {1.0F / 3.0F, 0.0F, 0.2F, EqualizerBandType::Peak},
        {0.5F, 0.0F, 0.2F, EqualizerBandType::Peak},
        {2.0F / 3.0F, 0.0F, 0.2F, EqualizerBandType::Peak},
        {5.0F / 6.0F, 0.0F, 0.2F, EqualizerBandType::Peak}
    }};
};

/** Copied Chorus settings in preset units. Any thread can copy them without failure. */
struct ChorusConfig
{
    float depth = 0.3F;
    float speed = 0.3F;
    float stereoWidth = 0.5F;
    float dryWet = 0.25F;
    bool settled = false;   // tropic: fixes.py, "Equator 1's chorus starts settled"
};

/** Copied Compressor settings in preset units. Any thread can copy them without failure. */
struct CompressorConfig
{
    float inGain = 2.0F / 7.0F;
    float threshold = 0.8F;
    float ratio = 0.2168992F;
    float attack = 0.20006669F;
    float release = 0.69567633F;
    float outGain = 2.0F / 7.0F;
    float dryWet = 1.0F;
};

/** Copied Noise Gate settings in preset units. Any thread can copy them without failure. */
struct NoiseGateConfig
{
    float attack = 0.045F;
    float hold = 0.0F;
    float release = 0.315F;
    float threshold = 0.5F;
    float hysteresis = 0.0F;
    float dryWet = 0.5F;
    float lowPass = 1.0F;
    float highPass = 0.0F;
};

/** Copied Model Distortion settings in preset units. Any thread can copy them without failure. */
struct ModelDistortionConfig
{
    float drive = 0.2F;
    int kind = 2;
    float lowCut = 1.0F;
    float highCut = 0.0F;
    float inputGain = 0.3F;
    float outputGain = 0.9F;
    float dryWet = 1.0F;
};

/** Copied Flanger settings in preset units. Any thread can copy them without failure. */
struct FlangerConfig
{
    float rate = 0.4099999964237213F;
    float depth = 0.25F;
    float position = 0.300000011920929F;
    float feedback = 0.6499999761581421F;
    float stereoWidth = 1.0F;
    float phase = 0.0F;
    bool mode = false;
    float dryWet = 0.5F;
};

/** Copied Phaser settings in preset units. Any thread can copy them without failure. */
struct PhaserConfig
{
    float pitch = 0.56632334F;
    float resonance = 0.3F;
    float depth = 0.52083331F;
    float rate = 0.36F;
    float phaseOffset = 0.0F;
    float dryWet = 0.5F;
    bool sync = true;
    bool feedback = false;
    int stages = 2;
};

/** One compiled Room Reverb setting group. Any thread can copy it without failure. */
struct RoomReverbConfig
{
    float delay = 0.15F;
    float size = 0.1F;
    float damping = 0.7F;
    float dryWet = 0.25F;
};

/** One compiled Big Reverb setting group. Any thread can copy it without failure. */
struct BigReverbConfig
{
    float roomSize = 0.5F;
    float decay = 0.7F;
    float density = 0.14F;
    float dampingGain = 0.8F;
    float dampingFrequency = 0.78F;
    float preDelay = 0.33F;
    float earlyGain = 0.75F;
    float lateGain = 0.75F;
    float stereoWidth = 0.6F;
    float dryWet = 0.4F;
};

/**
 * One compiled Effect Filter. It owns copied settings and no audio state.
 * Any thread can copy it without failure.
 */
struct EffectFilterConfig
{
    FilterConfig filter;
    float dryWet = 1.0F;
};

/** Shared delay times and switches. The settings own no state and copy without failure on any thread. */
struct DelayTimingConfig
{
    std::array<double, 2> length {0.25, 0.25};
    bool legacy = false;   // tropic: fixes.py, "Equator 1's delay"
    bool sync = false;
    bool link = true;
};

inline constexpr double maximumEffectSampleRate = 384000.0;
inline constexpr std::size_t maximumSimpleDelayRingFrames = 12'288'003;
inline constexpr std::size_t maximumSimpleDelayRackFrames = 3 * maximumSimpleDelayRingFrames;   // tropic: fixes.py, "room for the longest delay beside the pads'"

/** Simple Delay channel settings. The settings own no state and copy without failure on any thread. */
struct SimpleDelayConfig
{
    std::array<double, 2> feedback {0.1, 0.1};
    std::array<double, 2> wet {0.6, 0.6};
};

/** Model Delay settings. The settings own no state and copy without failure on any thread. */
struct ModelDelayConfig
{
    int model = 0;
    bool pingPong = false;
    double lowPass = 1.0, highPass = 0.0, inputGain = 0.0, drive = 0.0;
    double slew = 0.5, feedback = 0.1, crossover = 0.0, tone = 1.0, width = 1.0, wet = 0.5;
};

/** Grain Delay settings. The settings own no state and copy without failure on any thread. */
struct GrainDelayConfig
{
    double time = 0.1157894730567932, rate = 0.2, density = 0.6, tilt = 0.5, spread = 0.5;
    double detune = 0.0, pitch = 1.0, width = 0.4, dry = 1.0, wet = 0.4, feedback = 0.15;
};

/**
 * One compiled effect slot. The slot owns copied values and has no state.
 * Any thread can copy it without failure.
 */
struct EffectSlotConfig
{
    EffectType type = EffectType::Empty;
    bool enabled = false;
    float utilityGain = 1.0F;
    float utilityGainNormalized = 0.5F;
    float utilityPanAngle = 0.7853981633974483F;
    float utilitySide = 1.0F;
    std::array<std::array<float, 2>, 2> utilityOutput {{{1.0F, 0.0F}, {0.0F, 1.0F}}};
    bool utilityPhaseLeft = false;
    bool utilityPhaseRight = false;
    BitcrusherConfig bitcrusher;
    SimpleDistortionConfig simpleDistortion;
    EqualizerConfig equalizer;
    RoomReverbConfig roomReverb;
    BigReverbConfig bigReverb;
    EffectFilterConfig filter;
    DelayTimingConfig delay;
    SimpleDelayConfig simpleDelay;
    ModelDelayConfig modelDelay;
    GrainDelayConfig grainDelay;
    ChorusConfig chorus;
    CompressorConfig compressor;
    NoiseGateConfig noiseGate;
    ModelDistortionConfig modelDistortion;
    FlangerConfig flanger;
    PhaserConfig phaser;
    double delayReach = 0.0;   // tropic: the furthest the routes can turn a delay's time (fixes.py, "a delay has room for its routes")
};

/**
 * One 12-slot effect rack. The compiler owns and validates these copied values.
 * Any thread can copy the configuration without failure.
 */
struct RuntimeEffectChain
{
    bool bypass = false;
    EffectRouting routing = EffectRouting::Mixed;
    float feedback = 0.0F;
    std::array<EffectSlotConfig, 12> slots {};
    // The four fixed native pad families, separate from preset slots. Empty entries use their native defaults.
    std::array<EffectSlotConfig, 4> performance {};
    std::uint64_t generation = 0;
};

/** Returns the typed native settings for one fixed pad family. Any thread can call it without failure. */
[[nodiscard]] EffectSlotConfig performancePadSlot (PerformanceEffect effect) noexcept;

/** Compatibility name for callers that still use the rack configuration. */
using EffectRackConfig = RuntimeEffectChain;

/** One allocation preflight for all enabled delay rings. Any thread can copy it without failure. */
struct SimpleDelayStoragePlan
{
    bool valid = false;
    std::size_t totalFrames = 0;
    std::size_t exceededSlot = 0;
};

/**
 * Plans all Simple, Model, Grain Delay, and Flanger storage at one sample rate. It allocates no memory.
 * The sample rate clamps to the processor limits. A false plan names the first slot over the rack budget.
 * Slots 13 to 16 name performance pads in row order.
 */
[[nodiscard]] SimpleDelayStoragePlan planSimpleDelayStorage (
    const RuntimeEffectChain& config, double sampleRate) noexcept;

/** An explicit allocation failure before the rack prepares any slot state. */
class EffectRackStorageError final : public std::exception
{
public:
    [[nodiscard]] const char* what() const noexcept override
    {
        return "Delay storage exceeds the rack budget.";
    }
};

/**
 * Processes the two fixed six-slot effect lanes.
 * The caller owns the buffers and keeps the rack through each audio callback.
 * The audio thread can process blocks without failure or allocation.
 */
class EffectRack
{
public:
    // Control thread. Copies settings after a storage preflight. Construction can allocate.
    // Construction throws EffectRackStorageError before allocation when delay storage exceeds its budget.
    explicit EffectRack (const RuntimeEffectChain& config, double sampleRate = 48000.0);
    ~EffectRack();

    // Control thread. Clears every stateful effect. It cannot fail or allocate.
    void reset() noexcept;

    // Audio thread. Sets normalized controls in a zero-based slot without clearing its history.
    // Ignore absent effects and invalid slots. These calls cannot fail or allocate.
    void setChorus (std::size_t slot, float speed, float mix) noexcept;
    void setChorus (std::size_t slot, float speed, float mix, float depth, float stereoWidth) noexcept;
    // Audio thread. Sets feedback gain without allocation. It applies only in feedback routing modes.
    void setRoutingFeedback (float feedback) noexcept;
    void setBigReverbMix (std::size_t slot, float mix) noexcept;
    void setBigReverbDampingGain (std::size_t slot, float dampingGain) noexcept;
    void setBigReverbDecay (std::size_t slot, float decay) noexcept;
    void setBigReverbDensity (std::size_t slot, float density) noexcept;
    void setCompressor (
        std::size_t slot, const std::array<float, 7>& values) noexcept;
    void setGrainDelay (
        std::size_t slot, const std::array<float, 11>& values) noexcept;
    void setUtilityGain (std::size_t slot, float gain) noexcept;
    void setBitcrusher (
        std::size_t slot, const std::array<float, 6>& values) noexcept;
    void setSimpleDistortion (
        std::size_t slot, const std::array<float, 7>& values) noexcept;
    void setModelDelay (
        std::size_t slot, const std::array<float, 10>& values) noexcept;
    void setEqualizerGain (std::size_t slot, std::size_t band, float gain) noexcept;
    void setPhaserMix (std::size_t slot, float mix) noexcept;
    void setFlangerMix (std::size_t slot, float mix) noexcept;
    void setSimpleDelay (
        std::size_t slot, const std::array<float, 6>& values) noexcept;
    // Audio thread. Sets normalized controls without clearing state. Invalid slots and types do nothing.
    // These calls cannot allocate or fail. Arrays use the preset control order, excluding separate mix setters.
    void setModelDistortion (std::size_t slot, const std::array<float, 6>& values) noexcept;
    void setRoomReverb (std::size_t slot, const std::array<float, 4>& values) noexcept;
    void setBigReverb (std::size_t slot, const std::array<float, 10>& values) noexcept;
    void setBigReverbRoomSize (std::size_t slot, float value) noexcept;
    void setBigReverbDampingFrequency (std::size_t slot, float value) noexcept;
    void setBigReverbPreDelay (std::size_t slot, float value) noexcept;
    void setBigReverbEarlyGain (std::size_t slot, float value) noexcept;
    void setBigReverbLateGain (std::size_t slot, float value) noexcept;
    void setBigReverbStereoWidth (std::size_t slot, float value) noexcept;
    void setEqualizer (std::size_t slot, std::size_t band, const std::array<float, 3>& values) noexcept;
    void setEqualizerFrequency (std::size_t slot, std::size_t band, float value) noexcept;
    void setEqualizerQ (std::size_t slot, std::size_t band, float value) noexcept;
    void setFilter (std::size_t slot, const std::array<float, 11>& values) noexcept;
    void setFlanger (std::size_t slot, const std::array<float, 6>& values) noexcept;
    void setPhaser (std::size_t slot, const std::array<float, 5>& values) noexcept;
    void setNoiseGate (std::size_t slot, const std::array<float, 8>& values) noexcept;
    void setUtilityPan (std::size_t slot, float value) noexcept;
    void setUtilityWidth (std::size_t slot, float value) noexcept;
    // Audio thread. Sets one normalized effect index without clearing state. Invalid indexes do nothing.
    void setSlotControl (std::size_t slot, std::size_t index, float value) noexcept;

    // Audio thread. A live preview changes the accepted base without replacing the rack.
    // A stale generation, wrong type or nonfinite value returns false and leaves the sound intact.
    [[nodiscard]] bool setSlotPreview (const EffectSlotPreview& preview) noexcept;
    // Audio thread. Returns an accepted preview or base. It cannot fail or allocate.
    [[nodiscard]] float slotPreviewBase (std::size_t slot, EffectSlotParameter parameter, float base) const noexcept;

    // Audio thread. Applies a complete, valid pad snapshot at block entry without allocation.
    // An invalid setting leaves every accepted pad unchanged. It does not alter preset slots.
    void setPerformance (const PerformanceConfig& config) noexcept;

    // Audio thread. Processes the four active pads in row order after lane summing.
    // Borrows two distinct arrays of at least frames samples. It cannot fail or allocate.
    void processPerformance (float* left, float* right, std::size_t frames,
                             double tempoBpm = 120.0) noexcept;

    // Audio thread, before the first block of a same-preset settings change.
    // Matching slots take their history and apply continuous targets. Changed storage or type
    // starts from the prepared targets. Pad history and hold survive even when presetSlots is false.
    // It cannot fail or allocate.
    void adoptStateFrom (EffectRack& previous, bool presetSlots = true) noexcept;

    // Audio thread. Adopts matching Utility ramps. It cannot fail or allocate.
    void adoptUtilityStateFrom (EffectRack& previous) noexcept;

    // Audio thread. Overwrites four distinct buffers of at least frames samples.
    // Mixed transfers FX 1 into FX 2 and clears FX 1. Parallel keeps them separate.
    // Feedback modes return conditioned FX 1 output through a stereo 2.9 ms delay.
    // Empty and disabled slots pass audio unchanged. Bypass leaves both inputs unchanged.
    // Invalid tempo uses 120 BPM. Tempo changes do not allocate or clear a delay tail.
    // tropic: the slots stand still for the first stillFrames frames and run from there, as Studio Player's after a
    // load; a model delay runs all of a block that is not still to its end (fixes.py, "the effects can stand still").
    void processBlock (float* fx1Left, float* fx1Right, float* fx2Left, float* fx2Right,
                       std::size_t frames, double tempoBpm = 120.0, std::size_t stillFrames = 0) noexcept;

private:
    struct State;
    std::unique_ptr<State> state;
};
} // namespace solstice::synth
