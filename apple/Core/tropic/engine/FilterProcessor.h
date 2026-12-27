#pragma once

#include <array>
#include <cstddef>
#include <memory>
#include <optional>

namespace solstice::synth
{
/** Filter type indexes from the preset schema. Any thread can copy them without failure. */
enum class FilterType
{
    LP12, LP24, BP, Notch, HP12, HP24, Comb,
    SvLP12, SvBP12, SvHP12, SvLP24, SvBP24, SvHP24, Saturation, Wavefolder
};

/** Settings for one filter lane. They own no resources. Any thread can copy them without failure. */
struct FilterConfig
{
    FilterType type = FilterType::LP12;
    bool enabled = false;
    double cutoffHz = 1000.0;
    double resonance = 0.1;
    double keytracking = 0.0;
    double drive = 0.0;
    double combDelaySeconds = 0.005;
    double combMix = 0.0;
    double combFeedback = 0.0;
    // Equator2 Filter 1 uses a linear delay and adds the return to the input.
    // tropic: so do Filter 2 and the sources' own filters (fixes.py, "comb: the second filter's and the sources' as
    // the first's")
    bool additiveComb = false;
    double waveshaperBias = 0.0;
    double waveshaperLevel = 1.0;
    // The runtime supplies the normalized preset control alongside its converted base gain.
    std::optional<double> normalizedWaveshaperLevel;
    bool toneEnabled = false;
    bool tonePost = false;
    double toneHighpassHz = 10.0;
    double toneLowpassHz = 15000.0;
};

/**
 * One stereo lane. The processor owns its settings, filter history, and delay memory.
 * Stop audio callbacks before reset or destruction.
 */
class FilterProcessor
{
public:
    // Control thread. Copies the settings. Nonfinite values use defaults and other values stay within range.
    // Rates outside 1 to 384,000 Hz use 48 kHz. Disabled or unknown types bypass. Allocation can throw.
    FilterProcessor (const FilterConfig& config, double sampleRate);
    ~FilterProcessor();

    // Audio thread or stopped control thread. Resets both channels and the delay to the state of
    // a new processor and tracks cutoff from MIDI note 60. Use it when no note starts, for example
    // for an effect lane. It runs in constant time and cannot fail or allocate.
    void reset() noexcept;

    // Audio thread or stopped control thread. Resets the lane as reset() does for the start of a note,
    // and tracks cutoff from note. Notes outside 0 to 127 use the nearest limit. LP12, LP24, Notch,
    // SvLP12, and SvLP24 then give 128 frames of silence and fade in over the next 128 frames.
    // It runs in constant time and cannot fail or allocate.
    void startNote (int note) noexcept;
    // tropic: a mono legato key's move: the filter carries on, retuned to the new key where it follows the key (fixes.py,
    // "mono and the voice cap")
    void moveNote (int note) noexcept;

    // Audio thread. Starts the lane at note, then takes the filter history of previous if
    // both lanes have the same type. A settings change then does not restart the sound.
    // It cannot fail or allocate.
    void continueFrom (const FilterProcessor& previous, int note) noexcept;

    // Audio thread. Adds a normalized offset to the stored cutoff without a history reset.
    // Nonfinite offsets restore the base cutoff. It cannot fail or allocate.
    void modulateCutoff (float offset) noexcept;
    // tropic (speed): all ten at once, in the order cutoff, resonance, drive, comb delay, mix and feedback, shaper bias and
    // level, tone high-pass and low-pass; what stands still since the last call costs one comparison
    void modulate (const std::array<float, 10>& offsets) noexcept;
    // tropic: from now on the cutoff goes in a straight line of Hz to where this offset puts it, and stays there; `from`
    // is where it starts if not where it is (fixes.py, "a cutoff goes in straight lines of Hz")
    void leadCutoff (const float* from, float offset, double samples) noexcept;
    // Audio thread. Returns the cutoff position from 0 to 1 that the filter last tuned: the base
    // control plus the applied offset, before keytracking. A lane without a cutoff returns no value.
    // It cannot fail or allocate.
    [[nodiscard]] std::optional<float> cutoffPosition() const noexcept;
    // Audio thread. Adds a normalized offset to resonance and retunes the current note.
    // Nonfinite offsets restore the base resonance. It cannot fail or allocate.
    void modulateResonance (float offset) noexcept;
    // Audio thread. Returns the normalized resonance last used by a filter that displays it.
    // A Comb or waveshaper lane returns no value. It cannot fail or allocate.
    [[nodiscard]] std::optional<float> resonancePosition() const noexcept;
    // Audio thread. Adds a normalized offset to Drive and retunes the distortion.
    // It cannot fail or allocate.
    void modulateDrive (float offset) noexcept;
    // Audio thread. Returns the normalized Drive last used by a filter that displays it.
    // A Comb lane returns no value. It cannot fail or allocate.
    [[nodiscard]] std::optional<float> drivePosition() const noexcept;
    // Audio thread. Adds normalized offsets to the Tone shelf frequencies.
    // The calls cannot fail or allocate.
    void modulateToneHighpass (float offset) noexcept;
    void modulateToneLowpass (float offset) noexcept;
    // Audio thread. Adds a normalized offset to Comb Delay without moving its history.
    // It cannot fail or allocate.
    void modulateCombDelay (float offset) noexcept;
    // Audio thread. Adds a normalized offset to Comb Mix.
    // It cannot fail or allocate.
    void modulateCombMix (float offset) noexcept;
    // Audio thread. Adds a normalized offset to Comb Feedback.
    // It cannot fail or allocate.
    void modulateCombFeedback (float offset) noexcept;
    // Audio thread. Adds normalized offsets to Waveshaper Bias and Level.
    // The calls cannot fail or allocate.
    void modulateWaveshaperBias (float offset) noexcept;
    void modulateWaveshaperLevel (float offset) noexcept;

    // Audio thread. Borrows and overwrites two distinct arrays of at least frames samples.
    // A disabled lane leaves them unchanged. It cannot fail or allocate.
    void processBlock (float* left, float* right, std::size_t frames) noexcept;

private:
    struct State;
    std::unique_ptr<State> state;
};
} // namespace solstice::synth
