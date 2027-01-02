// GlowKit – a face that a module draws itself, at work: the module's own code lists what is seen in each frame, GlowCore makes that
// list safe and follows the fingers (Core/glow_agm.c over modules/kit/list.h: the code the kit's check and its page use), and this
// hands it to the screens as GlowDrawn's plain values.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// The screens' thread's alone. The module's `draw` never meets its render: of the sound it knows what render wrote for its face
// (`GlowHand.view`), and what it turns goes the way every knob goes (`frame` returns it; the screen turns the row).

import Foundation
import GlowCore

public final class GlowDrawnFace {
  /// Where a finger can take something on the face (60 by 60 of the face's units at least), and the rows that moves.
  public struct Handle: Equatable {
    public let x: Double, y: Double, w: Double, h: Double
    public let rows: [Int]
    /// A tap steps its first row on, as for a switch or a choice.
    public let steps: Bool
    public func holds(_ px: Double, _ py: Double) -> Bool { px >= x && px < x + w && py >= y && py < y + h }
  }
  /// What a finger that went up asks for: nothing more, a row one step on (a tap on a handle that steps), or rows back to
  /// where the sound has them (two taps).
  public enum Asked: Equatable { case nothing, step(Int), home([Int]) }

  /// The module's id.
  public let of: String
  /// The last frame: what to paint, in order, the corners its shapes and lines name, and what a finger can take (the last
  /// lies on top).
  public private(set) var entries: [GlowDrawn.Entry] = []
  public private(set) var corners: [GlowDrawn.Point] = []
  public private(set) var handles: [Handle] = []
  /// What was wrong with the last frame's list: entries that were not good, and entries or corners that did not fit.
  public private(set) var faults = (bad: 0, over: 0)
  private let raw: OpaquePointer
  private var row: [Float]
  private var view = [Float](repeating: 0, count: Int(AGM_VIEW))

  /// Nil: the module draws no face of its own, or is not built into this app.
  public init?(_ i: GlowInstrument) {
    guard let face = i.face, let d = face.draws,
          let n = (0..<glow_agm_count()).first(where: { n in glow_agm_at(n).map { String(cString: $0.pointee.id) } == i.id }),
          let code = glow_agm_face_at(n) else { return nil }
    let rows = i.rows.map { glow_agm_row(def: Float($0.def), min: Float($0.min), max: Float($0.max), log: $0.isLog ? 1 : 0, steps: $0.steps ? 1 : 0) }
    let made = rows.withUnsafeBufferPointer { glow_face_open(code, $0.baseAddress, Int32(rows.count), Int32(d.pictures.count), Int32(d.words.count), Float(face.height)) }
    guard let made else { return nil }
    (raw, of) = (made, i.id)
    row = i.rows.map { Float($0.def) } + [0]          // (one more: a module without rows still gets a place to read)
  }
  deinit { glow_face_close(raw) }

  /// The song as a face is told of it: whether it runs, its beats a minute, and its place in beats.
  public typealias Song = (playing: Bool, tempo: Double, beat: Double)

  /// One frame. value: each row as it stands now. seen: what the module wrote for its face (empty: it has not run yet).
  /// song: as the module's copy heard it last (`GlowHand.song`; nil: none runs). time: seconds since the face came on screen;
  /// step: since the frame before (0 at the first). calm: less motion is asked for. Returns what the face turns, which it can
  /// only while a finger holds the handle of that row.
  @discardableResult
  public func frame(value: [Double], seen: [Float], song: Song? = nil, time: Double, step: Double, calm: Bool) -> [(row: Int, to: Double)] {
    for n in 0..<(row.count - 1) where n < value.count { row[n] = Float(value[n]) }
    for n in view.indices { view[n] = n < seen.count ? seen[n] : 0 }
    var told = glow_song(playing: song?.playing == true ? 1 : 0, tempo: Float(song?.tempo ?? 120), beat: Float(song?.beat ?? 0))
    let count = Int(glow_face_frame(raw, row, view, &told, time, Float(step), calm ? 1 : 0)), list = glow_face_list(raw)
    entries.removeAll(keepingCapacity: true)
    for n in 0..<count {
      let d = list[n]
      guard let what = GlowDrawn.What(rawValue: d.what) else { continue }      // (a handle, a turn, or one that was not good)
      entries.append(GlowDrawn.Entry(what: what, id: Int(d.id), first: Int(d.i), count: Int(d.j), flags: GlowDrawn.Flags(rawValue: d.flags), colour: d.color, colour2: d.color2,
                                     x: Double(d.x), y: Double(d.y), w: Double(d.w), h: Double(d.h), a: Double(d.a), p: (Double(d.p.0), Double(d.p.1), Double(d.p.2), Double(d.p.3))))
    }
    var many: Int32 = 0
    let xy = glow_face_corners(raw, &many)
    corners.removeAll(keepingCapacity: true)
    for n in 0..<Int(many) { corners.append((Double(xy[2 * n]), Double(xy[2 * n + 1]))) }
    handles.removeAll(keepingCapacity: true)
    var box = [Float](repeating: 0, count: 4), rows = [Int32](repeating: -1, count: 2), steps: Int32 = 0, k: Int32 = 0
    while glow_face_handle(raw, k, &box, &rows, &steps) != 0 {
      handles.append(Handle(x: Double(box[0]), y: Double(box[1]), w: Double(box[2]), h: Double(box[3]), rows: rows.filter { $0 >= 0 }.map { Int($0) }, steps: steps != 0))
      k += 1
    }
    var bad: Int32 = 0, over: Int32 = 0
    glow_face_faults(raw, &bad, &over)
    faults = (Int(bad), Int(over))
    var turned: [(row: Int, to: Double)] = [], v: Float = 0, t: Int32 = 0
    while case let r = glow_face_turned(raw, t, &v), r >= 0 {
      turned.append((Int(r), Double(v)))
      t += 1
    }
    return turned
  }

  /// A finger came down at (x, y) of the face, at `time` (any clock, in seconds; `up` is told by the same). `who`: a number of
  /// the screen's own for this finger. True: it took a handle, and is the face's until it goes up.
  public func down(_ who: Int, x: Double, y: Double, time: Double) -> Bool { glow_face_down(raw, Int32(who), Float(x), Float(y), time, row) != 0 }
  public func moved(_ who: Int, x: Double, y: Double) { glow_face_moved(raw, Int32(who), Float(x), Float(y)) }
  /// It went up, or was taken away (`lost`).
  public func up(_ who: Int, time: Double, lost: Bool) -> Asked {
    var rows = [Int32](repeating: -1, count: 2)
    switch glow_face_up(raw, Int32(who), time, lost ? 1 : 0, &rows) {
    case 1: return .step(Int(rows[0]))
    case 2: return .home(rows.filter { $0 >= 0 }.map { Int($0) })
    default: return .nothing
    }
  }
  /// A row of whole numbers one step on, as a tap does it: past its most it starts again at its least.
  public func stepped(_ row: Int, from v: Double) -> Double { Double(glow_face_stepped(raw, Int32(row), Float(v))) }
}
