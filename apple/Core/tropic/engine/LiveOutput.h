#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace solstice::synth
{
/**
 * The latest output of the live audio callback, for the analyzer and the
 * source waveform. samples holds the mono mix of the output channels, oldest
 * sample first. sequence is 0 until the first publish and then grows with
 * each publish. peak is the largest absolute sample in samples. sampleRate is
 * the device rate, or 0 when it is not known. A fixed-size value type. Any
 * thread can make and copy it. It cannot fail.
 */
struct LiveOutputSnapshot
{
    static constexpr std::size_t capacity { 2048 };

    std::array<float, capacity> samples {};
    std::uint64_t sequence { 0 };
    double sampleRate { 0.0 };
    float peak { 0.0F };
};

/**
 * Captures the live output for the message thread without a lock or an
 * allocation. The audio thread is the one writer: it calls push for each
 * block. The message thread is the one reader: it calls read. Each publish
 * copies the last capacity samples into a free buffer of a triple buffer, so
 * a read never sees a partly written snapshot. A publish occurs after each
 * publishInterval new samples.
 *
 * The owner keeps the capture alive while the audio callback runs. The
 * capture owns no thread and no device. Its functions cannot fail.
 */
class LiveOutputCapture
{
public:
    /** Number of new samples between two publishes. */
    static constexpr std::size_t publishInterval { LiveOutputSnapshot::capacity / 4 };

    /**
     * Audio thread. Starts a fresh device capture and records the rate on the
     * next publish. Published sequences continue from the previous capture.
     */
    void setSampleRate(double sampleRate) noexcept;

    /**
     * Audio thread. Adds one block. It mixes the channels to mono and skips
     * a null channel. It does not allocate, lock, or parse.
     */
    void push(const float* const* channels, int channelCount, int sampleCount) noexcept;

    /**
     * Message thread. Copies the latest published snapshot into out. Returns
     * false and leaves out unchanged when no publish occurred since the
     * capture started.
     */
    bool read(LiveOutputSnapshot& out) noexcept;

private:
    static constexpr unsigned freshBit { 4U };
    static constexpr unsigned indexMask { 3U };

    void publish() noexcept;

    // The audio thread owns ring_, write_, pending_, back_, and published_.
    std::array<float, LiveOutputSnapshot::capacity> ring_ {};
    std::size_t write_ { 0 };
    std::size_t pending_ { 0 };
    std::uint64_t published_ { 0 };
    unsigned back_ { 0 };
    // The message thread owns front_.
    unsigned front_ { 2 };
    std::array<LiveOutputSnapshot, 3> buffers_ {};
    std::atomic<unsigned> middle_ { 1 };
    std::atomic<double> sampleRate_ { 0.0 };
    std::atomic<std::uint64_t> available_ { 0 };
};

/**
 * The applied mix of one shared effect slot. type is the active native effect
 * type. mix and rightMix are empty until that exact control has an applied
 * route. Simple Delay uses rightMix for its second Wet control. This is a
 * fixed-size value type. Any thread can make and copy it. It cannot fail.
 */
struct LiveEffectMixValue
{
    std::uint8_t type { 0 };
    std::optional<float> mix;
    std::optional<float> rightMix;
};

/**
 * The live destination values of one native chunk. Each value is the
 * normalized position from 0 to 1 that the consumer of voiceSerial last
 * applied. Effect slots hold the shared value from their own control and
 * voice selection, including tail holds. A value is empty when its consumer
 * or route is unavailable. voiceSerial is 0 when no per-voice value is
 * present. A fixed-size value type. Any thread can make and copy it. It cannot
 * fail.
 */
struct LiveDestinationValue
{
    std::optional<float> filter1Cutoff;
    std::optional<float> filter2Cutoff;
    std::optional<float> filter1Resonance;
    std::optional<float> filter2Resonance;
    std::optional<float> filter1Drive;
    std::optional<float> filter2Drive;
    std::array<std::optional<float>, 6> sourceFilterCutoffs {};
    std::array<std::optional<float>, 6> sourceFilterResonances {};
    std::array<std::optional<float>, 6> sourceFilterDrives {};
    std::array<std::optional<float>, 6> sourceLevels {};
    std::array<std::optional<float>, 6> sourcePans {};
    std::array<std::optional<float>, 6> sourceWavetablePositions {};
    std::array<std::optional<float>, 6> sourceWavetableSymmetries {};
    std::array<LiveEffectMixValue, 12> effectMixes {};
    std::uint64_t voiceSerial { 0 };
};

/**
 * Identifies the native engine that made a destination value. candidate is
 * the compile or state generation of the engine. epoch counts the resets that
 * the product applies outside the candidate. Any thread can make and copy it.
 */
struct LiveDestinationStamp
{
    std::uint64_t candidate { 0 };
    std::uint64_t epoch { 0 };
};

/** Returns true when two stamps name the same engine and reset. It cannot fail. */
inline bool operator==(const LiveDestinationStamp& a, const LiveDestinationStamp& b) noexcept
{
    return a.candidate == b.candidate && a.epoch == b.epoch;
}

/** Returns true when two stamps differ. It cannot fail. */
inline bool operator!=(const LiveDestinationStamp& a, const LiveDestinationStamp& b) noexcept
{
    return !(a == b);
}

/**
 * The latest destination value of the audio callback with its engine stamp.
 * sequence is 0 until the first publish and then grows with each publish.
 * A fixed-size value type. Any thread can make and copy it. It cannot fail.
 */
struct LiveDestinationSnapshot
{
    LiveDestinationValue value;
    LiveDestinationStamp stamp;
    std::uint64_t sequence { 0 };
};

/**
 * Sends the latest destination snapshot from the audio thread to the message
 * thread without a lock or an allocation. It uses the triple buffer of
 * LiveOutputCapture, so a read never mixes two publishes. The audio thread is
 * the one writer and the message thread is the one reader. The owner keeps it
 * alive while the audio callback runs. Its functions cannot fail.
 */
class LiveDestinationExchange
{
public:
    /** Audio thread. Publishes one value and its stamp with the next sequence. */
    void publish(const LiveDestinationValue& value, const LiveDestinationStamp& stamp) noexcept;

    /**
     * Message thread. Copies the latest snapshot into out. Returns false and
     * leaves out unchanged before the first publish.
     */
    bool read(LiveDestinationSnapshot& out) noexcept;

private:
    static constexpr unsigned freshBit { 4U };
    static constexpr unsigned indexMask { 3U };

    // The audio thread owns back_ and published_. The message thread owns front_.
    std::uint64_t published_ { 0 };
    unsigned back_ { 0 };
    unsigned front_ { 2 };
    std::array<LiveDestinationSnapshot, 3> buffers_ {};
    std::atomic<unsigned> middle_ { 1 };
};
} // namespace solstice::synth

namespace solstice::host
{
using LiveOutputSnapshot = synth::LiveOutputSnapshot;
using LiveOutputCapture = synth::LiveOutputCapture;
} // namespace solstice::host
