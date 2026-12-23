// The look of both apps – an instrument as a face: its sound's picture, lit where the sound is while it plays, and its loop
// round it. What it remembers from one picture to the next, and what is drawn of it.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Nothing of Apple's here: it is stepped and tested on Linux too (KitTests/LookTests.swift).

import Foundation

struct FaceLife {
  /// Its loop, as the player tells it.
  struct Loop: Equatable {
    enum State { case empty, armed, rec, play, dub }
    var state = State.empty
    var bars = 0
    /// How far round it is, 0 ..< 1.
    var place = 0.0
    /// While the first take is laid: so many bars in; how long it will be (0: open).
    var laid = 0.0
    var target = 0
  }

  /// What the engine says of it now.
  struct Now {
    /// The notes that sound, by how loud.
    var amps: [Int: Float] = [:]
    var peak = 0.0
    var loop = Loop()
    /// The loops go round.
    var running = false
    var muted = false
    /// The device's Reduce Motion.
    var calm = false
  }

  /// Its loop as it was heard.
  private(set) var ear = LoopEar()
  /// How far round it is, for a tile of the loop.
  private(set) var place = 0.0
  /// Where in its picture the sound is (SoundPicture.place); nil: silent.
  private(set) var at: Double?
  private(set) var ring = RingLight.State.empty(asks: 0)
  private(set) var levels: [Double] = []
  /// 1 ... 0 after a loop was made.
  private(set) var flash = 0.0

  /// Seconds into the sound since its last note; the loudest since then; the notes that sound.
  private var age = 99.0
  private var top: Float = 0
  private var amps: [Int: Float] = [:]
  private var was = Loop()
  private var moved = false

  /// Its instrument goes to another of its loops. -> what was heard of the one it leaves, to be given back with it.
  mutating func change(to ring: [LoopEar.Step]?) -> [LoopEar.Step] {
    let old = ear.ring
    ear = ring.map { LoopEar(ring: $0) } ?? LoopEar()
    moved = true
    return old
  }

  /// The next moment, `dt` seconds on. `clock`: any clock in seconds, for what pulses. `asked`: seconds since a loop was
  /// made (an empty place asks for the next one). `still`: nothing of it moves; `closed`: its loop was made just now.
  mutating func step(_ n: Now, dt: Double, clock: Double, asked: Double) -> (still: Bool, closed: Bool) {
    var still = true, closed = false
    // the notes: a new one starts the picture again; it waits at "held" while the note is held
    let most = n.amps.values.max() ?? 0
    let fresh = n.amps.contains { note, a in
      let before = amps[note] ?? 0
      return a > 0.02 && a > before * 1.6 + 0.02 && before <= top * 0.5
    }
    if fresh {
      age = 0
      top = most
    }
    amps = n.amps
    top = max(most, top * 0.995)
    let holds = most > 0.35 * top && most > 0.01
    age = holds && age < 1.35 ? min(1.35, age + dt) : holds ? age : age + dt
    at = age < SoundPicture.seconds && !n.muted ? SoundPicture.place(seconds: age) : nil
    if at != nil { still = false }

    // the loop
    let loop = n.loop
    if moved {
      was = loop
      moved = false
    }
    if loop.state != was.state || loop.bars != was.bars {
      if was.state == .rec, loop.bars > 0 {
        // (where the take began in the loop: where it is now, less what was laid)
        let from = loop.place - was.laid / Double(loop.bars)
        ear.close(bars: loop.bars, from: from - from.rounded(.down))
        flash = 1
        closed = true
      } else if was.state == .empty, was.bars == 0, loop.state == .play, loop.bars > 0 {
        flash = 1                                    // (kept: made of what was played before)
        closed = true
      }
      if loop.bars == 0, loop.state == .empty || loop.state == .armed { ear.forget() }
    }
    was = loop
    if flash > 0 {
      flash = max(0, flash - dt / 0.7)
      still = false
    }
    let heard = n.amps.reduce(into: [Int: Double]()) { $0[$1.key] = min(1, sqrt(Double($1.value)) * 1.3) }
    let pulse = 0.5 + 0.5 * sin(clock * 7.7)
    ring = .empty(asks: 0)
    levels = ear.levels
    switch loop.state {
    case .empty:
      if asked < 6 {
        if !n.calm { ring = .empty(asks: 0.5 - 0.5 * cos(asked * 4.2)) }
        still = false
      }
    case .armed:
      ring = .waits(pulse: n.calm ? 0.6 : pulse)
      still = false
    case .rec:
      let round = loop.target > 0 ? loop.target : 4
      ear.lay(bars: loop.laid, peak: n.peak, notes: heard)
      levels = laid(loop).map { $0.level }
      place = (loop.laid / Double(round)).truncatingRemainder(dividingBy: 1)
      ring = .records(at: place, pulse: pulse)
      still = false
    case .play, .dub:
      place = loop.place
      if n.running {
        if !n.muted { ear.hear(place: loop.place, peak: n.peak, notes: heard) }
        let at = n.calm ? (loop.place * 32).rounded(.down) / 32 : loop.place
        ring = loop.state == .dub ? .adds(at: at) : .plays(at: at)
        still = false
      } else {
        ring = .stopped
      }
    }
    return (still, closed)
  }

  /// The take so far, on the ring it will go round (four bars, while nobody knows).
  func laid(_ loop: Loop) -> [LoopEar.Step] { ear.laid(over: loop.target > 0 ? loop.target : 4) }

  /// The face: `radius` is the loop's ring, `picture` the sound's dots, `grain` how finely the ring is told.
  func draw(_ picture: [SoundPicture.Dot], in list: inout LightList, x: Double, y: Double, radius: Double, ink: Ink, muted: Bool, calm: Bool, grain: Int = 1) {
    RingLight.draw(ring, levels: levels, in: &list, x: x, y: y, radius: radius, ink: ink, muted: muted, flash: calm ? 0 : flash, grain: grain)
    if picture.isEmpty {
      list.dot(x, y, 2, ink.faint)
    } else {
      PictureLight.draw(picture, in: &list, x: x, y: y, radius: radius * FaceLife.inside, ink: ink, at: at, muted: muted)
    }
  }
  /// How large the picture is inside its ring.
  static let inside = 30.8 / 39.6
}
