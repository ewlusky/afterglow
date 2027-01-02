// GlowKit – the land of a sound while it is played, for Swift: a thin face on GlowCore's glow_land.h, which says what each of these
// does.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import Foundation
import GlowCore

/// Where a touch goes, and how much of it.
public struct GlowWay: Equatable, Codable {
  /// -1: what the sound itself does with it; else a knob of the sound (ag_engine.h AGK_*).
  public var to: Int
  /// To -1: -1 nothing ... 0 as it was made ... 1 twice as much. Else how far it moves that knob, 0 ... 1.
  public var amount: Double
  public init(to: Int = -1, amount: Double = 0) { (self.to, self.amount) = (to, amount) }
  /// As the sound was made.
  public var plain: Bool { to < 0 && amount == 0 }

  fileprivate var c: glow_way { glow_way(to: Int32(to), amount: Float(amount)) }
}

/// All of it belongs to one thread or one serial queue, never the audio thread's.
public final class GlowLand {
  public static let columns = Int(GLOW_LAND_COLUMNS), octaves = Int(GLOW_LAND_OCTAVES)
  /// The note at its left edge; the right edge is `octaves` higher.
  public static let low = Int(GLOW_LAND_LOW)
  /// The five touches, in the order strike, press, glide, slide, lift.
  public static let touches = 5
  /// How many knobs a sound has (GS_SHAPE).
  static let knobs = 20
  /// A voice in the engine's picture (ipad/core/glue.c g_snap): how many numbers, how many voices, and where they begin.
  private static let voice = 8, voices = 24, voicesAt = 16

  /// How loud it is at every pitch, from the front to the ground 0 ... 1.1; how loud without the touch that adds most there; and
  /// which that is: 0 none, else its place among the five and one.
  public struct Row {
    public var high = [Float](repeating: 0, count: GlowLand.columns)
    public var less = [Float](repeating: 0, count: GlowLand.columns)
    public var who = [UInt8](repeating: 0, count: GlowLand.columns)
    public init() {}
  }

  private let raw: OpaquePointer

  /// nil: the build's copies of the engine are all at work.
  public init?(sampleRate: Double) {
    guard let l = glow_land_open(Float(sampleRate)) else { return nil }
    raw = l
  }
  deinit { glow_land_close(raw) }

  /// One of the engine's own sounds.
  public func play(sound: Int) { _ = glow_land_sound(raw, Int32(sound), nil) }
  /// A sound of a person's own, which is the land's from here on. false: it cannot be played.
  @discardableResult
  func play(raw mine: OpaquePointer) -> Bool { glow_land_sound(raw, -1, mine) != 0 }

  /// Its three knobs, and where its five touches go.
  public func set(knobs: [Double], ways: [GlowWay]) {
    guard knobs.count == 3, ways.count == GlowLand.touches else { return }
    glow_land_knobs(raw, knobs.map { Float($0) }, ways.map { $0.c })
  }

  /// What one player plays now, by the engine's newest picture (GlowStage.look).
  public func follow(_ picture: [Float], track: Int) {
    GlowLand.voices(of: picture) { glow_land_follow(raw, $0, Int32(GlowLand.voices), Int32(track)) }
  }

  /// So many seconds further. -> how high the highest is.
  public func step(_ seconds: Double, into row: inout Row) -> Double {
    Double(glow_land_step(raw, Float(seconds), &row.high, &row.less, &row.who))
  }

  /// The sound before anybody played it, the newest row first.
  public func portrait(rows: Int, perSecond: Double) -> [Row] {
    let n = rows * GlowLand.columns, c = GlowLand.columns
    guard rows > 0 else { return [] }
    var high = [Float](repeating: 0, count: n), less = high, who = [UInt8](repeating: 0, count: n)
    glow_land_portrait(raw, Int32(rows), Float(perSecond), &high, &less, &who)
    return (0..<rows).map { r in
      var row = Row()
      row.high = Array(high[r * c ..< (r + 1) * c])
      row.less = Array(less[r * c ..< (r + 1) * c])
      row.who = Array(who[r * c ..< (r + 1) * c])
      return row
    }
  }

  // MARK: a hand

  private static func voices<T>(of picture: [Float], _ work: (UnsafePointer<Float>) -> T) -> T? {
    guard picture.count >= voicesAt + voices * voice else { return nil }
    return picture.withUnsafeBufferPointer { work($0.baseAddress! + voicesAt) }
  }

  /// What the hand on a track does now: strike, press and lift 0 ... 1, glide in semitones, slide -1 ... 1; and how many notes it holds.
  public static func hand(of picture: [Float], track: Int) -> (touches: [Double], held: Int) {
    var hand = [Float](repeating: 0, count: touches)
    let held = voices(of: picture) { glow_hand_of($0, Int32(voices), Int32(track), &hand) } ?? 0
    return (hand.map { Double($0) }, Int(held))
  }

  /// The notes a track holds, and where their pitch is now.
  public static func held(in picture: [Float], track: Int) -> [(note: Int, pitch: Double)] {
    guard picture.count >= voicesAt + voices * voice else { return [] }
    return (0..<voices).compactMap { v in
      let at = voicesAt + v * voice
      guard Int(picture[at]) == track, picture[at + 1] >= 0, Int(picture[at + 7]) & 1 != 0 else { return nil }
      return (note: Int(picture[at + 1]), pitch: Double(picture[at + 2]))
    }
  }

  /// How far that moves the sound's knobs (GS_SHAPE, in their order).
  public static func adds(_ ways: [GlowWay], hand: [Double]) -> [Float] {
    var add = [Float](repeating: 0, count: knobs)
    guard ways.count == touches, hand.count == touches else { return add }
    glow_ways_add(ways.map { $0.c }, hand.map { Float($0) }, -1, &add)
    return add
  }
}
