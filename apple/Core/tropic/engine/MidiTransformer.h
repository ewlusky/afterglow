#pragma once

#include "PerformanceConfig.h"
#include "SourceProcessor.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace solstice::synth
{
/**
 * Fixed note scheduling state owned by one PresetProcessor.
 * The audio thread calls beginBlock, input and frame in order, then reads limitReached.
 * The caller owns input events and output buffers. Emit runs synchronously and must not reenter
 * the transformer. The transformer never allocates, parses or throws. Invalid settings are ignored.
 */
class MidiTransformer
{
public:
    static constexpr std::size_t keyCapacity = 16;
    static constexpr std::size_t toneCapacity = 80;

    // Audio thread. Starts a host block. Use the callback form when held keys need releases.
    void beginBlock (double sampleRate, double tempo, const PerformanceConfig& config,
                     std::uint64_t frameNumber = 0) noexcept;
    // Audio thread. Emits releases from a setting change at this block's first sample.
    template <typename Emit> void beginBlock (double sampleRate, double tempo, const PerformanceConfig& config,
                                              std::uint64_t frameNumber, Emit emit) noexcept
    {
        beginBlock (sampleRate, tempo, config, PerformanceTransport {}, frameNumber, emit);
    }
    // Audio thread. As above, with the host transport at this block's first frame. DAW grid starts use it.
    template <typename Emit> void beginBlock (double sampleRate, double tempo, const PerformanceConfig& config,
                                              const PerformanceTransport& hostTransport, std::uint64_t frameNumber,
                                              Emit emit) noexcept
    {
        beginBlockImpl (sampleRate, tempo, config, hostTransport, frameNumber, {+[] (void* context, const MidiEvent& value) {
            (*static_cast<Emit*> (context)) (value);
        }, &emit});
    }
    // Audio thread. Consumes an input event in order, before frame at the same sample.
    template <typename Emit> void input (const MidiEvent& event, Emit emit) noexcept
    {
        inputImpl (event, {+[] (void* context, const MidiEvent& value) {
            (*static_cast<Emit*> (context)) (value);
        }, &emit});
    }
    // Audio thread. Runs gates and steps at one absolute frame, after its input events.
    template <typename Emit> void frame (std::uint64_t frameNumber, Emit emit) noexcept
    {
        frameImpl (frameNumber, {+[] (void* context, const MidiEvent& value) {
            (*static_cast<Emit*> (context)) (value);
        }, &emit});
    }
    // Audio thread. Clears keys, clocks and pending strikes. It does not emit events.
    void reset() noexcept;
    // Audio thread. Copies the schedule across a compatible same-rate processor swap.
    void adoptFrom (const MidiTransformer& previous) noexcept;
    // Audio thread. Returns whether a key or batch was refused since reset.
    [[nodiscard]] bool limitReached() const noexcept { return limit; }
    // Audio thread. Copies the newest step of each layer and the pitches that sound now, without allocation.
    void activity (PerformanceActivity& out) const noexcept;

private:
    struct Gesture
    {
        int bend = 8192, slide = 64, pressure = 0;
        bool hasBend = false, hasSlide = false, hasPressure = false;
    };
    struct Key
    {
        bool active = false, held = false, local = false;
        int channel = 0, note = 0, velocity = 0;
        int tuningCents = 0;
        bool hasTuningTable = false;
        std::array<std::int16_t, 12> tuningCentsTable {};
        std::uint8_t stream = 0;
        std::uint64_t serial = 0, frame = 0;
        std::array<int, 5> pitches {};
        std::size_t count = 0;
        Gesture gesture;

        [[nodiscard]] int outputTuningCents (const int pitch) const noexcept
        {
            if (! hasTuningTable || pitch < 0 || pitch > 127)
                return tuningCents;
            return tuningCentsTable[static_cast<std::size_t> (pitch % 12)];
        }
    };
    struct Tone
    {
        bool active = false, pending = false;
        bool local = false;
        int channel = 0, pitch = 0;
        int tuningCents = 0;
        std::uint8_t stream = 0;
        std::uint16_t owners = 0;
        std::uint64_t serial = 0, deadline = 0;
    };
    struct Clock
    {
        bool running = false, gate = false;
        std::int64_t start = 0, anchor = 0;
        std::uint64_t step = 0, cursor = 0, serial = 0, owner = 0;
        std::uint64_t anchorStep = 0;
        int pitch = 0, channel = 0;
        int tuningCents = 0;
        std::uint8_t stream = 0;
        std::int8_t layer = -1;
        int swing = 0;
        bool local = false;
        bool boundary = false;
        bool started = false;
        // A DAW grid start waits for gridBeat. Until the first strike, start is the planned strike sample.
        bool grid = false;
        long double gridBeat = 0.0L;
        long double duration = 1.0L;
        long double base = 1.0L;
        ArpLayer settings;
        std::uint32_t random = 1;
    };
    struct Choice
    {
        const Key* key = nullptr;
        int pitch = 0;
        int tuningCents = 0;
    };
    struct Emit
    {
        void (*call) (void*, const MidiEvent&);
        void* context;
        void operator() (const MidiEvent& event) const noexcept { call (context, event); }
    };

    [[nodiscard]] bool active() const noexcept { return config.chords.enabled || config.arpeggiator; }
    [[nodiscard]] static bool gesture (const MidiEvent& event) noexcept;
    void rememberGesture (const MidiEvent& event) noexcept;
    [[nodiscard]] std::size_t keyIndex (const MidiEvent& event) const noexcept;
    [[nodiscard]] const Key* owner (const Tone& tone) const noexcept;
    [[nodiscard]] bool hasKeys (std::size_t stream) const noexcept;
    [[nodiscard]] bool retainClock (Clock& clock, std::size_t excluded = keyCapacity) noexcept;
    void mirror (const MidiEvent& event) noexcept;
    void beginBlockImpl (double sampleRate, double tempo, const PerformanceConfig& config,
                         const PerformanceTransport& hostTransport, std::uint64_t frameNumber, Emit emit) noexcept;
    [[nodiscard]] bool gridStart() const noexcept;
    void alignToGrid (Clock& clock) noexcept;
    void placeOnGrid (Clock& clock) noexcept;
    void inputImpl (const MidiEvent& event, Emit emit) noexcept;
    void frameImpl (std::uint64_t frameNumber, Emit emit) noexcept;
    void keyEvent (const MidiEvent& event, Emit emit) noexcept;
    void clearChannel (const MidiEvent& event, Emit emit) noexcept;
    void clearOrigin (bool local, Emit emit) noexcept;
    void pitches (Key& key) noexcept;
    [[nodiscard]] std::size_t choices (std::size_t stream, std::array<Choice, toneCapacity>& output) const noexcept;
    [[nodiscard]] Choice choice (std::size_t stream, std::size_t layer, const ArpLayer& settings) noexcept;
    [[nodiscard]] long double duration (const ArpLayer& layer, std::uint64_t step, int swing) const noexcept;
    [[nodiscard]] std::int64_t stepDeadline (const Clock& clock) const noexcept;
    void strike (Tone& tone, const Key& key, int layer, Emit emit) noexcept;
    void release (const Tone& tone, int velocity, Emit emit) noexcept;
    void releaseClock (Clock& clock, int velocity, Emit emit) noexcept;
    void rebuild (Emit emit) noexcept;
    void advance (std::size_t stream, std::size_t layer, Emit emit) noexcept;
    void stopEmpty (std::size_t stream, Emit emit) noexcept;
    void schedule (Tone& tone, const Key& key) noexcept;
    void emitGesture (const Key& key, std::uint64_t serial, int layer, Emit emit) noexcept;
    [[nodiscard]] static std::int64_t deadline (std::int64_t start, long double duration) noexcept;

    PerformanceConfig config;
    PerformanceTransport transport;
    double rate = 48000.0, tempo = 120.0;
    std::uint64_t now = 0, blockStart = 0, nextKey = 0, nextStrike = 0;
    std::array<Key, keyCapacity> keys {};
    std::array<Tone, toneCapacity> tones {};
    std::array<std::array<Clock, 3>, 32> clocks {};
    std::array<std::array<Gesture, 16>, 2> gestures {};
    bool limit = false;
};
} // namespace solstice::synth
