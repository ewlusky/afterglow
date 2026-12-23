#pragma once

#include <cmath>

namespace solstice::preset
{
/**
 * The stored Expression coefficient bends the output up or down.
 * Inputs are values. Any thread can call this function without allocation or failure.
 * The fraction is in [0, 1] and the coefficient is in [-1, 1].
 */
inline double expressionSegment(double from, double to, double fraction, double coefficient) noexcept
{
    const auto bend = to < from ? -coefficient : coefficient;
    const auto magnitude = std::abs(bend);
    const auto ratio = (1.0 - 0.9 * magnitude) / (1.0 + magnitude);
    const auto scale = bend > 0.0 ? ratio : 1.0 / ratio;
    return from + (to - from) * fraction / (fraction + (1.0 - fraction) * scale);
}
} // namespace solstice::preset
