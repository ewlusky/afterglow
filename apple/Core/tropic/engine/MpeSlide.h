#pragma once

namespace solstice::synth::detail
{
inline constexpr int defaultMpeSlide = 64;

inline int expandMpeSlide (const int value) noexcept
{
    return value <= 64
        ? value * 128
        : 8192 + (value - 64) * 8191 / 63;
}

// tropic: every touch, and how hard a note is struck, is read in 14 bits: 64 is exactly the middle, 127 the top
// (fixes.py, "touches read 64 as the middle")
inline float mpePlace (const int value) noexcept
{
    return static_cast<float> (expandMpeSlide (value)) / 16383.0F;
}

inline float mpeSlidePosition (
    const bool relative, const int origin, const int value) noexcept
{
    if (! relative)
        return mpePlace (value);

    const auto start = expandMpeSlide (origin);
    const auto position = expandMpeSlide (value);
    if (position == 16383)
        return 1.0F;
    if (position == start)
        return 0.0F;
    return static_cast<float> (position - start)
        / static_cast<float> (position < start ? start : 16383 - start);
}
} // namespace solstice::synth::detail
