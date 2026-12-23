#pragma once
// Our own small stand-in for the handful of DSP classes the effect rack asks for by these names.
// Nothing here comes from JUCE: the ladder is the four-pole ladder with a 0.3 zero per stage that
// Valimaki and Huovilainen published (Computer Music Journal 30:2, 2006), and the oversampler is a
// two-path all-pass half-band pair designed by the closed-form elliptic method (Valenzuela and
// Constantinides, 1983). Constants marked LAW are to be held against the reference by measurement.
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace juce::dsp
{
struct ProcessSpec
{
    double sampleRate;
    std::uint32_t maximumBlockSize;
    std::uint32_t numChannels;
};

template <typename T>
class AudioBlock
{
public:
    AudioBlock() = default;
    AudioBlock (T* const* channelData, std::size_t channelCount, std::size_t start, std::size_t frameCount)
        : count (channelCount), frames (frameCount)
    {
        for (std::size_t c = 0; c < channelCount && c < data.size(); ++c)
            data[c] = channelData[c] + start;
    }
    [[nodiscard]] std::size_t getNumSamples() const noexcept { return frames; }
    [[nodiscard]] std::size_t getNumChannels() const noexcept { return count; }
    [[nodiscard]] T* getChannelPointer (std::size_t channel) const noexcept { return data[channel]; }

private:
    std::array<T*, 2> data {};
    std::size_t count = 0, frames = 0;
};

template <typename T>
struct ProcessContextReplacing
{
    explicit ProcessContextReplacing (AudioBlock<T>& b) : block (b) {}
    [[nodiscard]] AudioBlock<T>& getOutputBlock() const noexcept { return block; }
    [[nodiscard]] AudioBlock<T>& getInputBlock() const noexcept { return block; }
    AudioBlock<T>& block;
};

enum class LadderFilterMode { LPF12, HPF12, BPF12, LPF24, HPF24, BPF24 };

template <typename T>
class LadderFilter
{
public:
    using Mode = LadderFilterMode;

    LadderFilter()
    {
        // LAW: the saturator is read from a table of 128 points over -5..5, straight lines between.
        for (std::size_t i = 0; i < table.size(); ++i)
            table[i] = static_cast<T> (std::tanh (-5.0 + 10.0 * static_cast<double> (i) / (table.size() - 1)));
        setMode (Mode::LPF12);
        setDrive (T (1.2));
        setResonance (T (0));
        setCutoffFrequencyHz (T (2000));
    }

    void prepare (const ProcessSpec& spec)
    {
        rate = spec.sampleRate;
        state.assign (spec.numChannels, {});
        rampFrames = static_cast<int> (std::floor (0.05 * rate)); // LAW: both ramps last 50 ms
        setCutoffFrequencyHz (cutoffHz);
        reset();
    }

    void setMode (Mode newMode) noexcept
    {
        // Weights of the input and the four stage outputs for each response (the binomial sums of the paper).
        switch (newMode)
        {
            case Mode::LPF12: mix = {0, 0, 1, 0, 0}; comp = T (0.5); break;
            case Mode::HPF12: mix = {1, -2, 1, 0, 0}; comp = T (0); break;
            case Mode::BPF12: mix = {0, 0, -1, 1, 0}; comp = T (0.5); break;
            case Mode::LPF24: mix = {0, 0, 0, 0, 1}; comp = T (0.5); break;
            case Mode::HPF24: mix = {1, -4, 6, -4, 1}; comp = T (0); break;
            case Mode::BPF24: mix = {0, 0, 1, -2, 1}; comp = T (0.5); break;
        }
        for (auto& m : mix)
            m *= T (1.2); // LAW: output level
    }

    void setCutoffFrequencyHz (T hz) noexcept
    {
        cutoffHz = hz;
        pole.target = static_cast<T> (std::exp (-6.283185307179586 * static_cast<double> (hz) / rate));
        pole.start (rampFrames);
    }

    void setResonance (T amount) noexcept
    {
        reso.target = T (0.1) + T (0.9) * amount; // LAW
        reso.start (rampFrames);
    }

    void setDrive (T amount) noexcept
    {
        drive = amount;
        drive2 = T (0.96) + T (0.04) * amount;                               // LAW (rises with the drive, 1 at drive 1)
        gain = static_cast<T> (0.3903 + 0.6103 * std::pow (drive, -2.642));  // LAW
        gain2 = static_cast<T> (0.3903 + 0.6103 * std::pow (drive2, -2.642)); // LAW
    }

    void reset() noexcept
    {
        for (auto& s : state)
            s = {};
        pole.snap();
        reso.snap();
    }

    template <typename Context>
    void process (const Context& context) noexcept
    {
        auto& block = context.getOutputBlock();
        const auto frames = block.getNumSamples();
        const auto channels = block.getNumChannels();
        for (std::size_t n = 0; n < frames; ++n)
        {
            updateSmoothers();
            for (std::size_t c = 0; c < channels; ++c)
                block.getChannelPointer (c)[n] = processSample (block.getChannelPointer (c)[n], c);
        }
    }

protected:
    T processSample (T input, std::size_t channel) noexcept
    {
        auto& s = state[channel];
        const T p = pole.now;
        const T g = T (1) - p;
        const T direct = g * T (1.0 / 1.3), delayed = g * T (0.3 / 1.3);
        const T in = gain * saturate (drive * input);
        const T a = in - T (4) * reso.now * (gain2 * saturate (drive2 * s[4]) - comp * in);
        const T b = delayed * s[0] + p * s[1] + direct * a;
        const T c = delayed * s[1] + p * s[2] + direct * b;
        const T d = delayed * s[2] + p * s[3] + direct * c;
        const T e = delayed * s[3] + p * s[4] + direct * d;
        s = {a, b, c, d, e};
        return a * mix[0] + b * mix[1] + c * mix[2] + d * mix[3] + e * mix[4];
    }

    void updateSmoothers() noexcept
    {
        pole.step();
        reso.step();
    }

private:
    struct Ramp
    {
        T now {}, target {}, delta {};
        int left = 0;
        void start (int frames) noexcept
        {
            if (frames <= 0 || now == target) { snap(); return; }
            left = frames;
            delta = (target - now) / static_cast<T> (frames);
        }
        void snap() noexcept { now = target; left = 0; }
        void step() noexcept
        {
            if (left <= 0) return;
            if (--left == 0) now = target; else now += delta;
        }
    };

    T saturate (T x) const noexcept
    {
        const T pos = (std::fmin (std::fmax (x, T (-5)), T (5)) + T (5)) * T ((table.size() - 1) / 10.0);
        auto i = static_cast<std::size_t> (pos);
        if (i >= table.size() - 1) i = table.size() - 2;
        const T f = pos - static_cast<T> (i);
        return table[i] + f * (table[i + 1] - table[i]);
    }

    std::array<T, 128> table {};
    std::vector<std::array<T, 5>> state { 2 };
    std::array<T, 5> mix {};
    Ramp pole, reso;
    T comp = T (0.5), drive = T (1.2), drive2 = T (1), gain = T (1), gain2 = T (1), cutoffHz = T (2000);
    double rate = 44100.0;
    int rampFrames = 2205;
};

template <typename T>
class Oversampling
{
public:
    enum FilterType { filterHalfBandFIREquiripple, filterHalfBandPolyphaseIIR };

    Oversampling (std::size_t channelCount, std::size_t factorLog2, FilterType, bool = true, bool = false)
        : channels (channelCount), stages (factorLog2)
    {
        // LAW: orders and transition widths of the two stages are ours until measured.
        for (std::size_t s = 0; s < stages; ++s)
            stage.emplace_back (channelCount, s == 0 ? 6 : 3, s == 0 ? 0.06 : 0.11);
    }

    void initProcessing (std::size_t maximumBlock)
    {
        for (std::size_t c = 0; c < channels; ++c)
            for (std::size_t s = 0; s <= stages; ++s)
                work[s][c].assign (maximumBlock << s, T (0));
        reset();
    }

    void reset() noexcept
    {
        for (auto& s : stage)
            s.reset();
    }

    AudioBlock<T> processSamplesUp (const AudioBlock<T>& input) noexcept
    {
        const auto frames = input.getNumSamples();
        for (std::size_t c = 0; c < channels; ++c)
        {
            const T* from = input.getChannelPointer (c);
            for (std::size_t s = 0; s < stages; ++s)
            {
                T* to = work[s + 1][c].data();
                stage[s].up (c, from, to, frames << s);
                from = to;
            }
            pointers[c] = work[stages][c].data();
        }
        return AudioBlock<T> (pointers.data(), channels, 0, frames << stages);
    }

    void processSamplesDown (AudioBlock<T>& output) noexcept
    {
        const auto frames = output.getNumSamples();
        for (std::size_t c = 0; c < channels; ++c)
            for (std::size_t s = stages; s-- > 0;)
            {
                T* to = s == 0 ? output.getChannelPointer (c) : work[s][c].data();
                stage[s].down (c, work[s + 1][c].data(), to, frames << s);
            }
    }

private:
    // Two all-pass chains a half sample apart: together a half-band low-pass.
    struct HalfBand
    {
        HalfBand (std::size_t channelCount, int coefficients, double transition)
        {
            const double pi = 3.141592653589793;
            double k = std::tan ((1.0 - transition * 2.0) * pi / 4.0);
            k *= k;
            const double root = std::pow (1.0 - k * k, 0.25);
            const double e = 0.5 * (1.0 - root) / (1.0 + root);
            const double e4 = e * e * e * e;
            const double q = e * (1.0 + e4 * (2.0 + e4 * (15.0 + 150.0 * e4)));
            const int order = coefficients * 2 + 1;
            for (int index = 1; index <= coefficients; ++index)
            {
                double num = 0.0, den = 0.5, term = 1.0;
                for (int i = 0, sign = 1; std::fabs (term) > 1e-100; ++i, sign = -sign)
                {
                    term = std::pow (q, i * (i + 1)) * sign;
                    num += term * std::sin ((i * 2 + 1) * index * pi / order);
                }
                num *= std::pow (q, 0.25);
                term = 1.0;
                for (int i = 1, sign = -1; std::fabs (term) > 1e-100; ++i, sign = -sign)
                {
                    term = std::pow (q, i * i) * sign;
                    den += term * std::cos (i * 2 * index * pi / order);
                }
                double w = num / den;
                w *= w;
                const double x = std::sqrt ((1.0 - w * k) * (1.0 - w / k)) / (1.0 + w);
                ((index & 1) ? even : odd).push_back (static_cast<T> ((1.0 - x) / (1.0 + x)));
            }
            lanes.resize (channelCount);
            for (auto& lane : lanes)
                for (auto& path : lane.memory)
                    path.assign (2 * (even.size() + odd.size()) + 2, T (0));
        }

        void reset() noexcept
        {
            for (auto& lane : lanes)
            {
                for (auto& path : lane.memory)
                    std::fill (path.begin(), path.end(), T (0));
                lane.held = T (0);
            }
        }

        // One first-order all-pass in z^-2 per coefficient: y = c (x - y1) + x1.
        static T chain (const std::vector<T>& coefficient, T* memory, T x) noexcept
        {
            for (std::size_t i = 0; i < coefficient.size(); ++i)
            {
                const T y = coefficient[i] * (x - memory[2 * i + 1]) + memory[2 * i];
                memory[2 * i] = x;
                memory[2 * i + 1] = y;
                x = y;
            }
            return x;
        }

        void up (std::size_t channel, const T* in, T* out, std::size_t frames) noexcept
        {
            auto& lane = lanes[channel];
            for (std::size_t n = 0; n < frames; ++n)
            {
                out[2 * n] = chain (even, lane.memory[0].data(), in[n]);
                out[2 * n + 1] = chain (odd, lane.memory[1].data(), in[n]);
            }
        }

        void down (std::size_t channel, const T* in, T* out, std::size_t frames) noexcept
        {
            auto& lane = lanes[channel];
            for (std::size_t n = 0; n < frames; ++n)
            {
                const T straight = chain (even, lane.memory[2].data(), in[2 * n]);
                out[n] = T (0.5) * (straight + lane.held);
                lane.held = chain (odd, lane.memory[3].data(), in[2 * n + 1]);
            }
        }

        struct Lane
        {
            std::array<std::vector<T>, 4> memory;
            T held {};
        };
        std::vector<T> even, odd;
        std::vector<Lane> lanes;
    };

    std::size_t channels, stages;
    std::vector<HalfBand> stage;
    std::array<std::array<std::vector<T>, 2>, 4> work;
    std::array<T*, 2> pointers {};
};
} // namespace juce::dsp
