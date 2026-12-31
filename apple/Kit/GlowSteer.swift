// GlowKit – Steer for Swift: a pad that moves knobs in place of playing notes.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// A thin face on GlowCore's glow_steer.h, which says how a finger moves the three lanes. One of these is played by a
// Lightpad (GlowMIDI.steer) and by fingers on the glass at once, so both always show the same. For the main thread.

import Dispatch
import Foundation
import GlowCore

public final class GlowSteer {
  /// A finger's place is 0 ... `side` both ways, from the top left, as a Lightpad tells it.
  public static let side = 2000
  /// One for each player's pad, and one for the pads that sit nowhere.
  public static let hands = Int(GLOW_LANE_WAVE_AT - GLOW_LANE_HAND_AT) / 3

  public enum Phase: Int32 { case down = 1, moved, up }

  public struct State: Equatable {
    /// -1 ... 1, -1 ... 1 and 0 ... 1: what is asked of the lanes.
    public var across = 0.0
    public var up = 0.0
    public var press = 0.0
    /// A finger leads: where it is and where it landed, 0 ... 1 from the top left.
    public var on = false
    public var x = 0.5
    public var y = 0.5
    public var x0 = 0.5
    public var y0 = 0.5
    /// What it did stays when it lifts.
    public var hold = false
    /// Nobody is there, and it keeps knobs away from where they stand.
    public var holds: Bool { hold && !on && (across != 0 || up != 0) }
    public init() {}
  }

  private let engine: GlowEngine                     // (it stays open as long as this writes into it)
  let raw: OpaquePointer
  private var timer: DispatchSourceTimer?
  private var touchedAt: UInt32 = 0
  private var told: Int32 = -1
  private let runs: Bool
  /// Something of `state` is another than when this was last called, whoever did it.
  public var onChange: (() -> Void)?

  /// `hand`: 0 ..< `hands`, one of these for each. `runs: false`: whoever made it calls `tick` (a test).
  public init?(engine: GlowEngine, hand: Int, runs: Bool = true) {
    guard let s = glow_steer_new(engine.raw, Int32(hand)) else { return nil }
    self.engine = engine
    self.runs = runs
    raw = s
  }

  deinit {
    timer?.cancel()
    glow_steer_free(raw)
  }

  private func get(_ what: Int) -> Int { Int(glow_steer_get(raw, Int32(what))) }
  private func part(_ what: Int) -> Double { Double(get(what)) / Double(GlowSteer.side) }

  public var state: State {
    var s = State()
    s.across = Double(get(Int(GLOW_STEER_ACROSS))) / 1000
    s.up = Double(get(Int(GLOW_STEER_RISE))) / 1000
    s.press = Double(get(Int(GLOW_STEER_PRESS))) / 1000
    s.on = get(Int(GLOW_STEER_ON)) != 0
    s.x = part(Int(GLOW_STEER_X))
    s.y = part(Int(GLOW_STEER_Y))
    s.x0 = part(Int(GLOW_STEER_X0))
    s.y0 = part(Int(GLOW_STEER_Y0))
    s.hold = hold
    return s
  }

  public var hold: Bool {
    get { get(Int(GLOW_STEER_HOLD)) != 0 }
    set {
      glow_steer_set(raw, Int32(GLOW_STEER_HOLD), newValue ? 1 : 0)
      look()
    }
  }

  /// Where it has knobs, for a Lightpad's lights: the ways that turn one up.
  public struct Sides: OptionSet, Hashable {
    public let rawValue: Int32
    public init(rawValue: Int32) { self.rawValue = rawValue }
    public static let right = Sides(rawValue: Int32(GLOW_STEER_RIGHT)), left = Sides(rawValue: Int32(GLOW_STEER_LEFT)), top = Sides(rawValue: Int32(GLOW_STEER_TOP))
    public static let foot = Sides(rawValue: Int32(GLOW_STEER_FOOT)), deep = Sides(rawValue: Int32(GLOW_STEER_DEEP))
  }
  public var sides: Sides {
    get { Sides(rawValue: glow_steer_get(raw, Int32(GLOW_STEER_SIDES))) }
    set {
      guard newValue != sides else { return }
      glow_steer_set(raw, Int32(GLOW_STEER_SIDES), newValue.rawValue)
      look()
    }
  }

  /// Everything goes back to where it stands, also what `hold` kept.
  public func letGo() {
    glow_steer_let_go(raw)
    look()
  }

  /// A finger on the glass: `id` 0 ... 255 is its own while it is down (a Lightpad's have numbers above), `z` 0 ... 1.
  public func finger(_ phase: Phase, _ id: Int, x: Int, y: Int, z: Double, ms: UInt32 = GlowQuads.nowMs()) {
    glow_steer_touch(raw, Int32(id & 255), phase.rawValue, Int32(x), Int32(y), Int32(min(1, max(0, z)) * 1000), ms)
    touchedAt = ms
    look()
    run()
  }

  public func tick(ms: UInt32 = GlowQuads.nowMs()) {
    glow_steer_tick(raw, ms)
    look()
  }

  /// Tells of a change. (A Lightpad's fingers do not come through here: GlowMIDI looks after each of its turns.)
  func look() {
    let rev = glow_steer_get(raw, Int32(GLOW_STEER_REV))
    guard rev != told else { return }
    told = rev
    onChange?()
  }

  /// The clock runs while a finger of the glass is there and a moment longer: it is gone a little after it lifted.
  private func run() {
    guard runs, timer == nil else { return }
    let t = DispatchSource.makeTimerSource(queue: .main)
    t.schedule(deadline: .now() + .milliseconds(10), repeating: .milliseconds(10), leeway: .milliseconds(2))
    t.setEventHandler { [weak self] in
      guard let self = self else { return }
      let ms = GlowQuads.nowMs()
      self.tick(ms: ms)
      if self.get(Int(GLOW_STEER_ON)) == 0, ms &- self.touchedAt > 300 {
        self.timer?.cancel()
        self.timer = nil
      }
    }
    t.resume()
    timer = t
  }
}
