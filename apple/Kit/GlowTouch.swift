// GlowKit – touch layouts for Swift: a square that plays the way the sound asks for.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// A thin face on GlowCore's glow_play.h, which says what each of these does: keys, a harp, a bass neck, ribbons, chord
// columns, a square and drums on the same 15 x 15 cells, with the row that shapes the sound always in the same place.
// For the screens' thread, the main thread. A view gives it fingers and draws the rectangles it answers with:
//
//   let touch = GlowTouch(engine: engine)
//   each picture:  touch.follow(track: selected, hold: ...); draw(touch.picture())
//   each finger:   touch.finger(.down, id, x, y, strike), then .move with its pressure, then .up

import Foundation
import GlowCore

public final class GlowTouch {
  /// The square's side, in cells: a finger's place is 0 ..< 15 both ways, from the top left.
  public static let cells = Int(GLOW_LAY_CELLS)
  /// The most fingers at once: ids 0 ..< 16.
  public static let fingers = Int(GLOW_LAY_FINGERS)
  /// How many layouts there are, and their names (KEYS, HARP ...), in the order of the sounds' categories.
  public static let count = Int(GLOW_MADE_N)
  public static func name(_ layout: Int) -> String { String(cString: glow_play_name(Int32(layout))) }

  public enum Phase: Int32 {
    /// It lands: z is its strike.
    case down = 1
    /// It moves: z is its pressure.
    case move = 2
    /// It lifts: z is its lift, 0 leaves that to the engine.
    case up = 3
  }

  /// A part of the picture, in cells.
  public struct Tile: Equatable {
    public let x: Int, y: Int, width: Int, height: Int
    /// 0xRRGGBB
    public let colour: UInt32
  }

  /// Why a tuning was not taken.
  public enum TuningError: Int32, Error {
    /// The text ends too early.
    case short = -1
    /// A line that should start with a number does not, or the number makes no sense there.
    case number = -2
    /// More notes than fit, or more keys than a layout can count (32) before it repeats.
    case big = -3
    /// The scale cannot repeat.
    case period = -4
    /// The key that sets the pitch has no note.
    case reference = -5
  }

  private let engine: GlowEngine                     // (it stays open as long as this plays it)
  private let raw: OpaquePointer

  /// `source`: whose fingers these are (GlowEngine.midi): the screen's own unless said.
  public init?(engine: GlowEngine, source: Int32 = GlowEngine.screenSource) {
    guard let p = glow_play_new(engine.raw, source) else { return nil }
    self.engine = engine
    raw = p
  }

  deinit { glow_play_free(raw) }

  /// What the square plays and shows: a track, in the layout of its kind of sound or in a chosen one. Call it before the
  /// first touch and once a picture; `hold` is the pedal as the newest snapshot has it (its fifth number), nil when that is
  /// not known. The layout shown.
  @discardableResult
  public func follow(track: Int, layout: Int? = nil, hold: Bool? = nil) -> Int {
    Int(glow_play_follow(raw, Int32(track), Int32(layout ?? -1), hold.map { $0 ? 1 : 0 } ?? -1))
  }

  public func finger(_ phase: Phase, _ id: Int, x: Double, y: Double, z: Double) {
    glow_play_touch(raw, phase.rawValue, Int32(id), Float(x), Float(y), Float(z))
  }

  /// Every finger lets its note go (the app goes away).
  public func letGo() { glow_play_quiet(raw) }

  /// The square as it looks now: each tile is drawn over those before it.
  public func picture() -> [Tile] {
    var r = [glow_lay_rect](repeating: glow_lay_rect(), count: Int(GLOW_LAY_RECTS))
    let n = Int(glow_play_draw(raw, &r, Int32(r.count)))
    return r.prefix(n).map { Tile(x: Int($0.x), y: Int($0.y), width: Int($0.w), height: Int($0.h), colour: $0.rgb) }
  }

  /// A tuning from Scala's files (.scl, and .kbm when there is one). Throws what is wrong with them, and then the tuning is
  /// as it was. Its name, "" when it has none.
  @discardableResult
  public func tune(scl: Data, kbm: Data? = nil) throws -> String {
    var scale = glow_scale(), map = glow_map()
    try check(scl.withUnsafeBytes { glow_scl_read($0.bindMemory(to: CChar.self).baseAddress, Int32($0.count), &scale) })
    if let kbm = kbm {
      try check(kbm.withUnsafeBytes { glow_kbm_read($0.bindMemory(to: CChar.self).baseAddress, Int32($0.count), &map) })
      try check(glow_play_tune(raw, &scale, &map))
    } else {
      try check(glow_play_tune(raw, &scale, nil))
    }
    let name = withUnsafeBytes(of: scale.name) { Array($0.prefix { $0 != 0 }) }
    return String(decoding: name, as: UTF8.self)
  }

  /// `steps` equal steps an octave: 12 is the piano's.
  public func tune(steps: Int) throws {
    guard steps != 12 else { return pianoTuning() }
    var scale = glow_scale()
    try check(glow_scale_equal(Int32(clamping: steps), 1200, &scale))
    try check(glow_play_tune(raw, &scale, nil))
  }

  public func pianoTuning() { _ = glow_play_tune(raw, nil, nil) }

  private func check(_ answer: Int32) throws {
    if answer != 0 { throw TuningError(rawValue: answer) ?? .number }
  }
}

extension GlowEngine {
  /// The scales' numbers (GS_SCALE) in the order a menu shows them: like with like, CHROMATIC last. A scale's number never
  /// changes, so a saved song keeps it; its place in a menu may.
  public var scaleMenu: [Int] {
    let names = glow_names_of(raw).pointee
    return (0 ..< names.g_scale_count()).map { Int(names.g_scale_menu($0)) }
  }
}
