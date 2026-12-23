#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cmath>

namespace solstice::synth
{
/** Stable scale and chord choices. Any thread can copy these values without failure. */
enum class PerformanceScale { Major, Minor };
/** Shape IDs are stored in plug-in state. Add new shapes only at the end. */
enum class ChordShape { Off, Fifth, Triad, Sus4, Sixth, Seventh, Ninth, Eleventh };
enum class ArpFeel { Straight, Dotted, Triplet };
enum class ArpOrder { AsPlayed, Up, Down, UpDown, DownUp, UpUpDown, DownDownUp, Random };
/** Where a new pattern takes its first step. The IDs are stored in plug-in state. */
enum class ArpStart { KeyPress, DawGrid };

/** Stable native pad assignments in row order. Any thread can copy them without failure. */
enum class PerformanceEffect { None, LowPass, Variverb, Fragments, Emulsion };

/** Stable pitch modes for the native players. Any thread can copy these values without failure. */
enum class TuningMode { Standard, QuarterToneKeys, Maqam };
/** Stable Maqam profiles. Any thread can copy them without failure. */
enum class MaqamProfile { RastUpperRast, BayatiNahawand };

/**
 * One resolved pitch setting. The owner provides the complete profile table.
 * Any thread can copy it without allocation. Invalid values are rejected by TuningSettingsBuffer.
 */
struct TuningSettings
{
    TuningMode mode = TuningMode::Standard;
    MaqamProfile profile = MaqamProfile::RastUpperRast;
    int tonic = 0;
    std::uint64_t modeRevision = 0;
    std::array<std::int16_t, 12> cents {};
};

/** Any thread. Returns a complete resolved setting for the current native pitch mode. */
[[nodiscard]] TuningSettings makeTuningSettings (
    TuningMode mode, int tonic = 0, std::uint64_t modeRevision = 0) noexcept;
[[nodiscard]] TuningSettings makeTuningSettings (
    TuningMode mode, MaqamProfile profile, int tonic,
    std::uint64_t modeRevision = 0) noexcept;
/** Any thread. Returns true when the complete pitch setting is supported and coherent. */
[[nodiscard]] bool validTuningSettings (const TuningSettings& settings) noexcept;
/** Any thread. Returns true when the copied pitch settings are identical. */
[[nodiscard]] bool sameTuningSettings (
    const TuningSettings& a, const TuningSettings& b) noexcept;

/** One pad. The caller owns it. Any thread can copy it without failure. */
struct PerformancePad
{
    PerformanceEffect effect = PerformanceEffect::None;
    float x = 0.0F, y = 0.0F;
    bool hold = false, contact = false;
};

/** The supported reference assignments, in row order. Any thread can read them without failure. */
inline constexpr std::array<PerformanceEffect, 4> performancePadEffects {{
    PerformanceEffect::LowPass, PerformanceEffect::Variverb,
    PerformanceEffect::Fragments, PerformanceEffect::Emulsion}};

/** One reduced beat division. The caller owns this value. Any thread can read it without failure. */
struct BeatDivision
{
    int numerator = 1;
    int denominator = 2;
};

/** The 17 stable fine divisions, in modulation-grid order. Any thread can read it without failure. */
inline constexpr std::array<BeatDivision, 17> performanceDivisions {{
    {1, 128}, {1, 96}, {1, 64}, {1, 48}, {1, 32}, {1, 24}, {1, 16}, {1, 12}, {1, 8},
    {1, 6}, {1, 4}, {1, 3}, {1, 2}, {2, 3}, {1, 1}, {3, 2}, {2, 1}
}};

/** Fixed Smart Chord values. The caller owns them. Any thread can copy them without failure. */
struct SmartChordConfig
{
    bool enabled = false;
    int root = 9;
    PerformanceScale scale = PerformanceScale::Minor;
    std::array<ChordShape, 12> shapes {{ChordShape::Fifth, ChordShape::Fifth, ChordShape::Fifth,
        ChordShape::Fifth, ChordShape::Fifth, ChordShape::Fifth, ChordShape::Fifth}};
    bool bass = true;
    bool invert = false;
    int strum = 0;
    int subdivision = 12;
};

/** One pattern layer. The caller owns it. Any thread can copy it without failure. */
struct ArpLayer
{
    int hits = 0;
    int offset = 0;
    int rate = 16;
    ArpFeel feel = ArpFeel::Straight;
    int fineSubdivision = -1;
    int octaves = 1;
    ArpOrder order = ArpOrder::Up;
    int gate = 50;
};

/** One complete instrument setting. The caller owns it. Any thread can copy it without failure. */
struct PerformanceConfig
{
    SmartChordConfig chords;
    bool arpeggiator = false;
    int patternId = 0;
    std::array<ArpLayer, 3> layers {{ {24, 0, 8, ArpFeel::Triplet, -1, 1, ArpOrder::AsPlayed, 50},
        {}, {} }};
    int swing = 0;
    bool hold = false;
    bool sync = true;
    int freeBeatMs = 500;
    ArpStart arpStart = ArpStart::KeyPress;
    bool audioEffects = false;
    std::array<PerformancePad, 4> pads {{
        {PerformanceEffect::LowPass}, {PerformanceEffect::Variverb},
        {PerformanceEffect::Fragments}, {PerformanceEffect::Emulsion}}};
};

/**
 * The host transport at the first frame of one processor block. The caller owns it. Any thread can copy it without
 * failure. ppq counts quarter-note beats from the start of the DAW timeline. The default is a stopped transport.
 */
struct PerformanceTransport
{
    bool playing = false;
    double ppq = 0.0;
};

/** Audio thread. Invalid settings return false. The value is not changed. */
[[nodiscard]] bool validPerformanceConfig (const PerformanceConfig& config) noexcept;
/** Audio thread. Checks the finite coordinates and fixed family of one row without allocation. */
[[nodiscard]] inline bool validPerformancePad (const PerformancePad& pad, std::size_t row) noexcept
{
    return row < performancePadEffects.size()
        && (pad.effect == PerformanceEffect::None || pad.effect == performancePadEffects[row])
        && std::isfinite (pad.x) && pad.x >= 0.0F && pad.x <= 1.0F
        && std::isfinite (pad.y) && pad.y >= 0.0F && pad.y <= 1.0F;
}
/** Audio thread. Invalid timing uses the default half beat. The result owns no state. */
[[nodiscard]] BeatDivision performanceDivision (const ArpLayer& layer) noexcept;
/** Any thread. Returns true when the copied setting is identical. */
[[nodiscard]] bool samePerformanceConfig (const PerformanceConfig& a, const PerformanceConfig& b) noexcept;

/**
 * What the note tools play now, for the editor display. The caller owns it. Any thread can copy it without failure.
 * A step is the position 0 to 23 of the newest running clock of a layer, or -1 while the layer plays nothing.
 * The note mask has one bit for each MIDI pitch that a scheduled tone sounds now.
 */
struct PerformanceActivity
{
    std::array<int, 3> steps {{-1, -1, -1}};
    std::array<std::uint64_t, 2> notes {};
};

/**
 * One audio writer and any number of readers. The owner keeps it alive through callbacks. Each call copies three
 * words without allocation or locks. A read between two writes can mix the steps of one block with the notes of the
 * next, which a display can accept.
 */
class PerformanceActivityBuffer
{
public:
    /** Audio thread. Stores the latest activity. */
    void publish (const PerformanceActivity& activity) noexcept
    {
        std::uint64_t packed = 0;
        for (std::size_t layer = 0; layer < activity.steps.size(); ++layer)
            packed |= static_cast<std::uint64_t> ((activity.steps[layer] + 1) & 0xff) << (layer * 8);
        words_[0].store (packed, std::memory_order_relaxed);
        words_[1].store (activity.notes[0], std::memory_order_relaxed);
        words_[2].store (activity.notes[1], std::memory_order_release);
    }

    /** Any thread. Copies the latest activity, or the idle value before the first publish. */
    [[nodiscard]] PerformanceActivity read() const noexcept
    {
        PerformanceActivity result;
        result.notes[1] = words_[2].load (std::memory_order_acquire);
        result.notes[0] = words_[1].load (std::memory_order_relaxed);
        const auto packed = words_[0].load (std::memory_order_relaxed);
        for (std::size_t layer = 0; layer < result.steps.size(); ++layer)
            result.steps[layer] = static_cast<int> ((packed >> (layer * 8)) & 0xff) - 1;
        return result;
    }

private:
    std::array<std::atomic<std::uint64_t>, 3> words_ {};
};

/**
 * Fixed snapshots for one control writer and one audio reader. The owner keeps it alive through callbacks.
 * Both calls copy without allocation or locks. Invalid writes leave the accepted value unchanged.
 */
class PerformanceConfigBuffer
{
public:
    /** Control thread. Returns false for invalid settings and keeps the last value. */
    [[nodiscard]] bool publish (const PerformanceConfig& config) noexcept
    {
        if (! validPerformanceConfig (config))
            return false;
        values_[write_] = config;
        const auto index = middle_.exchange (write_ | freshBit, std::memory_order_acq_rel);
        write_ = index & indexMask;
        return true;
    }

    /** Audio thread. Copies the latest value, or returns false before the first publish. */
    [[nodiscard]] bool read (PerformanceConfig& out) noexcept
    {
        const auto current = middle_.load (std::memory_order_acquire);
        if ((current & freshBit) != 0)
        {
            const auto index = middle_.exchange (read_, std::memory_order_acq_rel);
            read_ = index & indexMask;
            have_ = true;
        }
        if (! have_)
            return false;
        out = values_[read_];
        return true;
    }

private:
    static constexpr unsigned freshBit = 4, indexMask = 3;
    std::array<PerformanceConfig, 3> values_ {};
    unsigned write_ = 0, read_ = 2;
    std::atomic<unsigned> middle_ {1};
    bool have_ = false;
};

/**
 * Fixed pitch snapshots for exactly one control writer and one audio reader. The owner keeps it alive through callbacks.
 * Both calls copy without allocation or locks. Invalid writes leave the accepted value unchanged.
 */
class TuningSettingsBuffer
{
public:
    /** Control thread. Returns false for invalid settings and keeps the last value. */
    [[nodiscard]] bool publish (const TuningSettings& settings) noexcept
    {
        if (! validTuningSettings (settings))
            return false;
        values_[write_] = settings;
        const auto index = middle_.exchange (write_ | freshBit, std::memory_order_acq_rel);
        write_ = index & indexMask;
        return true;
    }

    /** Audio thread. Copies the latest value, or returns false before the first publish. */
    [[nodiscard]] bool read (TuningSettings& out) noexcept
    {
        const auto current = middle_.load (std::memory_order_acquire);
        if ((current & freshBit) != 0)
        {
            const auto index = middle_.exchange (read_, std::memory_order_acq_rel);
            read_ = index & indexMask;
            have_ = true;
        }
        if (! have_)
            return false;
        out = values_[read_];
        return true;
    }

private:
    static constexpr unsigned freshBit = 4, indexMask = 3;
    std::array<TuningSettings, 3> values_ {};
    unsigned write_ = 0, read_ = 2;
    std::atomic<unsigned> middle_ {1};
    bool have_ = false;
};
} // namespace solstice::synth
