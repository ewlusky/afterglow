// The look of both apps – how hard a finger presses on glass, which tells only how large it is.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// iOS reports a touch's size in coarse steps, and people's fingers differ, so the surface learns the smallest and the
// largest it sees and reads a size as a place between the two. A thumb that lies flat is not pressing for all that: a
// finger that only rests weighs `rest` at most, however large it is, and what it grows beyond the size it landed with
// goes up from there to 1. So every finger can lean in, the large ones too.
// Plain Swift, tested on Linux.

import Foundation

struct FingerSize {
  /// What a finger weighs at most while it only rests (the engine takes up to 0.8 for rest: ag_engine.c, LEAN_REST).
  static let rest = 0.7
  /// How long a finger is still landing (it grows as it flattens), seconds.
  static let landing = 0.12

  private var smallest = Double.infinity
  private var largest = 0.0

  mutating func learn(_ r: Double) {
    guard r > 0 else { return }
    smallest = min(smallest, r)
    largest = max(largest, r)
  }

  /// A size as 0 ... 1 between the smallest and the largest seen so far (0.55 until two sizes have been told apart).
  func place(_ r: Double) -> Double {
    guard r > 0 else { return 0.5 }
    guard largest - smallest >= 2 else { return 0.55 }
    return min(1, max(0, (r - smallest) / (largest - smallest)))
  }

  /// How hard a finger of the size `r` presses that was `landed` large when it had landed, 0 ... 1.
  func press(_ r: Double, landed: Double) -> Double {
    let now = place(r), then = place(landed), rest = FingerSize.rest
    guard then > rest else { return now }
    return now <= then ? rest * now / then : rest + (1 - rest) * (now - then) / (1 - then)
  }
}
