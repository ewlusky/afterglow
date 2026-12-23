// The synth's face - a beat that a person taps, and how fast it is.
// SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).

import Foundation

/// Every tap is a little early or late. The mean of the gaps between them is only the last tap less the first, and has all of
/// both their faults: so a straight line is laid through the taps, by least squares, and each of them counts.
struct FaceTaps {
  /// When each came, the last sixteen at most.
  private var at: [Double] = []
  var count: Int { at.count }

  /// Seconds from one beat to the next.
  private var beat: Double? {
    guard at.count > 1 else { return nil }
    let n = Double(at.count), middle = (n - 1) / 2
    let sum = at.enumerated().reduce(0) { $0 + (Double($1.offset) - middle) * ($1.element - at[0]) }
    return sum * 12 / (n * (n * n - 1))
  }

  /// -> beats a minute; nil: it takes one more. A long pause begins anew, and so does a tap a quarter of a beat off or more,
  /// from the tap before it: whoever wants another tempo has it with two taps.
  mutating func tap(_ now: Double) -> Double? {
    if let last = at.last {
      let gap = now - last
      if gap >= 0, gap < 0.15 { return beat.map { 60 / $0 } }          // (a finger that bounced)
      if gap < 0 || gap > 3.2 { at = [] } else if let b = beat, abs(gap / b - 1) > 0.25 { at = [last] }
    }
    at = at.suffix(15) + [now]
    return beat.map { 60 / $0 }
  }
}
