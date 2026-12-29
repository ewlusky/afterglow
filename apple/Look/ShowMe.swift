// The look of both apps – "Show me": the app's own finger plays a sound, one touch after another, with a line for each.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Nothing of Apple's here: what the finger does at each moment. The pads, the keys and the layouts put it where their
// home note is.

import Foundation

enum ShowMe {
  /// A finger: how far it is from the home note, in notes to the right and in pads up, and how hard it presses.
  struct Finger: Equatable {
    var right = 0.0
    var up = 0.0
    var press = 0.0
  }

  private static func ease(_ u: Double) -> Double { u <= 0 ? 0 : u >= 1 ? 1 : u * u * (3 - 2 * u) }

  /// So many seconds in: the words, and the finger (nil: it has let go). nil: it is over. `right`: there is a note to the
  /// right of the home note to glide to (else it glides to the left).
  static func note(_ t: Double, right: Bool = true) -> (big: String, small: String, finger: Finger?)? {
    if t < 1.9 { return ("Lean in", "Press harder, slowly, and listen.", Finger(press: 0.05 + 0.9 * ease((t - 0.3) / 1.1))) }
    if t < 3.7 { return ("Slide up and down", "It changes the colour of the sound.", Finger(up: 0.9 * sin((t - 1.9) / 1.8 * 2 * .pi), press: 0.55)) }
    if t < 5.4 { return ("Glide sideways", "It bends the note.", Finger(right: ease((t - 3.7) / 0.95) * (right ? 1 : -1), press: 0.5)) }
    if t < 6.6 { return ("Let go", "Fast stops short, slow lingers.", nil) }
    return nil
  }

  /// A kit's bar: when, which pad of its first row up.
  private static let beat: [(at: Double, pad: Int)] = [(0, 0), (0.35, 6), (0.7, 2), (1.05, 6), (1.4, 0), (1.6, 0), (1.75, 6), (2.1, 2), (2.45, 10)]

  /// The same for the punch-ins, each held for a while.
  static func punches(_ t: Double) -> (big: String, small: String, hit: Int, pad: Int, down: Bool)? {
    guard t <= 4.6 else { return nil }
    let all = [0, 4, 9], k = min(all.count - 1, max(0, Int(t / 1.5)))
    return ("Watch", "Hold one, and what plays goes through it.", k, all[k], t - 1.5 * Double(k) <= 1.1)
  }

  /// The same for a kit: which hit it is at, on which of the sixteen pads, and whether the finger is down on it.
  static func kit(_ t: Double) -> (big: String, small: String, hit: Int, pad: Int, down: Bool)? {
    guard t <= 3.1 else { return nil }
    let k = beat.lastIndex { $0.at <= t } ?? 0
    return ("Watch", "Kick, hat, snare. Then it is your turn.", k, beat[k].pad, t >= beat[k].at && t - beat[k].at <= 0.13)
  }
}
