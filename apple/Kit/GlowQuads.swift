// GlowKit – the chord pad for Swift: one hand plays chords on the keys, the other alters them on a pad's four quadrants.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// A thin face on GlowCore's glow_quads.h, which says what each quadrant does. One of these is played by a Lightpad
// (GlowMIDI.quads) and by fingers on the glass at once, so both always show the same. For the main thread.

import Dispatch
import Foundation
import GlowCore

public final class GlowQuads {
  /// A finger's place is 0 ... `side` both ways, from the top left, as a Lightpad tells it.
  public static let side = 2000
  public static let strings = Int(GLOW_QUADS_STRINGS)

  public enum Phase: Int32 { case down = 1, moved, up }

  /// All a picture of it needs.
  public struct State: Equatable {
    /// 0 none, then clockwise from up (glow_quads.h GLOW_QUADS_COLOUR).
    public var colour = 0
    /// Voices turned over, -3 ... 3; 0 as it is played, 1 a voice an octave down, 2 open.
    public var turn = 0
    public var wide = 0
    /// Chords ring until the next one.
    public var hold = false
    /// The effect: a finger is on it, and where it was last, 0 ... 1 right and up.
    public var effect = false
    public var x = 0.0
    public var y = 0.0
    /// The string plucked last, -1 none yet, and how many were.
    public var string = -1
    public var plucks = 0
    /// A bit for each quadrant that has a finger: colour, shape, strum, effect, hold.
    public var fingers = 0
    public init() {}
  }

  private let engine: GlowEngine                     // (it stays open as long as this plays it)
  let raw: OpaquePointer
  private var timer: DispatchSourceTimer?
  private var touchedAt: UInt32 = 0
  private var told: Int32 = -1
  private let runs: Bool
  /// Something of `state` is another than when this was last called, whoever did it.
  public var onChange: (() -> Void)?

  /// `track`: whose chords; `slot`: the effect of the mix under the fourth quadrant. `runs: false`: whoever made it calls
  /// `tick` (a test).
  public init?(engine: GlowEngine, track: Int, slot: Int, runs: Bool = true) {
    guard let q = glow_quads_new(engine.raw, Int32(track), Int32(slot)) else { return nil }
    self.engine = engine
    self.runs = runs
    raw = q
  }

  deinit {
    timer?.cancel()
    glow_quads_free(raw)
  }

  private func get(_ what: Int) -> Int { Int(glow_quads_get(raw, Int32(what))) }
  private func set(_ what: Int, _ v: Int) {
    glow_quads_set(raw, Int32(what), Int32(v))
    look()
  }

  public var state: State {
    var s = State()
    s.colour = get(Int(GLOW_QUADS_COLOUR))
    s.turn = get(Int(GLOW_QUADS_TURN))
    s.wide = get(Int(GLOW_QUADS_WIDE))
    s.hold = get(Int(GLOW_QUADS_HOLD)) != 0
    s.effect = get(Int(GLOW_QUADS_FX_ON)) != 0
    s.x = Double(get(Int(GLOW_QUADS_FX_X))) / 1000
    s.y = Double(get(Int(GLOW_QUADS_FX_Y))) / 1000
    s.string = get(Int(GLOW_QUADS_STRING))
    s.plucks = get(Int(GLOW_QUADS_PLUCKS))
    s.fingers = get(Int(GLOW_QUADS_FINGERS))
    return s
  }

  public var slot: Int {
    get { get(Int(GLOW_QUADS_SLOT)) }
    set { set(Int(GLOW_QUADS_SLOT), newValue) }
  }
  public var turn: Int {
    get { get(Int(GLOW_QUADS_TURN)) }
    set { set(Int(GLOW_QUADS_TURN), newValue) }
  }
  public var wide: Int {
    get { get(Int(GLOW_QUADS_WIDE)) }
    set { set(Int(GLOW_QUADS_WIDE), newValue) }
  }
  public var hold: Bool {
    get { get(Int(GLOW_QUADS_HOLD)) != 0 }
    set { set(Int(GLOW_QUADS_HOLD), newValue ? 1 : 0) }
  }

  /// A finger on the glass: `id` 0 ... 255 is its own while it is down (a Lightpad's have numbers above), `z` 0 ... 1.
  public func finger(_ phase: Phase, _ id: Int, x: Int, y: Int, z: Double, ms: UInt32 = GlowQuads.nowMs()) {
    glow_quads_touch(raw, Int32(id & 255), phase.rawValue, Int32(x), Int32(y), Int32(min(1, max(0, z)) * 1000), ms)
    touchedAt = ms
    look()
    run()
  }

  public func tick(ms: UInt32 = GlowQuads.nowMs()) {
    glow_quads_tick(raw, ms)
    look()
  }

  /// Tells of a change. (A Lightpad's fingers do not come through here: GlowMIDI looks after each of its turns.)
  func look() {
    let rev = glow_quads_get(raw, Int32(GLOW_QUADS_REV))
    guard rev != told else { return }
    told = rev
    onChange?()
  }

  /// The clock runs while a finger of the glass is there and a moment longer: a colour is let go a little after its finger.
  private func run() {
    guard runs, timer == nil else { return }
    let t = DispatchSource.makeTimerSource(queue: .main)
    t.schedule(deadline: .now() + .milliseconds(10), repeating: .milliseconds(10), leeway: .milliseconds(2))
    t.setEventHandler { [weak self] in
      guard let self = self else { return }
      let ms = GlowQuads.nowMs()
      self.tick(ms: ms)
      if self.get(Int(GLOW_QUADS_FINGERS)) == 0, ms &- self.touchedAt > 300 {
        self.timer?.cancel()
        self.timer = nil
      }
    }
    t.resume()
    timer = t
  }

  /// The clock the Lightpads' drivers count in too (GlowMIDI.nowMs).
  public static func nowMs() -> UInt32 {
    var t = timespec()
    clock_gettime(CLOCK_MONOTONIC, &t)
    return UInt32(truncatingIfNeeded: UInt64(t.tv_sec) * 1000 + UInt64(t.tv_nsec) / 1_000_000)
  }
}
