// GlowKit's tests – a face a module draws itself, as the screens have it (GlowDrawnFace.swift): the example's own code lists its
// face, GlowCore makes the list safe and follows the fingers, and what comes out is what the screens paint and turn.
// Needs the modules built into the core, so it runs on a Mac (the C underneath is tried on Linux: Core/test/agmtest.c, and the
// kit's check runs every drawn face).
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import Foundation
import XCTest
import GlowKit

final class DrawnFaceTests: XCTestCase {
  private func example() throws -> (of: GlowInstrument, face: GlowDrawnFace) {
    let at = URL(fileURLWithPath: #filePath).deletingLastPathComponent().deletingLastPathComponent().deletingLastPathComponent().appendingPathComponent("modules/atelier.eff.example")
    let m = try XCTUnwrap(GlowInstrument(module: try Data(contentsOf: at.appendingPathComponent("module.json")), sounds: try Data(contentsOf: at.appendingPathComponent("sounds.json"))))
    return (m, try XCTUnwrap(GlowDrawnFace(m), "a debug build has the example, and it draws its own face"))
  }
  /// What the example's render would write: how loud it is going in and coming back, how far the newest slice is written, and
  /// 64 slices of what is on its tape.
  private var heard: [Float] {
    var v = [Float](repeating: 0, count: 256)
    (v[0], v[1], v[2]) = (0.6, 0.4, 0.5)
    for n in 0..<64 { v[3 + n] = Float(0.5 + 0.5 * sin(Double(n) / 5)) }
    return v
  }

  func testTheListOfAFrameIsHandedOn() throws {
    let (m, f) = try example(), value = m.sounds[0].knobs
    XCTAssertEqual(f.of, "atelier.eff.example")
    XCTAssertTrue(f.frame(value: value, seen: heard, time: 0, step: 0, calm: false).isEmpty, "no finger: the face turns nothing")
    XCTAssertGreaterThan(f.entries.count, 10)
    XCTAssertEqual(f.faults.bad, 0)
    XCTAssertEqual(f.faults.over, 0)
    // what the screens paint names only what is there
    let d = try XCTUnwrap(m.face?.draws)
    for e in f.entries {
      switch e.what {
      case .picture: XCTAssertTrue(d.pictures.indices.contains(e.id))
      case .words: XCTAssertTrue(d.words.indices.contains(e.id))
      case .value: XCTAssertTrue(m.rows.indices.contains(e.id))
      case .shape, .line, .window: XCTAssertTrue(e.first >= 0 && e.count >= 2 && e.first + e.count <= f.corners.count)
      case .number: XCTAssertTrue(GlowDrawn.units.indices.contains(e.id))
      case .oval: XCTAssertTrue(e.w > 0 && e.h > 0 && e.p.0 >= 0 && e.p.0 < 360 && e.p.1 > e.p.0 && e.p.1 <= e.p.0 + 360)
      case .move, .back: break
      }
    }
    XCTAssertEqual(f.entries.filter { $0.what == .move || $0.what == .window }.count, f.entries.filter { $0.what == .back }.count)
    XCTAssertEqual(Set(f.entries.filter { $0.what == .words }.map { d.words[$0.id] }), ["Time", "Again", "Tone", "Mix", "Tape"])
    // every row of the example can be taken on its face, each handle large enough for a finger and on the face
    XCTAssertEqual(Set(f.handles.flatMap { $0.rows }.map { m.rows[$0].name }), ["Time", "Again", "Tone", "Mix", "Tape"])
    for h in f.handles {
      XCTAssertGreaterThanOrEqual(h.w, 60)
      XCTAssertGreaterThanOrEqual(h.h, 60)
      XCTAssertTrue(h.holds(h.x + h.w / 2, h.y + h.h / 2))
      XCTAssertFalse(h.holds(h.x - 1, h.y))
    }
    XCTAssertEqual(f.handles.filter { $0.steps }.map { $0.rows.map { m.rows[$0].name } }, [["Tape"]])
  }

  func testAFingerTurnsWhatItHolds() throws {
    let (m, f) = try example()
    var value = m.sounds[0].knobs
    f.frame(value: value, seen: heard, time: 0, step: 0, calm: false)
    let time = try XCTUnwrap(m.rows.firstIndex { $0.name == "Time" }), h = try XCTUnwrap(f.handles.first { $0.rows == [time] })
    let x = h.x + h.w / 2, y = h.y + h.h / 2
    XCTAssertFalse(f.down(9, x: 999, y: 1, time: 1), "a finger on nothing is not the face's")
    XCTAssertTrue(f.down(1, x: x, y: y, time: 1))
    XCTAssertFalse(f.down(2, x: x, y: y, time: 1), "what a finger holds, a second one cannot take")
    var turns = 0
    for n in 1...30 {
      f.moved(1, x: x - Double(n) * 6, y: y)
      for t in f.frame(value: value, seen: heard, time: Double(n) / 60, step: 1.0 / 60, calm: false) {
        XCTAssertEqual(t.row, time, "only the row of the handle that is held")
        XCTAssertTrue(t.to >= m.rows[time].min && t.to <= m.rows[time].max)
        value[t.row] = m.rows[t.row].held(t.to)
        turns += 1
      }
    }
    XCTAssertGreaterThan(turns, 20)
    XCTAssertGreaterThan(value[time], m.sounds[0].knobs[time] * 1.5, "the head pulled along the tape: the echo comes later")
    XCTAssertEqual(f.up(1, time: 2, lost: false), .nothing, "a finger that went far has not tapped")
    XCTAssertTrue(f.frame(value: value, seen: heard, time: 1, step: 1.0 / 60, calm: false).isEmpty)
  }

  func testTapsStepAndSendHome() throws {
    let (m, f) = try example(), value = m.sounds[0].knobs
    f.frame(value: value, seen: heard, time: 0, step: 0, calm: false)
    let tape = try XCTUnwrap(m.rows.firstIndex { $0.name == "Tape" }), s = try XCTUnwrap(f.handles.first { $0.steps })
    XCTAssertTrue(f.down(1, x: s.x + s.w / 2, y: s.y + s.h / 2, time: 10))
    XCTAssertEqual(f.up(1, time: 10.1, lost: false), .step(tape))
    XCTAssertEqual(f.stepped(tape, from: 0), 1)
    XCTAssertEqual(f.stepped(tape, from: 1), 0, "past its most it starts again")
    let h = try XCTUnwrap(f.handles.first { !$0.steps }), x = h.x + h.w / 2, y = h.y + h.h / 2
    XCTAssertTrue(f.down(2, x: x, y: y, time: 20))
    XCTAssertEqual(f.up(2, time: 20.1, lost: false), .nothing, "one tap on what does not step")
    XCTAssertTrue(f.down(2, x: x, y: y, time: 20.3))
    XCTAssertEqual(f.up(2, time: 20.4, lost: false), .home(h.rows), "two taps")
    XCTAssertTrue(f.down(3, x: x, y: y, time: 30))
    XCTAssertEqual(f.up(3, time: 30.1, lost: true), .nothing, "a finger that iOS took away asks for nothing")
  }

  /// Before anything has been heard the face is whole; it is told where the song is; and the example lists one of every
  /// kind there is, as the core has made them for the painters.
  func testTheFirstFrameTheSongAndEveryKind() throws {
    let (m, f) = try example(), value = m.sounds[0].knobs
    XCTAssertTrue(f.frame(value: value, seen: [], time: 0, step: 0, calm: false).isEmpty)
    XCTAssertGreaterThan(f.entries.count, 10, "nothing heard yet, and the face is there")
    XCTAssertEqual(f.handles.count, 5, "and so is everything a finger can take")
    XCTAssertEqual(f.faults.bad, 0)
    // how loud it comes in is a number of the face's own, in dB: silence is held at -60
    let loud = f.entries.filter { $0.what == .number }
    XCTAssertEqual(loud.map { GlowDrawn.units[$0.id] }, ["db"])
    XCTAssertEqual(loud.first?.p.0, -60)
    XCTAssertEqual(loud.first.map { GlowInstrument.Row.written($0.p.0, unit: "db") }, "-60 dB")
    XCTAssertEqual(loud.first?.w, 0, "set at a point")
    // the song: the ring round the reel is as far round as the bar of four beats is done, and nothing at its start
    func bar() -> [Double] { f.entries.filter { $0.what == .oval && $0.a > 0 && $0.p.1 - $0.p.0 < 359.99 }.map { $0.p.1 - $0.p.0 } }
    XCTAssertEqual(bar(), [], "no song: no part of the ring, only the ring")
    XCTAssertEqual(f.entries.filter { $0.what == .oval && $0.a > 0 }.count, 1)
    f.frame(value: value, seen: [], song: (true, 120, 1), time: 0.1, step: 0.1, calm: false)
    XCTAssertEqual(bar().count, 1)
    XCTAssertEqual(bar().first ?? 0, 90, accuracy: 0.01)
    XCTAssertEqual(f.entries.first { $0.what == .oval && $0.a > 0 && $0.p.1 - $0.p.0 < 359.99 }?.p.0 ?? 0, 270, accuracy: 0.01, "from the top")
    f.frame(value: value, seen: [], song: (false, 120, 6.5), time: 0.2, step: 0.1, calm: true)
    XCTAssertEqual(bar().first ?? 0, 225, accuracy: 0.01, "less motion asked for, and it still says where the song is")
    // the other kinds
    let scale = f.entries.filter { $0.what == .line && $0.flags.contains(.pairs) }
    XCTAssertEqual(scale.map { $0.count }, [32], "the tape's scale: sixteen strokes, one entry")
    XCTAssertEqual(f.entries.filter { $0.flags.contains(.edge) }.map { $0.what }, [.words, .value])
    let glow = f.entries.filter { $0.what == .oval && $0.a == 0 && $0.flags.contains(.run) }
    XCTAssertEqual(glow.count, 1)
    XCTAssertTrue(glow.first.map { $0.flags.contains(.add) && $0.colour2 & 255 == 0 } ?? false, "the head's glow runs out to nothing at its rim")
  }

  func testWithLessMotionNothingMovesByItself() throws {
    let (m, f) = try example(), value = m.sounds[0].knobs, silent = [Float](repeating: 0, count: 256)
    for n in 0..<120 { f.frame(value: value, seen: silent, time: Double(n) / 60, step: n == 0 ? 0 : 1.0 / 60, calm: true) }
    let was = f.entries.map { [$0.x, $0.y, $0.w, $0.h, $0.a, $0.p.0, $0.p.1] }, corners = f.corners.map { [$0.x, $0.y] }
    f.frame(value: value, seen: silent, time: 5, step: 1.0 / 60, calm: true)
    XCTAssertEqual(f.entries.map { [$0.x, $0.y, $0.w, $0.h, $0.a, $0.p.0, $0.p.1] }, was)
    XCTAssertEqual(f.corners.map { [$0.x, $0.y] }, corners)
  }
}
