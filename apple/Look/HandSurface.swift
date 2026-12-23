// The look of both apps – a surface whose fingers are notes of their own that bend, slide and press, as on a Lightpad
// (MPE): the pads (PadSurface) and the keys (KeySurface).
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
//   GLIDE   sideways from where it landed: one pad across is one semitone (on keys: as far as the keys lie apart), with a
//           small dead zone (a rolling finger stays in tune). Pitch bend, 48 semitones a full bend (MPE's own).
//   SLIDE   up and down from where it landed (CC 74, 64 there, a pad away all the way), as a Lightpad sends it.
//   LIFT    left to the engine, which reads it from how hard the finger still pressed just before it left.
// A light tap always sounds: the velocity never falls under 18. (Strike and press: FingerSurface.swift.)

import UIKit

class HandSurface: FingerSurface {
  static let velocityFloor = 18.0
  static let bendRange = 48.0

  /// A MIDI message for the engine: status, data 1, data 2.
  var emit: ((Int, Int, Int) -> Void)?

  /// Points sideways for a semitone; up or down for all of the slide.
  var semitone: CGFloat = 1
  var reach: CGFloat = 1
  /// How far a finger may roll before it glides, in semitones (under 1).
  var glideDead: Double { 0.18 }

  private struct Channel {
    let number: Int
    var busy: Finger?
    var freed: CFTimeInterval = 0
  }
  private var channels = (1...15).map { Channel(number: $0) }

  override func glided(_ f: Finger) -> Double {
    let d = Double((f.x - f.x0) / semitone), a = abs(d), dead = glideDead
    if a <= dead { return 0 }
    return a < 1 ? (d < 0 ? -1 : 1) * (a - dead) / (1 - dead) : d
  }

  private func bend(_ f: Finger) -> Int { min(16383, max(0, Int((8192 + glided(f) * 8192 / HandSurface.bendRange).rounded()))) }
  private func slide(_ f: Finger) -> Int { min(127, max(0, Int((64 + Double((f.y0 - f.y) / reach) * 63).rounded()))) }
  private func press(_ f: Finger) -> Int { min(127, max(0, Int((pressure(f) * 127).rounded()))) }
  private func velocity(_ f: Finger) -> Int {
    let v = HandSurface.velocityFloor + (127 - HandSurface.velocityFloor) * pow(strike(f), 0.8)
    return min(127, max(1, Int(v.rounded())))
  }

  private func takeChannel() -> Int? {
    let now = CACurrentMediaTime()
    var k = channels.firstIndex { $0.busy == nil && now - $0.freed > 0.03 } ?? channels.firstIndex { $0.busy == nil }
    if k == nil {                                    // (all fifteen held: the oldest finger gives its channel up)
      if let old = fingers.values.filter({ $0.sounding }).min(by: { $0.started < $1.started }) { release(old) }
      k = channels.firstIndex { $0.busy == nil }
    }
    return k
  }

  override func begins(_ f: Finger) -> Bool {
    guard f.note >= 0, let k = takeChannel() else { return false }
    channels[k].busy = f
    f.voice = channels[k].number
    f.bend = bend(f)
    f.cc = slide(f)
    f.press = press(f)
    let ch = f.voice
    // (bend, slide and pressure before the note, as MPE asks: the note starts where the finger is)
    emit?(0xE0 | ch, f.bend & 127, f.bend >> 7)
    emit?(0xB0 | ch, 74, f.cc)
    emit?(0xD0 | ch, f.press, 0)
    emit?(0x90 | ch, f.note, velocity(f))
    return true
  }

  override func moves(_ f: Finger) {
    let b = bend(f), c = slide(f), p = press(f), ch = f.voice
    if b != f.bend { emit?(0xE0 | ch, b & 127, b >> 7); f.bend = b }
    if c != f.cc { emit?(0xB0 | ch, 74, c); f.cc = c }
    if p != f.press { emit?(0xD0 | ch, p, 0); f.press = p }
  }

  override func ends(_ f: Finger) {
    emit?(0x80 | f.voice, f.note, 0)
    guard let k = channels.firstIndex(where: { $0.busy === f }) else { return }
    channels[k].busy = nil
    channels[k].freed = CACurrentMediaTime()
  }
}
