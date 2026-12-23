// SynthKit - who has which hand: sixteen of the synth's channels for each instrument that plays it (synthcore.h).
// SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).

/// The hands there are for instruments, given out one by one: the next is always the one that was given back longest ago.
/// More instruments than hands share the last.
struct SynthHands<Owner: Hashable> {
  private var has: [Owner: Int] = [:]
  private var free = Array(SynthEngine.instruments)

  var owners: Set<Owner> { Set(has.keys) }
  var taken: Set<Int> { Set(has.values) }

  mutating func come(_ who: Owner) -> Int {
    let hand = has[who] ?? (free.isEmpty ? SynthEngine.instruments.last! : free.removeFirst())
    has[who] = hand
    return hand
  }
  /// -> the hand it had
  mutating func leave(_ who: Owner) -> Int {
    let hand = has.removeValue(forKey: who) ?? SynthEngine.instruments.last!
    if !taken.contains(hand), !free.contains(hand) { free.append(hand) }
    return hand
  }
}
