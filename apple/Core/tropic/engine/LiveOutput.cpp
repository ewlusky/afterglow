#include "LiveOutput.h"

#include <algorithm>
#include <cmath>

namespace solstice::synth
{
void LiveOutputCapture::setSampleRate(const double sampleRate) noexcept
{
    available_.store(0, std::memory_order_release);
    sampleRate_.store(sampleRate, std::memory_order_relaxed);
    ring_.fill(0.0F);
    write_ = 0;
    pending_ = 0;
}

void LiveOutputCapture::push(const float* const* channels, const int channelCount, const int sampleCount) noexcept
{
    if (channels == nullptr || channelCount <= 0 || sampleCount <= 0)
        return;
    auto used = 0;
    for (auto channel = 0; channel < channelCount; ++channel)
        if (channels[channel] != nullptr)
            ++used;
    if (used == 0)
        return;

    for (auto sample = 0; sample < sampleCount; ++sample)
    {
        auto sum = 0.0F;
        auto dominant = 0.0F;
        auto strongest = 0.0F;
        for (auto channel = 0; channel < channelCount; ++channel)
            if (channels[channel] != nullptr)
            {
                const auto value = channels[channel][sample];
                sum += value;
                const auto magnitude = std::abs(value);
                if (magnitude > strongest)
                {
                    dominant = value;
                    strongest = magnitude;
                }
            }
        const auto cancelled = used > 1 && std::abs(sum) < strongest * 0.25F;
        const auto mono = cancelled ? dominant : sum / static_cast<float>(used);
        ring_[write_] = mono;
        write_ = (write_ + 1) % LiveOutputSnapshot::capacity;
        if (++pending_ >= publishInterval)
        {
            pending_ = 0;
            publish();
        }
    }
}

void LiveOutputCapture::publish() noexcept
{
    auto& target = buffers_[back_];
    auto peak = 0.0F;
    for (std::size_t index = 0; index < LiveOutputSnapshot::capacity; ++index)
    {
        const auto value = ring_[(write_ + index) % LiveOutputSnapshot::capacity];
        target.samples[index] = value;
        peak = std::max(peak, std::abs(value));
    }
    target.peak = peak;
    target.sampleRate = sampleRate_.load(std::memory_order_relaxed);
    target.sequence = ++published_;
    // The written buffer becomes the middle buffer, and the old middle buffer becomes the next write target.
    back_ = middle_.exchange(back_ | freshBit, std::memory_order_acq_rel) & indexMask;
    available_.store(target.sequence, std::memory_order_release);
}

bool LiveOutputCapture::read(LiveOutputSnapshot& out) noexcept
{
    if (available_.load(std::memory_order_acquire) == 0)
        return false;
    if ((middle_.load(std::memory_order_acquire) & freshBit) != 0)
        front_ = middle_.exchange(front_, std::memory_order_acq_rel) & indexMask;
    const auto& latest = buffers_[front_];
    if (latest.sequence == 0)
        return false;
    out = latest;
    return true;
}

void LiveDestinationExchange::publish(const LiveDestinationValue& value, const LiveDestinationStamp& stamp) noexcept
{
    auto& target = buffers_[back_];
    target.value = value;
    target.stamp = stamp;
    target.sequence = ++published_;
    back_ = middle_.exchange(back_ | freshBit, std::memory_order_acq_rel) & indexMask;
}

bool LiveDestinationExchange::read(LiveDestinationSnapshot& out) noexcept
{
    if ((middle_.load(std::memory_order_acquire) & freshBit) != 0)
        front_ = middle_.exchange(front_, std::memory_order_acq_rel) & indexMask;
    const auto& latest = buffers_[front_];
    if (latest.sequence == 0)
        return false;
    out = latest;
    return true;
}
} // namespace solstice::synth
