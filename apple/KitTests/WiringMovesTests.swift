// ATELIER's tests – how the wiring table moves (Atelier/WiringMoves.swift), held to the owner's own sentences (the notes on
// the wiring, 1 January 2027) and to the designer's draft page: the sentence above a test is the one it holds. No screen
// is here: fingers are numbers, a drag is a row of touches with a step of the table after each, and what would be drawn
// is read off the table. The modules are the real ones, read from modules/*/module.json as WiringTests.swift reads them.
// SPDX-License-Identifier: MIT – Copyright (c) 2027 Evan (ewlusky).

import Foundation
import XCTest
@testable import Atelier

final class WiringMovesTests: XCTestCase {
  private typealias Point = Tabletop.Point
  private typealias Event = Tabletop.Event

  // What can stand on the table: the four seats of the stage, under plain names, and every module (read as
  // WiringTests.swift reads them).
  private static let instruments = [
    Wiring.Def(kind: .instrument, type: "pad-left", name: "Left Pad"),
    Wiring.Def(kind: .instrument, type: "keys", name: "Keys"),
    Wiring.Def(kind: .instrument, type: "pad-right", name: "Right Pad"),
    Wiring.Def(kind: .instrument, type: "screen", name: "Screen")
  ]
  private static let seats = instruments.map { $0.type }
  private static let defs: [String: Wiring.Def] = {
    struct Module: Decodable {
      struct Port: Decodable {
        let name: String
        let dir: String
        let kind: String
      }
      let id: String
      let kind: String
      let family: String?
      let name: String
      let ports: [Port]?
    }
    var defs: [String: Wiring.Def] = [:]
    for i in instruments { defs[i.type] = i }
    let modules = URL(fileURLWithPath: #filePath).deletingLastPathComponent().deletingLastPathComponent().deletingLastPathComponent().appendingPathComponent("modules")
    for dir in ((try? FileManager.default.contentsOfDirectory(atPath: modules.path)) ?? []).sorted() {
      guard let data = try? Data(contentsOf: modules.appendingPathComponent(dir).appendingPathComponent("module.json")) else { continue }
      guard let m = try? JSONDecoder().decode(Module.self, from: data) else { continue }
      let type = m.id.split(separator: ".", omittingEmptySubsequences: false).dropFirst(2).joined(separator: ".")
      defs[type] = Wiring.Def(kind: m.kind == "effect" ? .effect : .sound, type: type, name: m.name, gives: (m.ports ?? []).filter { $0.dir == "out" && $0.kind != "sound" }.map { $0.name }, family: m.family)
    }
    return defs
  }()
  private func def(_ type: String) -> Wiring.Def {
    guard let d = WiringMovesTests.defs[type] else {
      XCTFail("no module is called " + type)
      return Wiring.Def(kind: .sound, type: type, name: type)
    }
    return d
  }

  /// A table with the four instruments and eleven modules on it, each by its id; the hand's clock, and where each finger
  /// is on the screen.
  private struct Made {
    var s = Wiring()
    var top = Tabletop()
    var time = 100.0
    var fingers: [Int: Tabletop.Point] = [:]
    var pad = "", keys = "", pad2 = "", screen = ""
    var prism = "", knell = "", tine = "", chops = "", larynx = "", modelDelay = "", chorus = "", filter = "", eq = "", compressor = "", roomReverb = ""
  }
  private static let all: [(String, WritableKeyPath<Made, String>)] = [
    ("pad-left", \.pad), ("keys", \.keys), ("pad-right", \.pad2), ("screen", \.screen),
    ("prism", \.prism), ("knell", \.knell), ("tine", \.tine), ("chops", \.chops), ("larynx", \.larynx), ("model-delay", \.modelDelay),
    ("chorus", \.chorus), ("filter", \.filter), ("eq", \.eq), ("compressor", \.compressor), ("room-reverb", \.roomReverb)
  ]
  /// Where the modules lie in these tests: the sounds in a line, the effects in two under it, Out at the right, and room
  /// between all of them. (The instruments stand where the table puts them: along the top.)
  private func spread(_ t: Made) -> Tabletop.Layout {
    var l = Tabletop.Layout()
    for (i, id) in [t.prism, t.knell, t.tine, t.chops, t.larynx].enumerated() { l.things[id] = Point(x: 130 + 200 * Double(i), y: 300) }
    for (i, id) in [t.chorus, t.filter, t.eq].enumerated() { l.things[id] = Point(x: 300 + 260 * Double(i), y: 560) }
    for (i, id) in [t.modelDelay, t.compressor, t.roomReverb].enumerated() { l.things[id] = Point(x: 300 + 260 * Double(i), y: 720) }
    l.things[Wiring.out] = Point(x: 1200, y: 400)
    return l
  }
  /// The table after `links` were made on it, everything at rest.
  private func table(_ links: (inout Made) -> Void = { _ in }) -> Made {
    var t = Made()
    for (type, at) in WiringMovesTests.all { t[keyPath: at] = t.s.add(def(type)) }
    links(&t)
    t.top.sync(with: t.s, seats: WiringMovesTests.seats)
    t.top.place(spread(t))
    t.top.settle()
    return t
  }

  private let dt = Tabletop.Feel().step
  private func mid(_ t: Made, _ id: String) -> Point { t.top.frame(of: id)?.mid ?? Point(x: .nan, y: .nan) }
  private func corner(_ t: Made, _ id: String, _ k: Int) -> Point { t.top.corners(of: id).indices.contains(k) ? t.top.corners(of: id)[k] : Point(x: .nan, y: .nan) }
  private func rope(_ t: Made, _ id: String?) -> Tabletop.Rope? { t.top.ropes.first { $0.id == id } }
  private func players(_ t: Made) -> [Wiring.Song.Player] { t.s.toSong(seats: WiringMovesTests.seats).players }
  private func near(_ a: Point, _ b: Point, _ within: Double = 1e-6, _ say: String = "", file: StaticString = #filePath, line: UInt = #line) {
    XCTAssertLessThanOrEqual(a.far(from: b), within, "\(a) is not at \(b). " + say, file: file, line: line)
  }
  /// A fiber's two ends are on corners of its two things.
  private func onCorners(_ t: Made, _ r: Tabletop.Rope, file: StaticString = #filePath, line: UInt = #line) {
    guard let first = r.points.first, let last = r.points.last else { return XCTFail("a fiber with no points", file: file, line: line) }
    XCTAssertTrue(t.top.corners(of: r.a).contains { $0.far(from: first) < 1e-9 }, "its first end is on no corner of " + r.a, file: file, line: line)
    XCTAssertTrue(t.top.corners(of: r.b).contains { $0.far(from: last) < 1e-9 }, "its last end is on no corner of " + r.b, file: file, line: line)
  }
  /// A fiber's two ends are on its two things: on their rims, if not on a corner just now (an end that goes to another
  /// corner glides there).
  private func onThings(_ t: Made, _ r: Tabletop.Rope, file: StaticString = #filePath, line: UInt = #line) {
    guard let first = r.points.first, let last = r.points.last else { return XCTFail("a fiber with no points", file: file, line: line) }
    XCTAssertTrue(t.top.frame(of: r.a)?.grown(by: 1e-6).holds(first) == true, "its first end is not on " + r.a, file: file, line: line)
    XCTAssertTrue(t.top.frame(of: r.b)?.grown(by: 1e-6).holds(last) == true, "its last end is not on " + r.b, file: file, line: line)
  }
  /// How far a place is from a line through these points.
  private func off(_ p: Point, _ line: [Point]) -> Double {
    var best = line.first.map { $0.far(from: p) } ?? .infinity
    for i in line.indices.dropFirst() {
      let a = line[i - 1], way = line[i] - a, long = way.x * way.x + way.y * way.y
      let t = long > 0 ? max(0, min(1, ((p.x - a.x) * way.x + (p.y - a.y) * way.y) / long)) : 0
      best = min(best, (a + way * t).far(from: p))
    }
    return best
  }
  /// The place so far along a line through these points: 0 its first, 1 its last.
  private func along(_ line: [Point], _ share: Double) -> Point {
    var pieces: [Double] = []
    for i in line.indices.dropFirst() { pieces.append(line[i].far(from: line[i - 1])) }
    var left = share * pieces.reduce(0, +)
    for (i, piece) in pieces.enumerated() {
      if left <= piece { return line[i] + (line[i + 1] - line[i]) * (piece > 0 ? left / piece : 0) }
      left -= piece
    }
    return line.last ?? Point()
  }
  /// No two bodies lie over each other.
  private func apart(_ t: Made, file: StaticString = #filePath, line: UInt = #line) {
    let b = t.top.bodies
    for i in b.indices { for j in b.indices where j > i { XCTAssertFalse(b[i].frame.grown(by: -0.001).meets(b[j].frame), b[i].id + " lies over " + b[j].id, file: file, line: line) } }
  }

  /// A finger comes down on a place of the table.
  @discardableResult
  private func press(_ t: inout Made, _ finger: Int, _ p: Point) -> Tabletop.Grab {
    let screen = t.top.toScreen(p)
    t.fingers[finger] = screen
    return t.top.down(finger, at: screen, time: t.time, wiring: t.s)
  }
  /// It goes to another place in so many seconds, straight over the screen: a touch and a step of the table at a time.
  @discardableResult
  private func slide(_ t: inout Made, _ finger: Int, to p: Point, in seconds: Double) -> [Event] {
    var events: [Event] = []
    let from = t.fingers[finger] ?? Point(), to = t.top.toScreen(p), n = max(1, Int((seconds / dt).rounded()))
    for k in 1...n {
      let at = from + (to - from) * (Double(k) / Double(n))
      t.time += dt
      events += t.top.moved(finger, at: at, time: t.time, wiring: &t.s)
      events += t.top.step(wiring: &t.s)
      t.fingers[finger] = at
    }
    return events
  }
  /// It goes up where it is.
  @discardableResult
  private func lift(_ t: inout Made, _ finger: Int) -> [Event] {
    let at = t.fingers.removeValue(forKey: finger) ?? Point()
    return t.top.up(finger, at: at, time: t.time, wiring: &t.s)
  }
  /// So many seconds of the table's steps.
  @discardableResult
  private func run(_ t: inout Made, _ seconds: Double) -> [Event] {
    var events: [Event] = []
    for _ in 0..<Int((seconds / dt).rounded()) {
      t.time += dt
      events += t.top.step(wiring: &t.s)
    }
    return events
  }

  // MARK: what stands where

  // "at the top of the surface you have ... the instruments you have available ... They automatically populate on the
  // surface."
  func testTheInstrumentsStandAlongTheTopInTheOrderOfTheirSeats() {
    var s = Wiring(), top = Tabletop()
    // (they come in another order than their seats)
    let screen = s.add(def("screen")), pad2 = s.add(def("pad-right")), keys = s.add(def("keys")), pad = s.add(def("pad-left"))
    top.sync(with: s, seats: WiringMovesTests.seats)
    let frames = [pad, keys, pad2, screen].compactMap { top.frame(of: $0) }, surface = top.feel.surface
    XCTAssertEqual(frames.count, 4)
    XCTAssertEqual(frames.map { $0.x }, frames.map { $0.x }.sorted(), "left to right as the seats are")
    for f in frames {
      XCTAssertEqual(f.y, surface.y + top.feel.edge, accuracy: 1e-9, "along the top")
      XCTAssertTrue(f.x >= surface.x && f.maxX <= surface.maxX, "on the surface")
      XCTAssertEqual(Tabletop.Size(w: f.w, h: f.h), top.feel.instrument)
    }
    // (Out at the right)
    let out = top.frame(of: Wiring.out)
    XCTAssertEqual(out?.maxX ?? 0, surface.maxX - top.feel.edge, accuracy: 1e-9)
    XCTAssertEqual(out?.mid.y ?? 0, surface.mid.y, accuracy: 1e-9)
    // (one that is plugged in later takes its seat's place: nobody moves over for it)
    var late = Wiring(), other = Tabletop()
    let first = late.add(def("screen"))
    other.sync(with: late, seats: WiringMovesTests.seats)
    let before = other.frame(of: first)
    let second = late.add(def("keys"))
    other.sync(with: late, seats: WiringMovesTests.seats)
    XCTAssertEqual(other.frame(of: first), before)
    XCTAssertEqual(other.frame(of: second), top.frame(of: keys))
    // (and one that has no seat comes after the seats' places and before Out: a seat's place is the same with it)
    var more = Wiring(), third = Tabletop()
    let sat = more.add(def("keys")), strange = more.add(Wiring.Def(kind: .instrument, type: "harp", name: "Harp"))
    third.sync(with: more, seats: WiringMovesTests.seats)
    XCTAssertEqual(third.frame(of: sat), top.frame(of: keys))
    let stranger = third.frame(of: strange)
    XCTAssertEqual(stranger?.y, top.frame(of: keys)?.y)
    XCTAssertGreaterThan(stranger?.mid.x ?? 0, top.frame(of: screen)?.mid.x ?? .infinity, "further along than the last seat")
    XCTAssertLessThan(stranger?.maxX ?? .infinity, third.frame(of: Wiring.out)?.x ?? 0, "and not in Out's way")
  }

  // what finds no room in its line goes "along to the right, and then in the next line": a line ends where the edge of
  // the surface begins
  func testWhatFindsNoRoomInALineGoesOnInTheNext() {
    for (wide, inALine) in [(1024.0, 7), (1010.0, 6)] {
      var s = Wiring(), top = Tabletop()
      top.feel.surface = Tabletop.Rect(x: 0, y: 0, w: wide, h: 768)
      let sounds = (0..<9).map { s.add(Wiring.Def(kind: .sound, type: "made-up-\($0)", name: "Sound \($0)")) }
      top.sync(with: s, seats: WiringMovesTests.seats)
      let frames = sounds.compactMap { top.frame(of: $0) }, feel = top.feel, step = feel.sound.w + feel.room
      XCTAssertEqual(frames.count, 9)
      guard frames.count == 9 else { return }
      for (k, f) in frames.enumerated() {
        let line = k / inALine, place = k % inALine
        XCTAssertEqual(f.x, feel.edge + Double(place) * step, accuracy: 1e-9, "\(wide): sound \(k) is the \(place)th in its line")
        XCTAssertEqual(f.y, frames[0].y + Double(line) * (feel.sound.h + feel.room), accuracy: 1e-9, "\(wide): sound \(k) is in line \(line)")
        XCTAssertLessThanOrEqual(f.maxX, wide - feel.edge + 1e-9, "\(wide): the edge stays free")
      }
    }
    // (on 1024 points the seventh just has room: it ends where the edge begins. On 1010 it would stand in the edge.)
  }

  // a surface too narrow for the instruments side by side (an upright iPad has 568 points beside the list): the table
  // is laid on to the right of it, in the same lines, and nothing is pushed into a line of its own. (The page then
  // shows all of it smaller: WiringPlan.seeAll.)
  func testASurfaceTooNarrowForTheInstrumentsIsLaidOnToItsRight() throws {
    var t = Made()
    t.top.feel.surface = Tabletop.Rect(x: 0, y: 0, w: 568, h: 914)
    for (type, at) in WiringMovesTests.all { t[keyPath: at] = t.s.add(def(type)) }
    let plays = [(t.pad, t.prism), (t.keys, t.knell), (t.pad2, t.tine), (t.screen, t.chops)]
    for (instrument, sound) in plays { t.s.connect(instrument, sound) }
    t.s.connect(t.knell, t.chorus)
    t.top.sync(with: t.s, seats: WiringMovesTests.seats)
    let feel = t.top.feel, frames = plays.compactMap { t.top.frame(of: $0.0) }
    XCTAssertEqual(frames.count, 4)
    guard frames.count == 4 else { return }
    XCTAssertGreaterThanOrEqual(frames[0].x, feel.surface.x, "the first begins on the surface")
    for (k, f) in frames.enumerated() {
      XCTAssertEqual(f.y, feel.surface.y + feel.edge, accuracy: 1e-9, "all in the one line along the top")
      if k > 0 { XCTAssertEqual(f.x - frames[k - 1].maxX, feel.room, accuracy: 1e-9, "in the order of their seats, with the room things have between them and no more") }
    }
    XCTAssertGreaterThan(frames[3].maxX, feel.surface.maxX, "(the last is past what the surface has: that is what this is about)")
    // each sound under who plays it, and Out past the last of them, as high as it always stands
    for (instrument, sound) in plays {
      XCTAssertEqual(mid(t, sound).x, mid(t, instrument).x, accuracy: 1e-9)
      XCTAssertEqual(mid(t, sound).y, mid(t, t.prism).y, accuracy: 1e-9)
      XCTAssertGreaterThan(mid(t, sound).y, mid(t, instrument).y)
    }
    let out = try XCTUnwrap(t.top.frame(of: Wiring.out))
    XCTAssertGreaterThanOrEqual(out.x - frames[3].maxX, feel.room - 1e-9)
    XCTAssertEqual(out.mid.y, feel.surface.mid.y, accuracy: 1e-9)
    // what nobody plays and what is linked to nothing comes along the same lines, as far as Out stands and no further
    XCTAssertEqual(mid(t, t.larynx).y, mid(t, t.prism).y, accuracy: 1e-9, "a sound nobody plays is in the line of the sounds")
    for id in [t.modelDelay, t.filter, t.eq, t.compressor, t.roomReverb] { XCTAssertEqual(mid(t, id).y, mid(t, t.chorus).y, accuracy: 1e-9, "an effect in the line of the rows") }
    for b in t.top.bodies { XCTAssertTrue(b.frame.x >= feel.surface.x && b.frame.maxX <= out.maxX + 1e-9, b.id + " is further than Out: \(b.frame)") }
    apart(t)
    run(&t, 1)
    apart(t)
    XCTAssertTrue(t.top.bodies.allSatisfy { $0.speed == Point() }, "and nothing had to be pushed anywhere")
  }

  // a table that comes from a song: everything has a place, a sound under who plays it, and nothing lies over anything
  func testEverythingOnANewTableHasAPlaceOfItsOwn() {
    var t = Made()
    for (type, at) in WiringMovesTests.all { t[keyPath: at] = t.s.add(def(type)) }
    t.s.connect(t.keys, t.knell)
    t.s.connect(t.knell, t.chorus)
    t.s.connect(t.eq, Wiring.out)
    t.top.sync(with: t.s, seats: WiringMovesTests.seats)
    XCTAssertEqual(t.top.bodies.count, 16, "four instruments, five sounds, six effects each in a row of its own, and Out")
    for id in t.s.order { XCTAssertNotNil(t.top.frame(of: id), id + " is on the table") }
    apart(t)
    XCTAssertEqual(mid(t, t.knell).x, mid(t, t.keys).x, accuracy: 1e-9, "a sound stands under the instrument that plays it")
    XCTAssertEqual(mid(t, t.chorus).x, mid(t, t.keys).x, accuracy: 1e-9, "and its row under that")
    XCTAssertGreaterThan(mid(t, t.knell).y, mid(t, t.keys).y)
    XCTAssertGreaterThan(mid(t, t.chorus).y, mid(t, t.knell).y)
    XCTAssertLessThan(t.top.frame(of: t.eq)?.maxX ?? .infinity, t.top.frame(of: Wiring.out)?.x ?? 0, "what works on everything stands just before Out")
    run(&t, 1)
    apart(t)
    XCTAssertTrue(t.top.bodies.allSatisfy { $0.speed == Point() }, "and nothing had to be pushed anywhere")
  }

  // "Then you can drag any module you want onto the screen."
  func testAModuleStandsWhereItWasDropped() {
    var t = table()
    t.top.zoom(by: 0.5, about: Point(x: 300, y: 200))
    let drop = Point(x: 700, y: 510), place = t.top.toTable(drop)
    let one = t.s.add(def("prism"))
    t.top.add(thing: one, at: drop)
    t.top.sync(with: t.s)
    near(mid(t, one), place, 1e-9, "a sound, where the finger let it go")
    XCTAssertEqual(t.s.things[one]?.name, "Prism 2")
    // (an effect: its row of one; and with no call of `sync`, by the next step)
    let two = t.s.add(def("chorus")), there = Point(x: 2000, y: 1500)
    t.top.add(thing: two, at: t.top.toScreen(there))
    run(&t, dt)
    near(mid(t, two), there, 1e-9)
    XCTAssertEqual(t.top.body(of: two)?.things, [two])
    // (dropped right on top of another thing: they do not stay so)
    let three = t.s.add(def("knell"))
    t.top.add(thing: three, at: t.top.toScreen(mid(t, t.tine) + Point(x: 6, y: 0)))
    run(&t, 2)
    apart(t)
    XCTAssertTrue(t.top.bodies.allSatisfy { $0.speed == Point() })
  }

  // bodies and fibers follow the rules: every fiber has a rope, on the effect it names; what is gone goes
  func testEveryFiberHasARopeAndWhatIsGoneGoes() {
    var t = table()
    XCTAssertEqual(t.top.ropes.count, 0)
    // (linked by the rules, with no finger: the next step sees it)
    t.s.connect(t.pad, t.prism)
    let held = t.s.connect(t.prism, t.chorus).yes?.fiber
    t.s.insert(t.filter, into: t.s.row(of: t.chorus)?.id ?? "", at: 0)
    t.s.connect(t.keys, t.chorus)   // Keys steer Chorus
    run(&t, dt)
    XCTAssertEqual(t.top.ropes.map { $0.id }, t.s.fibers().map { $0.id })
    for (r, f) in zip(t.top.ropes, t.s.fibers()) {
      XCTAssertEqual([r.a, r.b], [f.a, f.b])
      XCTAssertEqual(r.kind, f.kind)
      onCorners(t, r)
    }
    // (the row's fiber ends on Chorus, which it names, not on Filter, which stands first)
    XCTAssertEqual(rope(t, held)?.b, t.chorus)
    XCTAssertEqual(t.top.body(of: t.chorus)?.things, [t.filter, t.chorus])
    XCTAssertTrue(t.top.corners(of: t.filter).allSatisfy { $0.far(from: rope(t, held)?.points.last ?? Point()) > 1 })
    // a fiber is pulled out: its rope is gone, and whips back into the corner it came from
    t.s.cut(held ?? "")
    run(&t, dt)
    XCTAssertNil(rope(t, held))
    XCTAssertEqual(t.top.ropes.map { $0.id }, t.s.fibers().map { $0.id })
    XCTAssertEqual(t.top.loose.map { $0.from }, [t.prism])
    XCTAssertNil(t.top.pulled, "no finger has it")
    run(&t, t.top.feel.reel + 0.05)
    XCTAssertEqual(t.top.loose.count, 0)
    // a thing is put away: its body and its fibers go with it
    t.s.remove(t.keys)
    t.s.remove(t.filter)
    run(&t, dt)
    XCTAssertNil(t.top.frame(of: t.keys))
    XCTAssertNil(t.top.frame(of: t.filter))
    XCTAssertEqual(t.top.body(of: t.chorus)?.things, [t.chorus])
    XCTAssertEqual(t.top.ropes.map { $0.id }, t.s.fibers().map { $0.id })
    XCTAssertEqual(t.top.ropes.count, 1)
    XCTAssertEqual(t.top.bodies.count, 14)
  }

  // MARK: a fiber

  // "If you drag your finger from any corner of an object a link fiber comes out and you can then drag it to one of the
  // other objects."
  func testAFiberComesOutOfAnyCornerAndSaysWhatItWouldMean() {
    for k in 0..<4 {
      var t = table()
      let from = corner(t, t.pad, k)
      XCTAssertEqual(press(&t, 1, from + Point(x: k % 2 == 0 ? 5 : -5, y: k < 2 ? 5 : -5)), .corner(thing: t.pad, corner: k))
      XCTAssertEqual(t.top.pulled?.from, t.pad)
      XCTAssertEqual(t.top.pulled?.corner, k)
      // over the empty table it is between its corner and the finger, and nothing is said
      let empty = Point(x: 256, y: 190)
      slide(&t, 1, to: empty, in: 0.25)
      near(t.top.pulled?.points.first ?? Point(), corner(t, t.pad, k), 1e-9)
      near(t.top.pulled?.points.last ?? Point(), empty, 1e-9)
      XCTAssertNil(t.top.pulled?.over)
      XCTAssertNil(t.top.pulled?.verdict)
      // over a thing it may be linked to: the rules' own words, and its end is on that thing's nearest corner
      slide(&t, 1, to: mid(t, t.prism) + Point(x: 30, y: -30), in: 0.25)
      XCTAssertEqual(t.top.pulled?.over, t.prism)
      XCTAssertEqual(t.top.pulled?.verdict, t.s.verdict(t.pad, t.prism))
      XCTAssertEqual(t.top.pulled?.verdict?.yes?.say, "Left Pad plays Prism")
      near(t.top.pulled?.points.last ?? Point(), corner(t, t.prism, 1), 1e-9)
      // over one it may not: why not, and its end stays with the finger
      slide(&t, 1, to: mid(t, t.keys), in: 0.25)
      XCTAssertEqual(t.top.pulled?.over, t.keys)
      XCTAssertEqual(t.top.pulled?.verdict?.yes?.does, .steers)
      slide(&t, 1, to: mid(t, Wiring.out), in: 0.4)
      XCTAssertEqual(t.top.pulled?.verdict?.no?.why, "Left Pad needs a sound to play. Link it to one.")
      near(t.top.pulled?.points.last ?? Point(), mid(t, Wiring.out), 1e-9)
      XCTAssertEqual(t.s.links.count, 0, "and nothing is linked while it is only held there")
    }
    // (a finger a little beside a thing is over it too, as near as `feel.reach`; farther off it is over nothing)
    var t = table()
    let rim = Point(x: t.top.frame(of: t.prism)?.maxX ?? 0, y: mid(t, t.prism).y), reach = t.top.feel.reach
    press(&t, 1, corner(t, t.pad, 3))
    slide(&t, 1, to: rim + Point(x: reach - 4, y: 0), in: 0.25)
    XCTAssertEqual(t.top.pulled?.over, t.prism)
    slide(&t, 1, to: rim + Point(x: reach + 4, y: 0), in: 0.05)
    XCTAssertNil(t.top.pulled?.over)
    slide(&t, 1, to: rim + Point(x: reach - 4, y: 0), in: 0.05)
    guard case .linked? = lift(&t, 1).first else { return XCTFail("let go beside it, it was not linked") }
    XCTAssertEqual(t.s.links.count, 1)
    // (a thing that comes under a fiber held still is found too, with no move of the finger)
    var u = table()
    let empty = Point(x: 256, y: 190)
    press(&u, 1, corner(u, u.pad, 3))
    slide(&u, 1, to: empty, in: 0.25)
    XCTAssertNil(u.top.pulled?.over)
    u.top.add(thing: u.prism, at: u.top.toScreen(empty))
    run(&u, dt)
    XCTAssertEqual(u.top.pulled?.over, u.prism)
    XCTAssertEqual(u.top.pulled?.verdict?.yes?.say, "Left Pad plays Prism")
  }

  // "If you drag it to the corner of another object it can link to then it connects and a light starts from it, down the
  // fiber, and then the whole fiber pulses once it's connected." And: "with a little animation of the connection cord
  // filling up with light to complete the connection."
  func testAFiberSetOnAThingItMayLinkToLinksAndFillsWithLightAndPulsesOnce() {
    var t = table()
    press(&t, 1, corner(t, t.pad, 3))
    slide(&t, 1, to: corner(t, t.prism, 1) + Point(x: -6, y: 8), in: 0.3)
    near(t.top.pulled?.points.last ?? Point(), corner(t, t.prism, 1), 1e-9, "over a thing it may link to, its end is on the corner")
    let events = lift(&t, 1)
    // it is linked, and the event has the rules' verdict and the fiber that stays
    XCTAssertEqual(t.s.links.count, 1)
    let id = t.s.links.first?.id
    guard events.count == 1, case .linked(let from, let to, let yes, let fiber) = events[0] else { return XCTFail("\(events)") }
    XCTAssertEqual([from, to], [t.pad, t.prism])
    XCTAssertEqual(fiber, id)
    XCTAssertEqual(yes.does, .plays)
    XCTAssertEqual(yes.say, "Left Pad plays Prism")
    XCTAssertEqual(yes.fiber, id)
    XCTAssertEqual(players(t)[0].sounds, ["prism"])
    XCTAssertNil(t.top.pulled, "the fiber in the hand is the fiber between the two now")
    XCTAssertEqual(t.top.loose.count, 0)
    guard let made = rope(t, id) else { return XCTFail("no rope") }
    XCTAssertEqual([made.a, made.b], [t.pad, t.prism])
    onCorners(t, made)
    near(made.points.first ?? Point(), corner(t, t.pad, 3), 1e-9, "on the corner it came out of")
    near(made.points.last ?? Point(), corner(t, t.prism, 1), 1e-9, "and on the one it was set on")
    XCTAssertEqual(made.lit, 0)
    XCTAssertEqual(made.pulse, 0)
    near(made.head, corner(t, t.prism, 1), 1e-9, "the light starts where the fiber was set down")
    XCTAssertTrue(made.back)
    // the light runs down the fiber to the corner it came out of, as fast as `feel` says
    let takes = made.rest / t.top.feel.lightSpeed
    XCTAssertGreaterThan(takes, 0.1)
    var steps = 0, lit = 0.0, arrived = 0
    while (rope(t, id)?.lit ?? 1) < 1 && steps < 1000 {
      arrived += run(&t, dt).filter { $0 == .arrived(fiber: id ?? "") }.count
      steps += 1
      guard let r = rope(t, id) else { return XCTFail("the rope is gone") }
      XCTAssertGreaterThan(r.lit, lit, "it only runs on")
      lit = r.lit
      // (its head is so far down the fiber, from where it was set down)
      near(r.head, along(r.points.reversed(), r.lit), 1e-9)
      if r.lit < 1 { XCTAssertEqual(r.pulse, 0, "no pulse before it has arrived") }
      onCorners(t, r)
    }
    XCTAssertEqual(Double(steps) * dt, takes, accuracy: 1.5 * dt)
    XCTAssertEqual(arrived, 1, "and it says when it is there")
    near(rope(t, id)?.head ?? Point(), corner(t, t.pad, 3), 1e-9, "the light ends in the corner the fiber came out of")
    // then the whole fiber pulses, once
    XCTAssertEqual(rope(t, id)?.pulse, 1)
    var pulse = 1.0, fell = 0
    while (rope(t, id)?.pulse ?? 0) > 0 && fell < 1000 {
      XCTAssertEqual(run(&t, dt), [])
      fell += 1
      let now = rope(t, id)?.pulse ?? 0
      XCTAssertLessThan(now, pulse, "it only falls")
      pulse = now
      XCTAssertEqual(rope(t, id)?.lit, 1)
    }
    XCTAssertEqual(Double(fell) * dt, t.top.feel.pulse, accuracy: 1.5 * dt)
    XCTAssertEqual(run(&t, 3), [], "and no second time")
    XCTAssertEqual(rope(t, id)?.pulse, 0)
    XCTAssertEqual(rope(t, id)?.lit, 1)
  }

  // "a light starts from it": from where the fiber was set down, whichever of the two things that is. And if whoever
  // draws the table wants it the way the sound goes (from the fiber's `a`), `feel` can say so.
  func testTheLightStartsWhereTheFiberWasSetDownWhicheverWayItWasPulled() {
    var t = table()
    t.top.feel.lightFromTheHand = false
    // ("or vice versa": pulled from the sound to the instrument)
    press(&t, 1, corner(t, t.prism, 0))
    slide(&t, 1, to: corner(t, t.pad, 2), in: 0.3)
    let events = lift(&t, 1)
    guard case .linked(_, _, let yes, let id)? = events.first else { return XCTFail("\(events)") }
    XCTAssertEqual(yes.does, .plays)
    XCTAssertEqual(t.s.fibers().first.map { [$0.a, $0.b] }, [t.pad, t.prism])
    guard let made = rope(t, id) else { return XCTFail("no rope") }
    XCTAssertEqual([made.a, made.b], [t.pad, t.prism])
    onCorners(t, made)
    near(made.points.first ?? Point(), corner(t, t.pad, 2), 1e-9)
    XCTAssertFalse(made.back)
    near(made.head, corner(t, t.pad, 2), 1e-9, "the way the sound goes, the light starts at the instrument")
    run(&t, 3 * dt)
    let r = rope(t, id)
    XCTAssertTrue((r?.lit ?? 0) > 0 && (r?.lit ?? 1) < 0.5)
    XCTAssertLessThan(r?.head.far(from: corner(t, t.pad, 2)) ?? .infinity, r?.head.far(from: corner(t, t.prism, 0)) ?? 0, "and is still nearer to it")
    run(&t, 1)
    near(rope(t, id)?.head ?? Point(), corner(t, t.prism, 0), 1e-9)

    // as the table comes, it starts at the end the hand let go of, whichever that is
    for back in [false, true] {
      var u = table()
      XCTAssertTrue(u.top.feel.lightFromTheHand)
      let (from, to) = back ? (u.prism, u.pad) : (u.pad, u.prism)
      press(&u, 1, corner(u, from, back ? 0 : 2))
      slide(&u, 1, to: corner(u, to, back ? 2 : 0), in: 0.3)
      guard case .linked(_, _, _, let id)? = lift(&u, 1).first, let made = rope(u, id) else { return XCTFail("not linked") }
      XCTAssertEqual([made.a, made.b], [u.pad, u.prism])
      XCTAssertEqual(made.back, !back, "set down on `b`, it runs back to `a`")
      near(made.head, corner(u, to, back ? 2 : 0), 1e-9, "the light starts where it was set down")
      run(&u, 1)
      near(rope(u, id)?.head ?? Point(), corner(u, from, back ? 0 : 2), 1e-9, "and ends in the corner it came out of")
      XCTAssertEqual(rope(u, id)?.lit, 1)
    }

    // a fiber the rules read the other way after a later link (a sound on a row that an instrument then takes: out of
    // the row, into the sound) is the same fiber still: it lies as it lay, and its light goes on from where it was
    var v = table()
    v.top.feel.lightFromTheHand = false
    press(&v, 1, corner(v, v.prism, 3))
    slide(&v, 1, to: corner(v, v.chorus, 0), in: 0.2)
    guard case .linked(_, _, _, let first)? = lift(&v, 1).first, let one = rope(v, first) else { return XCTFail("not linked") }
    XCTAssertEqual([one.a, one.b], [v.prism, v.chorus])
    run(&v, 3 * dt)
    let head = rope(v, first)?.head ?? Point(), lay = rope(v, first)?.points ?? []
    XCTAssertGreaterThan(head.far(from: corner(v, v.prism, 3)), 5)
    v.s.connect(v.pad, v.chorus)
    XCTAssertEqual(v.s.fibers().first { $0.id == first }.map { [$0.a, $0.b] }, [v.chorus, v.prism], "the rules turned it")
    v.top.sync(with: v.s)
    guard let turned = rope(v, first) else { return XCTFail("the fiber is gone") }
    XCTAssertEqual([turned.a, turned.b], [v.chorus, v.prism])
    XCTAssertEqual(turned.points, lay.reversed())
    XCTAssertEqual([turned.ca, turned.cb], [0, 3], "and ends on the corners it ended on")
    near(turned.head, head, 1e-9, "the light is where it was")
    run(&v, dt)
    if let r = rope(v, first) { onThings(v, r) }
    XCTAssertGreaterThan(rope(v, first)?.head.far(from: corner(v, v.prism, 3)) ?? 0, head.far(from: corner(v, v.prism, 3)), "and goes on the way it went")
    run(&v, 1)
    XCTAssertEqual(rope(v, first)?.lit, 1)
    near(rope(v, first)?.head ?? Point(), corner(v, v.chorus, 0), 1e-9)
  }

  // "If you drag it to something that it can't connect to or to nothing it just whips around as it reels back in."
  func testAFiberLetGoOverNothingReelsBackIn() {
    var t = table()
    let before = t.s, home = corner(t, t.pad, 3)
    press(&t, 1, home)
    slide(&t, 1, to: Point(x: 256, y: 190), in: 0.25)
    XCTAssertEqual(lift(&t, 1), [.letGo(from: t.pad)])
    XCTAssertTrue(t.s == before, "nothing of the rules changed")
    XCTAssertNil(t.top.pulled)
    XCTAssertEqual(t.top.loose.count, 1, "it is on its way back")
    XCTAssertEqual(t.top.ropes.count, 0)
    // it is reeled in: its corner holds it, it gets shorter, and after `feel.reel` it is gone
    let reel = t.top.feel.reel
    var long = Double.infinity, far = 0.0
    for _ in 0..<Int((reel / dt).rounded()) - 6 {
      XCTAssertEqual(run(&t, dt), [])
      guard let l = t.top.loose.first else { return XCTFail("gone too soon, at \(t.top.clock)") }
      near(l.points.first ?? Point(), home, 1e-9)
      far = (l.points.last ?? Point()).far(from: home)
      long = l.length
    }
    XCTAssertLessThan(long, 40, "nearly all of it is in")
    XCTAssertLessThan(far, 40)
    run(&t, 12 * dt)
    XCTAssertEqual(t.top.loose.count, 0, "gone by feel.reel and a little")
    XCTAssertTrue(t.s == before)
    XCTAssertEqual(t.top.ropes.count, 0)
    // (brought back over the thing it came out of, it is over nothing: a thing is not linked to itself)
    press(&t, 1, home)
    slide(&t, 1, to: Point(x: 256, y: 190), in: 0.1)
    slide(&t, 1, to: mid(t, t.pad), in: 0.1)
    XCTAssertNil(t.top.pulled?.over)
    XCTAssertNil(t.top.pulled?.verdict)
    XCTAssertEqual(lift(&t, 1), [.letGo(from: t.pad)])
    XCTAssertTrue(t.s == before)
    // (and a finger that only touched a corner pulled nothing out)
    press(&t, 1, home)
    XCTAssertEqual(lift(&t, 1), [.tapped(.corner(thing: t.pad, corner: 3))])
    run(&t, 1)
    XCTAssertEqual(t.top.loose.count, 0)
    // (a table that is brought to rest has none on its way back)
    press(&t, 1, home)
    slide(&t, 1, to: Point(x: 256, y: 190), in: 0.1)
    lift(&t, 1)
    XCTAssertEqual(t.top.loose.count, 1)
    t.top.settle()
    XCTAssertEqual(t.top.loose.count, 0)
  }

  // "... it just whips around": it keeps the speed the finger had
  func testAFiberLetGoKeepsTheSpeedTheFingerHad() {
    func thrown(_ speed: Double, zoom: Double = 1) -> (swept: Double, most: Double, first: Double) {
      var t = table()
      // (seen from nearer, with a finger that is as much wider: all is the same on the table then)
      t.top.zoom(by: zoom, about: Point(x: 40, y: 70))
      t.top.feel.reach *= zoom
      t.top.feel.slop *= zoom
      press(&t, 1, corner(t, t.keys, 3))
      slide(&t, 1, to: Point(x: 520 + speed * 0.1, y: 186), in: 0.3)
      // (the finger comes back to the left at that speed, under the corner the fiber hangs from, and lets go as it goes:
      // a fiber that is slack can go on, one that is pulled tight could only swing)
      if speed > 0 { slide(&t, 1, to: Point(x: 520, y: 186), in: 0.1) } else { run(&t, 0.1) }
      let at = t.top.pulled?.points.last ?? Point()
      near(at, Point(x: 520, y: 186), 1e-9)
      XCTAssertEqual(lift(&t, 1), [.letGo(from: t.keys)])
      var swept = 0.0, most = 0.0, was = at, first = 0.0
      for k in 0..<12 {
        run(&t, dt)
        let now = t.top.loose.first?.points.last ?? was
        swept += now.far(from: was)
        most = max(most, at.x - now.x)
        if k == 0 { first = at.x - now.x }
        was = now
      }
      return (swept, most, first)
    }
    let still = thrown(0), fast = thrown(1200)
    XCTAssertEqual(fast.first, 1200 * dt, accuracy: 1.5, "in the very next step its end goes as far as the finger would have")
    XCTAssertEqual(fast.most, 1200 * 12 * dt, accuracy: 30, "its end goes on the way the finger went, as fast as it went")
    XCTAssertLessThan(still.most, 30, "one let go from a still finger does not")
    XCTAssertGreaterThan(fast.swept, still.swept + 60)
    XCTAssertGreaterThan(still.swept, 2, "but it does not hang dead either: it is flicked a little as it goes in")
    // (the finger's speed is its speed over the table: seen from nearer, it is as fast when it crosses as much of it)
    XCTAssertEqual(thrown(1200, zoom: 2).first, fast.first, accuracy: 1e-6)
  }

  // "If you drag it to something that it can't connect to ..."
  func testAFiberTheRulesRefuseReelsBackInAndSaysWhy() {
    var t = table { t in t.s.connect(t.pad, t.prism) }
    let before = t.s, ropes = t.top.ropes
    press(&t, 1, corner(t, t.prism, 3))
    slide(&t, 1, to: mid(t, Wiring.out), in: 0.5)
    XCTAssertEqual(t.top.pulled?.verdict?.ok, false)
    let events = lift(&t, 1)
    guard events.count == 1, case .refused(let from, let to, let no) = events[0] else { return XCTFail("\(events)") }
    XCTAssertEqual([from, to], [t.prism, Wiring.out])
    XCTAssertEqual(no.why, "Prism already reaches Out.")
    XCTAssertEqual(no.mood, .already)
    XCTAssertTrue(t.s == before, "the rules are as they were")
    XCTAssertEqual(t.top.ropes.map { $0.id }, ropes.map { $0.id })
    XCTAssertEqual(t.top.loose.count, 1)
    XCTAssertGreaterThan(t.top.loose.first?.length ?? 0, 500, "all of it is still out as it is let go")
    run(&t, t.top.feel.reel + 0.05)
    XCTAssertEqual(t.top.loose.count, 0, "and after feel.reel it is in")
    XCTAssertTrue(t.s == before)
    // (another that the rules refuse outright)
    press(&t, 1, corner(t, t.keys, 2))
    slide(&t, 1, to: mid(t, Wiring.out), in: 0.5)
    guard case .refused(_, _, let why)? = lift(&t, 1).first else { return XCTFail("not refused") }
    XCTAssertEqual(why, Wiring.Verdict.No(why: "Keys needs a sound to play. Link it to one.", mood: .no))
    XCTAssertTrue(t.s == before)
  }

  // a touch that the system took away links nothing, though the fiber was over a thing it could be linked to
  func testATouchTakenAwayLinksNothing() {
    var t = table()
    let before = t.s
    press(&t, 1, corner(t, t.pad, 3))
    slide(&t, 1, to: mid(t, t.prism), in: 0.3)
    XCTAssertEqual(t.top.pulled?.verdict?.ok, true)
    t.top.cancel(1)
    XCTAssertNil(t.top.pulled)
    run(&t, t.top.feel.reel + 0.05)
    XCTAssertEqual(t.top.loose.count, 0)
    XCTAssertTrue(t.s == before)
    // (and a thing in the hand is let go where it is)
    press(&t, 2, mid(t, t.knell))
    slide(&t, 2, to: mid(t, t.knell) + Point(x: 0, y: 80), in: 0.3)
    XCTAssertEqual(t.top.body(of: t.knell)?.held, true)
    t.top.cancel(2)
    XCTAssertEqual(t.top.body(of: t.knell)?.held, false)
    XCTAssertEqual(t.top.up(2, at: Point(), time: t.time, wiring: &t.s), [], "a finger that is not down does nothing")
  }

  // a finger on a fiber takes the fiber: which one is said, so that it can be cut; moved across it, it is plucked
  func testAFingerOnAFiberTakesItAndPlucksIt() {
    var t = table { t in t.s.connect(t.pad, t.prism) }
    guard let r = t.top.ropes.first else { return XCTFail("no rope") }
    let at = r.points[r.points.count / 2]
    XCTAssertEqual(press(&t, 1, at + Point(x: 4, y: 0)), .fiber(r.id))
    XCTAssertEqual(lift(&t, 1), [.tapped(.fiber(r.id))])
    XCTAssertEqual(press(&t, 1, at + Point(x: 40, y: 0)), .table, "farther off it is the table")
    lift(&t, 1)
    press(&t, 1, at + Point(x: 4, y: 0))
    slide(&t, 1, to: at + Point(x: -60, y: 0), in: 0.1)
    XCTAssertGreaterThan((rope(t, r.id)?.points[r.points.count / 2] ?? at).far(from: at), 5, "it gives way to the finger")
    XCTAssertEqual(lift(&t, 1), [])
    run(&t, 3)
    guard let after = rope(t, r.id) else { return XCTFail("the fiber is gone") }
    onCorners(t, after)
    XCTAssertEqual(after.length, after.rest, accuracy: after.rest * 0.01)
    XCTAssertEqual(t.s.links.count, 1)
    // (zoomed out, a finger is still as wide: the same touch on the screen takes it)
    t.top.zoom(by: 0.5, about: Point())
    let far = rope(t, r.id)?.points[r.points.count / 2] ?? Point()
    XCTAssertEqual(t.top.down(3, at: t.top.toScreen(far) + Point(x: 10, y: 0), time: t.time, wiring: t.s), .fiber(r.id))
    // a thing that lies under a fiber is taken, not the fiber over it
    var u = table { t in t.s.connect(t.pad, t.prism) }
    guard let over = u.top.ropes.first else { return XCTFail("no rope") }
    var l = u.top.layout
    l.things[u.knell] = ((over.points.first ?? Point()) + (over.points.last ?? Point())) * 0.5
    u.top.place(l)
    XCTAssertLessThan(off(mid(u, u.knell), u.top.ropes.first?.points ?? []), 1, "the fiber runs over its middle")
    XCTAssertEqual(press(&u, 1, mid(u, u.knell)), .thing(u.knell))
  }

  // the light goes down the fiber as it hangs, not straight from end to end
  func testTheLightsHeadIsOnTheFiber() {
    var t = table()
    t.top.feel.lightSpeed = 100
    t.top.feel.slack = 1.5
    press(&t, 1, corner(t, t.pad, 3))
    slide(&t, 1, to: corner(t, t.prism, 1), in: 0.3)
    guard case .linked(_, _, _, let id)? = lift(&t, 1).first else { return XCTFail("not linked") }
    var seen = 0
    for _ in 0..<12 {
      run(&t, 0.1)
      guard let r = rope(t, id), let first = r.points.first, let last = r.points.last, r.lit < 1 else { break }
      seen += 1
      XCTAssertLessThan(off(r.head, r.points), 1e-9, "its head is on the fiber")
      if seen == 8 {
        let straight = last + (first - last) * r.lit
        XCTAssertGreaterThan(r.head.far(from: straight), 3, "and the fiber hangs by now: that is not the straight way")
      }
    }
    XCTAssertGreaterThanOrEqual(seen, 8, "the light was still on its way")
  }

  // "... and the fibers are kinda wiggly": a fiber is a little longer than the way between its ends, and hangs down the
  // screen between them
  func testAFiberIsALittleLongerThanItsWayAndHangs() {
    var t = table { t in t.s.connect(t.prism, t.chorus) }
    var l = t.top.layout
    l.things[t.prism] = Point(x: 2000, y: 2000)
    l.things[t.chorus] = Point(x: 2400, y: 2000)
    t.top.place(l)
    t.top.settle()
    guard let r = t.top.ropes.first, let a = r.points.first, let b = r.points.last else { return XCTFail("no rope") }
    onCorners(t, r)
    let way = a.far(from: b), feel = t.top.feel
    XCTAssertEqual(r.points.count, feel.fiberPoints)
    XCTAssertEqual(r.rest, way * feel.slack, accuracy: 1e-9)
    XCTAssertEqual(r.length, r.rest, accuracy: r.rest * 0.02)
    let middle = r.points[r.points.count / 2]
    XCTAssertGreaterThan(middle.y - (a.y + b.y) / 2, way * 0.1, "its middle hangs under the straight way")
    for p in r.points.dropFirst().dropLast() { XCTAssertGreaterThan(p.y, min(a.y, b.y)) }
    // (and it hangs still: settled is settled)
    run(&t, 0.5)
    near(t.top.ropes.first?.points[r.points.count / 2] ?? Point(), middle, 1.0)
    // (it is `feel.sag` that pulls it there: with none it does not hang)
    var u = table { t in t.s.connect(t.prism, t.chorus) }
    u.top.feel.sag = 0
    u.top.place(l)
    u.top.settle()
    guard let flat = u.top.ropes.first, let c = flat.points.first, let d = flat.points.last else { return XCTFail("no rope") }
    XCTAssertLessThan(abs(flat.points[flat.points.count / 2].y - (c.y + d.y) / 2), way * 0.05)
  }

  // MARK: dragging

  // "You can drag each object around and it kinda pulls and stretches the connected cords but doesn't break the
  // connection."
  func testADraggedThingStretchesItsFibersAndKeepsItsLinks() {
    var t = table { t in
      t.s.connect(t.pad, t.prism)
      t.s.connect(t.prism, t.chorus)
    }
    let links = t.s.links, start = mid(t, t.prism)
    XCTAssertEqual(t.top.ropes.count, 2)
    for r in t.top.ropes {
      XCTAssertEqual(r.length, r.rest, accuracy: r.rest * 0.01, "at rest a fiber is as long as it wants to be")
      XCTAssertEqual(r.lit, 1)
    }
    XCTAssertEqual(press(&t, 1, start + Point(x: 10, y: -8)), .thing(t.prism))
    // (dragged fast, down and to the right: away from both)
    let goal = start + Point(x: 90, y: 120)
    var stretched = 0.0, bent = 0.0
    let n = Int((0.12 / dt).rounded())
    for k in 1...n {
      t.time += dt
      t.top.moved(1, at: t.top.toScreen(start + Point(x: 10, y: -8) + (goal - start) * (Double(k) / Double(n))), time: t.time, wiring: &t.s)
      XCTAssertEqual(t.top.step(wiring: &t.s), [])
      for r in t.top.ropes {
        onThings(t, r)
        // (the straight way between its ends, against how long it wants to be)
        stretched = max(stretched, r.points[0].far(from: r.points[r.points.count - 1]) / r.rest)
        XCTAssertGreaterThanOrEqual(r.length, r.points[0].far(from: r.points[r.points.count - 1]) - 1e-9)
        // (how far its middle is from the straight way between its ends)
        let a = r.points[0], b = r.points[r.points.count - 1], m = r.points[r.points.count / 2], way = b - a
        bent = max(bent, abs(way.x * (m.y - a.y) - way.y * (m.x - a.x)) / max(way.length, 1))
      }
    }
    t.fingers[1] = t.top.toScreen(goal + Point(x: 10, y: -8))
    XCTAssertGreaterThan(stretched, 1.1, "a fiber is pulled longer than it wants to be: its ends are farther apart than that")
    XCTAssertGreaterThan(bent, 4, "and it swings")
    XCTAssertEqual(t.s.links, links, "and no link breaks")
    // held there, the thing comes under the finger and the fibers find their length again
    run(&t, 2.5)
    near(mid(t, t.prism), goal, 0.5, "the thing is where the finger took it")
    XCTAssertEqual(lift(&t, 1), [.putDown(t.prism)])
    run(&t, 1)
    XCTAssertEqual(t.s.links, links)
    XCTAssertEqual(t.top.ropes.map { $0.id }, links.map { $0.id })
    for r in t.top.ropes {
      onCorners(t, r)
      let span = (r.points.first ?? Point()).far(from: r.points.last ?? Point())
      XCTAssertEqual(r.rest, span * t.top.feel.slack, accuracy: span * 0.01, "a little longer than the way between its ends")
      XCTAssertEqual(r.length, r.rest, accuracy: r.rest * 0.02, "and lying as long as that")
      XCTAssertEqual(r.lit, 1, "no light runs again: it was linked before")
      XCTAssertEqual(r.pulse, 0)
    }
    near(mid(t, t.prism), goal, 0.5)
    XCTAssertEqual(t.top.body(of: t.prism)?.speed, Point())
  }

  // a fiber's end is on the corner nearest to the other thing: dragged round it, it goes to another corner
  func testAFiberEndsOnTheNearestCorners() {
    var t = table { t in t.s.connect(t.keys, t.knell) }
    guard let id = t.top.ropes.first?.id else { return XCTFail("no rope") }
    // (Knell stands under Keys, a little to the right: from Keys' bottom right to Knell's top right)
    XCTAssertEqual([rope(t, id)?.ca, rope(t, id)?.cb], [3, 1])
    // (where the fiber's end is on Knell, which moves)
    func end(_ t: Made) -> Point { (rope(t, id)?.points.last ?? Point()) - mid(t, t.knell) }
    var jump = 0.0, was = end(t)
    press(&t, 1, mid(t, t.knell))
    let goal = mid(t, t.keys) + Point(x: 320, y: 110), from = mid(t, t.knell)
    for k in 1...240 {
      slide(&t, 1, to: from + (goal - from) * (Double(min(k, 72)) / 72), in: dt)
      jump = max(jump, end(t).far(from: was))
      was = end(t)
      if let r = rope(t, id) { onThings(t, r) }
    }
    lift(&t, 1)
    run(&t, 1)
    // (now it stands to the right of Keys, a little lower: Knell's top left is the nearer corner)
    XCTAssertEqual([rope(t, id)?.ca, rope(t, id)?.cb], [3, 0])
    if let r = rope(t, id) { onCorners(t, r) }
    near(was, Point(x: 104, y: 0) * -0.5 + Point(x: 0, y: -52), 1e-6, "on Knell's top left")
    XCTAssertGreaterThan(jump, 2, "the end went over to the other corner")
    XCTAssertLessThan(jump, 25, "and not in one jump: Knell is 104 wide")
  }

  // the designer's page: "the middle of a thing moves it and a whole row of effects moves as one"
  func testARowOfEffectsMovesAsOne() {
    var t = table { t in
      t.s.connect(t.pad, t.prism)
      t.s.connect(t.prism, t.chorus)
      t.s.insert(t.filter, into: t.s.row(of: t.chorus)?.id ?? "", at: 1)
      t.s.insert(t.eq, into: t.s.row(of: t.chorus)?.id ?? "", at: 2)
    }
    let row = t.s.row(of: t.chorus), before = [t.chorus, t.filter, t.eq].map { mid(t, $0) }, slot = t.top.feel.slot
    // (side by side, left first, in the row's order)
    XCTAssertEqual(row?.effects, [t.chorus, t.filter, t.eq])
    XCTAssertEqual(t.top.body(of: t.eq)?.id, row?.id)
    near(before[1], before[0] + Point(x: slot, y: 0), 1e-9)
    near(before[2], before[0] + Point(x: 2 * slot, y: 0), 1e-9)
    // taken by the middle one and moved at once
    XCTAssertEqual(press(&t, 1, before[1]), .thing(t.filter))
    XCTAssertEqual(run(&t, 0.1), [])
    XCTAssertEqual(slide(&t, 1, to: before[1] + Point(x: 70, y: 90), in: 0.4), [], "nothing came out of the row")
    run(&t, 1.5)
    XCTAssertEqual(lift(&t, 1), [.putDown(t.filter)])
    run(&t, 1)
    XCTAssertEqual(t.s.row(of: t.chorus), row, "the row is the row it was")
    for (i, id) in [t.chorus, t.filter, t.eq].enumerated() { near(mid(t, id), before[i] + Point(x: 70, y: 90), 0.5, "each went the same way") }
    XCTAssertEqual(players(t)[0].effects, ["chorus", "filter", "eq"])
    if let r = t.top.ropes.last { onCorners(t, r) }
    // (thrown, it slides as one; and given another effect as it slides, it goes on)
    press(&t, 1, mid(t, t.filter))
    slide(&t, 1, to: mid(t, t.filter) + Point(x: 0, y: -150), in: 0.125)
    lift(&t, 1)
    let sliding = t.top.body(of: t.filter)?.speed ?? Point()
    XCTAssertLessThan(sliding.y, -500)
    XCTAssertEqual(t.top.body(of: t.chorus)?.speed, sliding)
    t.s.insert(t.roomReverb, into: row?.id ?? "", at: 3)
    run(&t, dt)
    XCTAssertEqual(t.top.body(of: t.roomReverb)?.id, row?.id)
    XCTAssertLessThan(t.top.body(of: t.filter)?.speed.y ?? 0, sliding.y * 0.9)
  }

  // the designer's page: "an effect held still for a third of a second lifts out of its row"
  func testAnEffectHeldStillLiftsOutOfItsRow() {
    var t = table { t in
      t.s.connect(t.pad, t.prism)
      t.s.connect(t.prism, t.chorus)
      t.s.insert(t.filter, into: t.s.row(of: t.chorus)?.id ?? "", at: 1)
      t.s.insert(t.eq, into: t.s.row(of: t.chorus)?.id ?? "", at: 2)
    }
    let row = t.s.row(of: t.chorus)?.id ?? "", before = [t.chorus, t.filter, t.eq].map { mid(t, $0) }, slot = t.top.feel.slot
    XCTAssertEqual(t.top.feel.lift, 1.0 / 3, accuracy: 1e-12)
    press(&t, 1, before[1])
    XCTAssertEqual(run(&t, 0.3), [], "not yet")
    XCTAssertEqual(t.s.row(of: t.filter)?.id, row)
    // (the finger trembles, as fingers do: that is still)
    XCTAssertEqual(slide(&t, 1, to: before[1] + Point(x: 3, y: -2), in: 2 * dt), [])
    XCTAssertEqual(run(&t, 0.05), [.lifted(effect: t.filter, from: row)])
    XCTAssertEqual(t.s.row(of: t.filter)?.effects, [t.filter], "it goes alone")
    XCTAssertEqual(t.s.row(of: t.chorus)?.effects, [t.chorus, t.eq], "and the row stays")
    XCTAssertEqual(players(t)[0].effects, ["chorus", "eq"])
    XCTAssertEqual(t.top.body(of: t.filter)?.things, [t.filter])
    XCTAssertEqual(t.top.body(of: t.filter)?.carried, true)
    near(mid(t, t.filter), before[1], 1e-6, "it is where it was, under the finger")
    XCTAssertEqual(run(&t, 1), [], "it comes out once")
    // carried off and put down elsewhere, the row closes where it stood: the two that stay meet in the middle
    XCTAssertEqual(slide(&t, 1, to: before[1] + Point(x: 40, y: -140), in: 0.4), [])
    run(&t, 1)
    XCTAssertEqual(lift(&t, 1), [.putDown(t.filter)])
    run(&t, 1)
    near(mid(t, t.filter), before[1] + Point(x: 40, y: -140), 0.5)
    near(mid(t, t.chorus), before[0] + Point(x: slot / 2, y: 0), 1e-3)
    near(mid(t, t.eq), before[2] - Point(x: slot / 2, y: 0), 1e-3)
    XCTAssertEqual(t.s.row(of: t.filter)?.effects, [t.filter])
    apart(t)
  }

  // the designer's page: moved sooner, the row moves (an effect that stands alone has no row to come out of)
  func testAnEffectMovedSoonerTakesItsRowAlong() {
    var t = table { t in
      t.s.connect(t.prism, t.chorus)
      t.s.insert(t.filter, into: t.s.row(of: t.chorus)?.id ?? "", at: 1)
    }
    let row = t.s.row(of: t.chorus), before = t.s
    // (the table has been there a while: the hold is counted from the touch)
    XCTAssertEqual(run(&t, 1), [])
    press(&t, 1, mid(t, t.filter))
    XCTAssertEqual(run(&t, 0.25), [])
    XCTAssertEqual(slide(&t, 1, to: mid(t, t.filter) + Point(x: 0, y: 100), in: 0.3), [])
    XCTAssertEqual(run(&t, 2), [], "and it does not come out later, once it moves")
    XCTAssertEqual(lift(&t, 1), [.putDown(t.filter)])
    XCTAssertTrue(t.s == before)
    XCTAssertEqual(t.s.row(of: t.chorus), row)
    // one alone, and linked: held as long as you like, nothing comes out and nothing is cut
    var u = table { t in t.s.connect(t.prism, t.chorus) }
    let links = u.s
    press(&u, 1, mid(u, u.chorus))
    XCTAssertEqual(run(&u, 1), [])
    XCTAssertEqual(lift(&u, 1), [.tapped(.thing(u.chorus))])
    XCTAssertTrue(u.s == links)
  }

  // the hold is counted by the touches' own clock as well: where steps were missed, the move that begins late lifts
  func testTheHoldIsCountedByTheTouchesClockToo() {
    var t = table { t in
      t.s.connect(t.prism, t.chorus)
      t.s.insert(t.filter, into: t.s.row(of: t.chorus)?.id ?? "", at: 1)
    }
    let row = t.s.row(of: t.chorus)?.id ?? "", at = t.top.toScreen(mid(t, t.filter))
    t.top.down(1, at: at, time: 50, wiring: t.s)
    XCTAssertEqual(t.top.moved(1, at: at + Point(x: 30, y: 0), time: 50.4, wiring: &t.s), [.lifted(effect: t.filter, from: row)])
    var u = table { t in
      t.s.connect(t.prism, t.chorus)
      t.s.insert(t.filter, into: t.s.row(of: t.chorus)?.id ?? "", at: 1)
    }
    u.top.down(1, at: at, time: 50, wiring: u.s)
    XCTAssertEqual(u.top.moved(1, at: at + Point(x: 30, y: 0), time: 50.2, wiring: &u.s), [])
    XCTAssertEqual(u.top.moved(1, at: at + Point(x: 60, y: 0), time: 50.9, wiring: &u.s), [], "it moved in time: it stays in")
    XCTAssertEqual(u.s.row(of: u.filter)?.id, row)
  }

  // lifted and set down again where it was: it is back in its row, in its place
  func testAnEffectLiftedAndSetDownWhereItWasIsBackInItsPlace() {
    var t = table { t in
      t.s.connect(t.pad, t.prism)
      t.s.connect(t.prism, t.chorus)
      t.s.insert(t.filter, into: t.s.row(of: t.chorus)?.id ?? "", at: 1)
      t.s.insert(t.eq, into: t.s.row(of: t.chorus)?.id ?? "", at: 2)
    }
    let row = t.s.row(of: t.chorus)?.id ?? "", before = [t.chorus, t.filter, t.eq].map { mid(t, $0) }
    press(&t, 1, before[1])
    XCTAssertEqual(run(&t, 0.5), [.lifted(effect: t.filter, from: row)])
    XCTAssertEqual(t.top.slots, [Tabletop.Slot(effect: t.filter, row: row, at: 1, frame: Tabletop.Rect(mid: before[1], size: t.top.feel.effect))])
    XCTAssertEqual(lift(&t, 1), [.snapped(effect: t.filter, row: row, at: 1)])
    run(&t, 1)
    XCTAssertEqual(players(t)[0].effects, ["chorus", "filter", "eq"])
    for (i, id) in [t.chorus, t.filter, t.eq].enumerated() { near(mid(t, id), before[i], 1e-3) }
  }

  // MARK: snapping on

  // "Once you have one effect connected to an object you can also just drag another effect next to it and it will snap on
  // to the left or right side. ... The order of the effects chain is left to right, so even if you attach an effect to a
  // synth first, and then pop another effect on to the first effect's left side, that new effect will be first in the
  // chain."
  func testAnEffectSetDownAtTheLeftIsFirstInTheChainAndAtTheRightLast() {
    var t = table { t in
      t.s.connect(t.pad, t.prism)
      t.s.connect(t.prism, t.chorus)   // attached to the synth first
    }
    let row = t.s.row(of: t.chorus)?.id ?? "", chorus = mid(t, t.chorus), slot = t.top.feel.slot, size = t.top.feel.effect
    XCTAssertEqual(players(t)[0].effects, ["chorus"])
    // Filter is dragged next to it, at its left: while it is held there, the place it would take is shown
    XCTAssertEqual(press(&t, 1, mid(t, t.filter)), .thing(t.filter))
    XCTAssertEqual(t.top.slots, [])
    slide(&t, 1, to: chorus + Point(x: -slot - 12, y: 9), in: 0.4)
    XCTAssertEqual(t.top.slots, [Tabletop.Slot(effect: t.filter, row: row, at: 0, frame: Tabletop.Rect(mid: chorus - Point(x: slot, y: 0), size: size))])
    XCTAssertEqual(players(t)[0].effects, ["chorus"], "not before it is let go")
    let hand = mid(t, t.filter)
    XCTAssertGreaterThan(hand.far(from: chorus - Point(x: slot, y: 0)), 10)
    XCTAssertEqual(lift(&t, 1), [.snapped(effect: t.filter, row: row, at: 0)])
    // (it is the row's now, and glides to its place from where the hand had it: it does not jump there)
    near(mid(t, t.filter), hand, 1e-9)
    run(&t, dt)
    let way = mid(t, t.filter).far(from: chorus - Point(x: slot, y: 0))
    XCTAssertTrue(way > 0.7 * hand.far(from: chorus - Point(x: slot, y: 0)) && way < hand.far(from: chorus - Point(x: slot, y: 0)), "\(way)")
    XCTAssertEqual(t.s.row(of: t.chorus)?.effects, [t.filter, t.chorus])
    XCTAssertEqual(players(t)[0].effects, ["filter", "chorus"], "popped on to its left side, it is first in the chain")
    XCTAssertEqual(t.top.slots, [])
    XCTAssertEqual(t.top.body(of: t.filter)?.id, row)
    run(&t, 1)
    near(mid(t, t.filter), chorus - Point(x: slot, y: 0), 1e-3, "it stands at its left, side by side")
    near(mid(t, t.chorus), chorus, 1e-3, "and the one that was there did not move")
    // Eq at the right: last
    press(&t, 1, mid(t, t.eq))
    slide(&t, 1, to: chorus + Point(x: slot + 20, y: -14), in: 0.5)
    XCTAssertEqual(t.top.slots.first?.at, 2)
    XCTAssertEqual(lift(&t, 1), [.snapped(effect: t.eq, row: row, at: 2)])
    XCTAssertEqual(players(t)[0].effects, ["filter", "chorus", "eq"])
    run(&t, 1)
    near(mid(t, t.eq), chorus + Point(x: slot, y: 0), 1e-3)
    // Compressor between the first two: the row opens for it while it is held there, and it lands in the gap
    press(&t, 1, mid(t, t.compressor))
    slide(&t, 1, to: chorus + Point(x: -slot / 2 + 6, y: 20), in: 0.5)
    XCTAssertEqual(t.top.slots.first?.at, 1)
    run(&t, 0.5)
    near(mid(t, t.filter), chorus - Point(x: 1.5 * slot, y: 0), 1e-3, "those before it give way to the left")
    near(mid(t, t.chorus), chorus + Point(x: 0.5 * slot, y: 0), 1e-3, "those after it to the right")
    near(mid(t, t.eq), chorus + Point(x: 1.5 * slot, y: 0), 1e-3)
    XCTAssertEqual(lift(&t, 1), [.snapped(effect: t.compressor, row: row, at: 1)])
    XCTAssertEqual(players(t)[0].effects, ["filter", "compressor", "chorus", "eq"])
    run(&t, 1)
    for (i, id) in [t.filter, t.compressor, t.chorus, t.eq].enumerated() { near(mid(t, id), chorus + Point(x: (Double(i) - 1.5) * slot, y: 0), 1e-3) }
    XCTAssertEqual(t.s.links.count, 2, "by hand no fiber is made")
    XCTAssertEqual(t.top.ropes.count, 2)
    for r in t.top.ropes { onCorners(t, r) }
    // the row is full (a row holds four): a fifth is offered no place, and is put down beside it
    press(&t, 1, mid(t, t.roomReverb))
    slide(&t, 1, to: chorus + Point(x: 2.5 * slot + 10, y: 0), in: 0.5)
    XCTAssertEqual(t.top.slots, [])
    XCTAssertEqual(lift(&t, 1), [.putDown(t.roomReverb)])
    XCTAssertEqual(players(t)[0].effects.count, 4)
    XCTAssertEqual(t.s.row(of: t.roomReverb)?.effects, [t.roomReverb])
    run(&t, 2)
    apart(t)
  }

  // an effect in the hand that is not near a row is only put down; one that a fiber holds does not snap on by hand
  func testOnlyAnEffectNoFiberHoldsSnapsOnAndOnlyNearARow() {
    var t = table { t in
      t.s.connect(t.pad, t.prism)
      t.s.connect(t.prism, t.chorus)
      t.s.connect(t.keys, t.knell)
      t.s.connect(t.knell, t.filter)
    }
    let chorus = mid(t, t.chorus), slot = t.top.feel.slot, snap = t.top.feel.snap, before = t.s
    // Eq, loose: just too far at the left, then just near enough; just too far above, then near enough
    press(&t, 1, mid(t, t.eq))
    slide(&t, 1, to: chorus + Point(x: -slot - snap - 4, y: 0), in: 0.5)
    XCTAssertEqual(t.top.slots, [])
    slide(&t, 1, to: chorus + Point(x: -slot - snap + 4, y: 0), in: 0.1)
    XCTAssertEqual(t.top.slots.first?.at, 0)
    slide(&t, 1, to: chorus + Point(x: -slot, y: -snap - 4), in: 0.1)
    XCTAssertEqual(t.top.slots, [])
    slide(&t, 1, to: chorus + Point(x: -slot, y: -snap + 4), in: 0.1)
    XCTAssertEqual(t.top.slots.first?.at, 0)
    slide(&t, 1, to: chorus + Point(x: -slot, y: -snap - 40), in: 0.1)
    XCTAssertEqual(lift(&t, 1), [.putDown(t.eq)])
    XCTAssertTrue(t.s == before, "put down beside no row, it is in none")
    run(&t, 1)
    // Filter hangs on Knell: dragged to Chorus' right side it is offered no place, and bumps into it like any thing
    press(&t, 1, mid(t, t.filter))
    slide(&t, 1, to: chorus + Point(x: slot, y: 0), in: 0.5)
    XCTAssertEqual(t.top.body(of: t.filter)?.carried, false)
    XCTAssertEqual(t.top.slots, [])
    XCTAssertEqual(lift(&t, 1), [.putDown(t.filter)])
    XCTAssertTrue(t.s == before)
    run(&t, 2)
    apart(t)
  }

  // "If you try to connect a second effect through a fiber to an object that already has a connection, then that effect
  // will just snap on to the one that's already there." Between two effects the side is where they stand.
  func testAFiberFromOneEffectToAnotherSnapsItOnAtTheSideItStandsOn() {
    for left in [false, true] {
      var t = table { t in
        t.s.connect(t.pad, t.prism)
        t.s.connect(t.prism, t.chorus)
      }
      // (Filter stands right of Chorus on this table; for the other half it is put at its left first)
      if left {
        var l = t.top.layout
        l.things[t.filter] = mid(t, t.chorus) - Point(x: 200, y: -60)
        t.top.place(l)
      }
      let chorus = mid(t, t.chorus), slot = t.top.feel.slot
      press(&t, 1, corner(t, t.filter, left ? 1 : 0))
      slide(&t, 1, to: chorus, in: 0.3)
      XCTAssertEqual(t.top.pulled?.verdict?.yes?.say, left ? "Filter stands left of Chorus, so it comes before it" : "Filter stands right of Chorus, so it comes after it")
      let events = lift(&t, 1)
      guard events.count == 1, case .linked(let from, let to, let yes, let fiber) = events[0] else { return XCTFail("\(events)") }
      XCTAssertEqual([from, to], [t.filter, t.chorus])
      XCTAssertNil(fiber, "no fiber stays: it snapped on")
      XCTAssertEqual(yes.does, .joins)
      XCTAssertEqual(yes.side, left ? .left : .right)
      XCTAssertEqual(players(t)[0].effects, left ? ["filter", "chorus"] : ["chorus", "filter"])
      XCTAssertEqual(t.s.links.count, 2)
      XCTAssertEqual(t.top.ropes.count, 2)
      // the fiber that was in the hand reels back (and says that it was not refused), and the effect glides to its
      // place beside the other
      XCTAssertEqual(t.top.loose.count, 1)
      XCTAssertEqual(t.top.loose.first?.done, true)
      XCTAssertGreaterThan(mid(t, t.filter).far(from: chorus), 150, "it starts from where it stood")
      // (a layout laid on the table now puts it in its place at once)
      var now = t
      now.top.place(now.top.layout)
      near(mid(now, now.filter), mid(now, now.chorus) + Point(x: left ? -slot : slot, y: 0), 1e-9)
      run(&t, t.top.feel.reel + 0.05)
      XCTAssertEqual(t.top.loose.count, 0)
      near(mid(t, t.chorus), chorus, 1e-3, "the one that was linked stays")
      near(mid(t, t.filter), chorus + Point(x: left ? -slot : slot, y: 0), 1e-3)
    }
    // (for all else than two effects the rules are given no side: an effect comes where its kind usually stands)
    var t = table { t in
      t.s.connect(t.pad, t.prism)
      t.s.connect(t.prism, t.chorus)
    }
    press(&t, 1, corner(t, t.filter, 0))
    slide(&t, 1, to: mid(t, t.prism), in: 0.3)
    XCTAssertEqual(t.top.pulled?.verdict, t.s.verdict(t.filter, t.prism))
    XCTAssertEqual(t.top.pulled?.verdict?.yes?.say, "Filter comes to Chorus, first")
  }

  // MARK: sliding and bumping

  // "Adding a little physics to the table is always cool, so you can drag and drop things and objects bounce or slide on
  // the table or something and the fibers are kinda wiggly."
  func testAThrownThingSlidesOnAndComesToRest() {
    var t = table()
    var l = t.top.layout
    l.things[t.knell] = Point(x: 2000, y: 2000)   // (out in the open, off the surface)
    t.top.place(l)
    press(&t, 1, Point(x: 2000, y: 2000))
    slide(&t, 1, to: Point(x: 2300, y: 2000), in: 0.25)   // 1200 a second
    let let_go = mid(t, t.knell)
    XCTAssertEqual(lift(&t, 1), [.putDown(t.knell)])
    let speed = t.top.body(of: t.knell)?.speed ?? Point()
    XCTAssertGreaterThan(speed.x, 800, "it has the finger's speed as it is let go")
    XCTAssertLessThanOrEqual(speed.length, t.top.feel.most)
    run(&t, 0.25)
    let soon = mid(t, t.knell)
    XCTAssertGreaterThan(soon.x, let_go.x + 100, "it slides on")
    XCTAssertLessThan((t.top.body(of: t.knell)?.speed ?? Point()).length, speed.length * 0.5, "and slows")
    run(&t, 4)
    let rest = mid(t, t.knell)
    XCTAssertEqual(t.top.body(of: t.knell)?.speed, Point(), "until it stands")
    XCTAssertGreaterThan(rest.x, soon.x)
    XCTAssertLessThan(rest.x, let_go.x + t.top.feel.most / t.top.feel.friction + 1, "no farther than its speed takes it")
    XCTAssertEqual(rest.y, 2000, accuracy: 1)
    run(&t, 1)
    XCTAssertEqual(mid(t, t.knell), rest)
    // (thrown harder than a thing can slide: it goes as fast as a thing can, and no farther than that takes it)
    press(&t, 1, rest)
    slide(&t, 1, to: rest + Point(x: 450, y: 0), in: 0.125)   // 3600 a second
    let hard = mid(t, t.knell)
    lift(&t, 1)
    XCTAssertGreaterThan(t.top.body(of: t.knell)?.speed.x ?? 0, 2000)
    run(&t, dt)
    XCTAssertEqual(t.top.body(of: t.knell)?.speed.length ?? 0, t.top.feel.most, accuracy: 1e-6)
    run(&t, 5)
    XCTAssertEqual(mid(t, t.knell).x - hard.x, t.top.feel.most / t.top.feel.friction, accuracy: 30)
    XCTAssertEqual(t.top.body(of: t.knell)?.speed, Point())
    // (one put down from a still hand stays where it is put)
    let put = mid(t, t.knell)
    press(&t, 1, put)
    slide(&t, 1, to: put + Point(x: 0, y: 100), in: 0.3)
    run(&t, 1.5)
    lift(&t, 1)
    run(&t, 1)
    near(mid(t, t.knell), put + Point(x: 0, y: 100), 0.5)
  }

  // "... objects bounce or slide on the table": a thing thrown at another knocks it on, and they do not end up on each other
  func testTwoThingsBumpAndDoNotEndUpOverEachOther() {
    var t = table()
    var l = t.top.layout
    l.things[t.knell] = Point(x: 2000, y: 2000)
    l.things[t.tine] = Point(x: 2400, y: 2010)
    t.top.place(l)
    press(&t, 1, Point(x: 2000, y: 2000))
    slide(&t, 1, to: Point(x: 2220, y: 2000), in: 0.2)
    lift(&t, 1)
    var knocked = 0.0, slowest = Double.infinity
    for _ in 0..<60 {
      run(&t, dt)
      knocked = max(knocked, t.top.body(of: t.tine)?.speed.x ?? 0)
      slowest = min(slowest, t.top.body(of: t.knell)?.speed.x ?? 0)
      XCTAssertFalse((t.top.frame(of: t.knell) ?? Tabletop.Rect()).grown(by: -0.001).meets(t.top.frame(of: t.tine) ?? Tabletop.Rect()), "at no step is one on the other")
    }
    XCTAssertGreaterThan(knocked, 200, "the one that was hit goes on its way")
    XCTAssertGreaterThan(knocked, 2 * slowest, "faster than the one that hit it: that is the bounce")
    run(&t, 4)
    XCTAssertGreaterThan(mid(t, t.tine).x, 2450)
    XCTAssertEqual(mid(t, t.tine).y, 2010, accuracy: 1, "pushed along the side they met on")
    apart(t)
    XCTAssertTrue(t.top.bodies.allSatisfy { $0.speed == Point() })
    XCTAssertGreaterThan((t.top.frame(of: t.tine)?.x ?? 0) - (t.top.frame(of: t.knell)?.maxX ?? 0), 10, "and they came apart")
  }

  // a thing in the hand pushes the others aside, and is not pushed itself
  func testAHeldThingPushesOthersAside() {
    var t = table()
    let tine = mid(t, t.tine), knell = mid(t, t.knell)
    press(&t, 1, knell)
    // (slowly, right through where Tine stands, and on to where Chops stands)
    slide(&t, 1, to: mid(t, t.chops), in: 3)
    run(&t, 1)
    near(mid(t, t.knell), Point(x: 730, y: 300), 0.5, "the one in the hand is where the finger is")
    XCTAssertGreaterThan(mid(t, t.tine).far(from: tine), 50, "the others made way")
    apart(t)
    lift(&t, 1)
    run(&t, 3)
    apart(t)
    XCTAssertTrue(t.top.bodies.allSatisfy { $0.speed == Point() })
    // held still, it stands fast: what is thrown at it bounces off, and it has not moved at all
    var v = table()
    let prism = mid(v, v.prism)
    press(&v, 1, prism)
    press(&v, 2, mid(v, v.knell))
    slide(&v, 2, to: mid(v, v.knell) - Point(x: 80, y: 0), in: 0.08)
    lift(&v, 2)
    var back = 0.0
    for _ in 0..<120 {
      run(&v, dt)
      near(mid(v, v.prism), prism, 1e-9, "the one in the hand")
      back = max(back, v.top.body(of: v.knell)?.speed.x ?? 0)
    }
    XCTAssertGreaterThan(back, 100, "what hit it went back the way it came")
    XCTAssertEqual(lift(&v, 1), [.tapped(.thing(v.prism))])
    apart(v)
    // (a row is pushed as one, and stays a row)
    var u = table { t in t.s.insert(t.filter, into: t.s.row(of: t.chorus)?.id ?? "", at: 1) }
    let chorus = mid(u, u.chorus), slot = u.top.feel.slot
    press(&u, 1, mid(u, u.prism))
    slide(&u, 1, to: chorus + Point(x: slot / 2, y: -60), in: 1)
    run(&u, 1)
    lift(&u, 1)
    run(&u, 2)
    apart(u)
    XCTAssertGreaterThan(mid(u, u.chorus).y, chorus.y + 20)
    near(mid(u, u.filter), mid(u, u.chorus) + Point(x: slot, y: 0), 1e-6)
  }

  // whatever the touches, nothing runs away: ten seconds of wild ones, and every number stays a number and in bounds
  func testTenSecondsOfWildTouchesStayFinite() {
    var t = table { t in
      t.s.connect(t.pad, t.prism)
      t.s.connect(t.prism, t.chorus)
      t.s.connect(t.keys, t.knell)
      t.s.insert(t.filter, into: t.s.row(of: t.chorus)?.id ?? "", at: 1)
      t.s.connect(t.eq, Wiring.out)
    }
    var fastest = 0.0
    wild(&t, seconds: 10, seed: 2027) { t in
      for b in t.top.bodies {
        XCTAssertTrue(b.at.real && b.speed.real && b.frame.mid.real, b.id)
        fastest = max(fastest, b.speed.length)
      }
      for r in t.top.ropes { XCTAssertTrue(r.points.allSatisfy { $0.real } && r.rest.isFinite && r.head.real && (0...1).contains(r.lit) && (0...1).contains(r.pulse), r.id) }
      for l in t.top.loose { XCTAssertTrue(l.points.allSatisfy { $0.real } && (0...1).contains(l.reel)) }
      XCTAssertTrue(t.top.camera.pan.real)
      XCTAssertTrue((t.top.feel.zoomLeast...t.top.feel.zoomMost).contains(t.top.camera.zoom))
      for id in t.s.order { XCTAssertNotNil(t.top.frame(of: id)) }
      XCTAssertEqual(t.top.ropes.map { $0.id }, t.s.fibers().map { $0.id })
    }
    XCTAssertLessThan(fastest, 1e6)
    XCTAssertGreaterThan(t.s.links.count, 0)
    // (what the hand made of the rules still makes sense: a table that does not is not read back)
    XCTAssertNoThrow(try JSONDecoder().decode(Wiring.self, from: JSONEncoder().encode(t.s)))
    // every finger up: all of it comes to rest, not far from where the fingers were
    for f in t.fingers.keys.sorted() { lift(&t, f) }
    run(&t, 10)
    for b in t.top.bodies {
      XCTAssertEqual(b.speed, Point(), b.id)
      XCTAssertTrue(abs(b.at.x) < 20000 && abs(b.at.y) < 20000, "\(b.id) went off to \(b.at)")
      XCTAssertFalse(b.held)
      for i in b.things.indices { near(t.top.frame(of: b.things[i])?.mid ?? Point(), b.frame.mid + Point(x: (Double(i) - Double(b.things.count - 1) / 2) * t.top.feel.slot, y: 0), 1e-6) }
    }
    apart(t)
    XCTAssertEqual(t.top.loose.count, 0)
    XCTAssertEqual(t.top.slots, [])
    for r in t.top.ropes {
      onCorners(t, r)
      XCTAssertEqual(r.length, r.rest, accuracy: r.rest * 0.02)
      XCTAssertEqual(r.lit, 1)
      XCTAssertEqual(r.pulse, 0)
    }
  }

  /// Touches that mean nothing, the same for the same seed: up to five fingers come down anywhere, on things and beside
  /// them, jump about and go up, with a step of the table after each.
  private func wild(_ t: inout Made, seconds: Double, seed: UInt64, each: (Made) -> Void = { _ in }) {
    var state = seed
    func next() -> Double {
      state = state &* 6364136223846793005 &+ 1442695040888963407
      return Double(state >> 11) / Double(1 << 53)
    }
    func anywhere() -> Point { Point(x: -1500 + 4500 * next(), y: -1500 + 4500 * next()) }
    for _ in 0..<Int((seconds / dt).rounded()) {
      t.time += dt
      let finger = Int(next() * 5), dice = next()
      if let at = t.fingers[finger] {
        if dice < 0.03 {
          t.fingers[finger] = nil
          t.top.up(finger, at: at, time: t.time, wiring: &t.s)
        } else if dice < 0.75 {
          // (mostly it goes on a little; now and then it is somewhere else altogether)
          let to = dice < 0.06 ? anywhere() : at + Point(x: 60 * next() - 30, y: 60 * next() - 30)
          t.fingers[finger] = to
          t.top.moved(finger, at: to, time: t.time, wiring: &t.s)
        }
      } else if dice < 0.2 {
        // (on a thing, on one of its corners, or anywhere)
        let ids = t.s.order, id = ids[Int(next() * Double(ids.count)) % ids.count], frame = t.top.frame(of: id) ?? Tabletop.Rect()
        let to = dice < 0.08 ? t.top.toScreen(frame.mid) : dice < 0.16 ? t.top.toScreen(frame.corners[Int(next() * 4) % 4]) : anywhere()
        t.fingers[finger] = to
        t.top.down(finger, at: to, time: t.time, wiring: t.s)
      }
      t.top.step(wiring: &t.s)
      each(t)
    }
  }

  // wild touches again, and between them whoever draws the table changes the rules under the fingers: fibers are cut,
  // things are put away and others come, the table is laid anew. Nothing breaks, and all of it comes to rest
  func testFibersCutAndThingsThatComeAndGoUnderTheFingers() {
    var cuts = 0, gone = 0, come = 0
    for seed in 1...8 {
      var t = table { t in
        t.s.connect(t.pad, t.prism)
        t.s.connect(t.prism, t.chorus)
        t.s.connect(t.keys, t.knell)
        t.s.insert(t.filter, into: t.s.row(of: t.chorus)?.id ?? "", at: 1)
        t.s.connect(t.eq, Wiring.out)
      }
      var state = UInt64(seed) &* 7919 &+ 13
      func next() -> Double {
        state = state &* 6364136223846793005 &+ 1442695040888963407
        return Double(state >> 11) / Double(1 << 53)
      }
      let types = ["prism", "knell", "tine", "chorus", "filter", "eq", "compressor", "room-reverb", "model-delay", "keys"]
      for round in 0..<24 {
        wild(&t, seconds: 0.4, seed: UInt64(seed * 1000 + round)) { t in
          for b in t.top.bodies { XCTAssertTrue(b.at.real && b.speed.real && b.frame.mid.real, b.id) }
          for r in t.top.ropes { XCTAssertTrue(r.points.count > 1 && r.points.allSatisfy { $0.real } && r.head.real && (0...1).contains(r.lit), r.id) }
          for l in t.top.loose { XCTAssertTrue(l.points.allSatisfy { $0.real } && (0...1).contains(l.reel)) }
          for id in t.s.order { XCTAssertNotNil(t.top.frame(of: id)) }
          XCTAssertEqual(t.top.ropes.map { $0.id }, t.s.fibers().map { $0.id })
          for slot in t.top.slots { XCTAssertNotNil(t.s.row(of: slot.effect)) }
        }
        let dice = next()
        if dice < 0.25, !t.s.links.isEmpty {
          t.s.cut(t.s.links[Int(next() * Double(t.s.links.count)) % t.s.links.count].id)
          cuts += 1
        } else if dice < 0.45 {
          let ids = t.s.order.filter { $0 != Wiring.out }
          if !ids.isEmpty {
            t.s.remove(ids[Int(next() * Double(ids.count)) % ids.count])
            gone += 1
          }
        } else if dice < 0.7 {
          let id = t.s.add(def(types[Int(next() * Double(types.count)) % types.count]))
          if next() < 0.5 { t.top.add(thing: id, at: Point(x: 1000 * next(), y: 700 * next())) }
          come += 1
        } else if dice < 0.78 {
          t.top.settle()
        } else if dice < 0.86 {
          t.top.place(t.top.layout)
        } else if dice < 0.92 {
          t.top.zoom(by: 0.5 + next(), about: Point(x: 500, y: 400))
        } else if dice < 0.96 {
          t.top.feel.effect = Tabletop.Size(w: 60 + 40 * next(), h: 60 + 40 * next())
        } else {
          for f in t.fingers.keys.sorted() { t.top.cancel(f) }
          t.fingers = [:]
        }
      }
      for f in t.fingers.keys.sorted() { lift(&t, f) }
      run(&t, 8)
      for b in t.top.bodies { XCTAssertEqual(b.speed, Point(), "\(seed): " + b.id) }
      XCTAssertEqual(t.top.loose.count, 0)
      XCTAssertEqual(t.top.ropes.map { $0.id }, t.s.fibers().map { $0.id })
      for r in t.top.ropes {
        onCorners(t, r)
        XCTAssertEqual(r.lit, 1)
      }
      apart(t)
    }
    XCTAssertTrue(cuts > 10 && gone > 20 && come > 20, "\(cuts) fibers cut, \(gone) things put away, \(come) come")
  }

  // the same calls make the same table: nothing in it is left to chance or to the time of day
  func testTheSameCallsTwiceGiveTheSameTable() {
    func once() -> Made {
      var t = table { t in
        t.s.connect(t.pad, t.prism)
        t.s.connect(t.prism, t.chorus)
        t.s.insert(t.filter, into: t.s.row(of: t.chorus)?.id ?? "", at: 1)
      }
      press(&t, 1, corner(t, t.keys, 3))
      slide(&t, 1, to: mid(t, t.knell), in: 0.3)
      lift(&t, 1)
      press(&t, 1, mid(t, t.tine))
      slide(&t, 1, to: mid(t, t.tine) + Point(x: 300, y: 500), in: 0.2)
      lift(&t, 1)
      wild(&t, seconds: 4, seed: 7)
      return t
    }
    let a = once(), b = once()
    XCTAssertTrue(a.s == b.s)
    XCTAssertEqual(a.top, b.top, "everything: bodies, ropes, what is in the hands, the camera")
    XCTAssertEqual(a.top.ropes.map { $0.points }, b.top.ropes.map { $0.points })
    XCTAssertGreaterThan(a.top.clock, 4)
    // (and it was a table on which things happened)
    XCTAssertNotEqual(a.top.bodies.map { $0.at }, table().top.bodies.map { $0.at })
    var c = once()
    c.top.step(wiring: &c.s)
    XCTAssertNotEqual(a.top, c.top, "a step more is another table")
  }

  // the table is taken in steps of one length: time that is handed to it is cut into them, and what is left is kept
  func testTimeIsTakenInWholeSteps() {
    var t = table()
    XCTAssertEqual(t.top.clock, 0)
    XCTAssertEqual(dt, 1.0 / 120)
    // (a step and a half, twice: one step, and then two)
    t.top.pass(0.0125, wiring: &t.s)
    XCTAssertEqual(t.top.clock, dt, accuracy: 1e-12)
    t.top.pass(0.0125, wiring: &t.s)
    XCTAssertEqual(t.top.clock, 3 * dt, accuracy: 1e-12, "the rest of the first time counted")
    for _ in 0..<60 { t.top.pass(1.0 / 60, wiring: &t.s) }
    XCTAssertEqual(t.top.clock, 123 * dt, accuracy: 1e-9)
    // (after a long wait it does not run through all of it at once)
    let before = t.top.clock
    t.top.pass(600, wiring: &t.s)
    XCTAssertLessThanOrEqual(t.top.clock - before, t.top.feel.catchUp + dt)
    // (time that is no time is no time: and the table goes on after it)
    let then = t.top.clock
    t.top.pass(-1, wiring: &t.s)
    t.top.pass(.nan, wiring: &t.s)
    t.top.pass(.infinity, wiring: &t.s)
    XCTAssertEqual(t.top.clock, then)
    t.top.pass(0.05, wiring: &t.s)
    XCTAssertGreaterThan(t.top.clock, then + 5 * dt)
    XCTAssertLessThan(t.top.clock, then + 7.5 * dt)
  }

  // MARK: the camera

  // "Things can go off the surface, because you should be able to zoom in or out of the view of your little object table."
  // The designer's page: "two fingers zoom about the point between them".
  func testTwoFingersZoomAboutThePointBetweenThem() {
    var t = table()
    let a = Point(x: 400, y: 190), b = Point(x: 600, y: 190)
    XCTAssertEqual(t.top.down(1, at: a, time: 0, wiring: t.s), .table)
    XCTAssertEqual(t.top.down(2, at: b, time: 0, wiring: t.s), .table)
    let grip = t.top.toTable(Point(x: 500, y: 190))
    // apart to half as far again, and over to another place: what was between them is still between them
    t.top.moved(1, at: Point(x: 330, y: 260), time: 0.1, wiring: &t.s)
    t.top.moved(2, at: Point(x: 630, y: 260), time: 0.1, wiring: &t.s)
    XCTAssertEqual(t.top.camera.zoom, 1.5, accuracy: 1e-12)
    near(t.top.toTable(Point(x: 480, y: 260)), grip, 1e-9)
    near(t.top.toScreen(grip), Point(x: 480, y: 260), 1e-9)
    // (and so is what was under each of them, since both went as far from the middle)
    near(t.top.toTable(Point(x: 330, y: 260)), Point(x: 400, y: 190), 1e-9)
    // no nearer and no farther than `feel` allows, and still about the point between them
    t.top.moved(2, at: Point(x: 5000, y: 260), time: 0.2, wiring: &t.s)
    XCTAssertEqual(t.top.camera.zoom, t.top.feel.zoomMost)
    near(t.top.toTable(Point(x: 2665, y: 260)), grip, 1e-9)
    t.top.moved(2, at: Point(x: 331, y: 260), time: 0.3, wiring: &t.s)
    XCTAssertEqual(t.top.camera.zoom, t.top.feel.zoomLeast)
    near(t.top.toTable(Point(x: 330.5, y: 260)), grip, 1e-9)
    // one of the two goes up: the other goes on moving the table
    t.top.moved(2, at: Point(x: 430, y: 260), time: 0.4, wiring: &t.s)
    XCTAssertEqual(t.top.up(1, at: Point(x: 330, y: 260), time: 0.5, wiring: &t.s), [])
    let zoom = t.top.camera.zoom, under = t.top.toTable(Point(x: 430, y: 260))
    t.top.moved(2, at: Point(x: 100, y: 700), time: 0.6, wiring: &t.s)
    XCTAssertEqual(t.top.camera.zoom, zoom)
    near(t.top.toTable(Point(x: 100, y: 700)), under, 1e-9)
    XCTAssertEqual(t.top.up(2, at: Point(x: 100, y: 700), time: 0.7, wiring: &t.s), [])
    // nothing on the table moved for all that
    XCTAssertEqual(t.top.bodies.map { $0.at }, table().top.bodies.map { $0.at })
    // (two fingers of which one holds a thing are no pinch: the other moves the table)
    var u = table()
    press(&u, 1, mid(u, u.knell))
    XCTAssertEqual(u.top.down(2, at: a, time: u.time, wiring: u.s), .table)
    u.top.moved(2, at: a + Point(x: 90, y: 40), time: u.time + 0.1, wiring: &u.s)
    XCTAssertEqual(u.top.camera.zoom, 1)
    near(u.top.camera.pan, Point(x: -90, y: -40), 1e-9)
    XCTAssertEqual(u.top.body(of: u.knell)?.held, true)
  }

  // the designer's page: "a drag on empty table pans"
  func testADragOnTheEmptyTableMovesItUnderTheFinger() {
    var t = table()
    t.top.zoom(by: 0.8, about: Point(x: 100, y: 50))
    let from = Point(x: 256, y: 150), under = t.top.toTable(from), prism = t.top.toScreen(mid(t, t.prism))
    XCTAssertEqual(t.top.down(1, at: from, time: 0, wiring: t.s), .table)
    t.top.moved(1, at: Point(x: 700, y: 90), time: 0.1, wiring: &t.s)
    near(t.top.toTable(Point(x: 700, y: 90)), under, 1e-9, "the place it took hold of is under it")
    near(t.top.toScreen(mid(t, t.prism)), prism + Point(x: 444, y: -60), 1e-9, "and everything went along")
    XCTAssertEqual(t.top.camera.zoom, 0.8, accuracy: 1e-12)
    XCTAssertEqual(t.top.up(1, at: Point(x: 700, y: 90), time: 0.2, wiring: &t.s), [])
    // (a finger down and up on the empty table is a tap there)
    t.top.down(1, at: Point(x: 700, y: 90), time: 1, wiring: t.s)
    XCTAssertEqual(t.top.up(1, at: Point(x: 700, y: 90), time: 1.1, wiring: &t.s), [.tapped(.table)])
    // by hand too: moved by so much of the screen
    let pan = t.top.camera.pan
    t.top.pan(by: Point(x: 80, y: -40))
    near(t.top.camera.pan, pan - Point(x: 100, y: -50), 1e-9)
  }

  // a place of the screen and its place on the table are each other's, at any zoom
  func testScreenAndTableAreEachOthers() {
    var t = table()
    let places = [Point(), Point(x: 512, y: 384), Point(x: -300.5, y: 2048.25), Point(x: 1e5, y: -1e5)]
    for p in places {
      near(t.top.toTable(p), p, 1e-12, "as it opens, the table lies as the screen does")
      near(t.top.toScreen(p), p, 1e-12)
    }
    t.top.zoom(by: 1.7, about: Point(x: 200, y: 300))
    t.top.pan(by: Point(x: -333, y: 91))
    t.top.zoom(by: 0.31, about: Point(x: 900, y: 40))
    XCTAssertEqual(t.top.camera.zoom, 1.7 * 0.31, accuracy: 1e-12)
    for p in places {
      near(t.top.toScreen(t.top.toTable(p)), p, 1e-9)
      near(t.top.toTable(t.top.toScreen(p)), p, 1e-9)
    }
    // (zoomed about a place, that place stays; and a unit of the table is `zoom` points of the screen)
    let held = t.top.toTable(Point(x: 640, y: 480))
    t.top.zoom(by: 1.25, about: Point(x: 640, y: 480))
    near(t.top.toTable(Point(x: 640, y: 480)), held, 1e-9)
    XCTAssertEqual(t.top.toScreen(Point(x: 101, y: 0)).x - t.top.toScreen(Point(x: 100, y: 0)).x, t.top.camera.zoom, accuracy: 1e-9)
    t.top.zoom(by: 1000, about: Point())
    XCTAssertEqual(t.top.camera.zoom, t.top.feel.zoomMost)
    t.top.zoom(by: 1e-6, about: Point())
    XCTAssertEqual(t.top.camera.zoom, t.top.feel.zoomLeast)
    t.top.zoom(by: 0, about: Point())
    t.top.zoom(by: .nan, about: Point())
    XCTAssertEqual(t.top.camera.zoom, t.top.feel.zoomLeast)
  }

  // "Things can go off the surface": nothing is kept on the screen, and the touches are the screen's at any zoom
  func testThingsCanGoOffTheSurfaceAndTouchesAreTheScreens() {
    var t = table()
    t.top.zoom(by: 0.5, about: Point(x: 512, y: 384))
    let start = mid(t, t.larynx), on = t.top.toScreen(start)
    XCTAssertEqual(t.top.down(1, at: on, time: t.time, wiring: t.s), .thing(t.larynx))
    t.fingers[1] = on
    // (600 points of the screen to the right and 900 down: twice as far on the table, and far off the surface)
    slide(&t, 1, to: t.top.toTable(on + Point(x: 600, y: 900)), in: 0.5)
    run(&t, 2)
    lift(&t, 1)
    run(&t, 1)
    near(mid(t, t.larynx), start + Point(x: 1200, y: 1800), 0.5)
    XCTAssertFalse(t.top.feel.surface.meets(t.top.frame(of: t.larynx) ?? Tabletop.Rect()), "it lies off the surface, and stays there")
    // a corner is as near to a finger at any zoom: 14 points of the screen off it is on it, zoomed in or out, and 42 is not
    for zoom in [0.3, 1, 2] {
      var u = table()
      u.top.zoom(by: zoom, about: Point())
      let c = u.top.toScreen(corner(u, u.prism, 2))
      XCTAssertEqual(u.top.down(1, at: c + Point(x: -10, y: 10), time: 0, wiring: u.s), .corner(thing: u.prism, corner: 2), "at \(zoom)")
      XCTAssertEqual(u.top.down(2, at: c + Point(x: -30, y: 30), time: 0, wiring: u.s), .table, "at \(zoom)")
      // (and the middle is the middle, however small the thing is on the screen)
      XCTAssertEqual(u.top.down(3, at: u.top.toScreen(mid(u, u.tine)) + Point(x: 3, y: -3), time: 0, wiring: u.s), .thing(u.tine), "at \(zoom)")
    }
  }

  // a touch, a place or a time that is no number changes nothing
  func testWhatIsNoNumberChangesNothing() {
    var t = table { t in t.s.connect(t.pad, t.prism) }
    let none = Point(x: .nan, y: 100), before = t.top
    XCTAssertEqual(t.top.down(1, at: none, time: t.time, wiring: t.s), .table)
    t.top.moved(1, at: Point(x: 300, y: 300), time: t.time + 0.1, wiring: &t.s)
    XCTAssertEqual(t.top.up(1, at: Point(x: 310, y: 300), time: t.time + 0.2, wiring: &t.s), [])
    t.top.pan(by: none)
    t.top.zoom(by: 2, about: none)
    t.top.zoom(by: .infinity, about: Point())
    t.top.zoom(by: 0, about: Point())
    t.top.zoom(by: -2, about: Point())
    t.top.add(thing: t.prism, at: none)
    XCTAssertTrue(t.top == before)
    // (a layout with such places in it: those are left out, and the table is seen as at first)
    let knell = mid(t, t.knell)
    var l = Tabletop.Layout()
    l.things[t.knell] = none
    l.things[t.tine] = Point(x: 3000, y: 2000)
    l.camera = Tabletop.Camera(pan: none, zoom: .nan)
    t.top.place(l)
    near(mid(t, t.knell), knell, 1e-9)
    near(mid(t, t.tine), Point(x: 3000, y: 2000), 1e-9)
    XCTAssertEqual(t.top.camera, Tabletop.Camera())
    // a finger that has a thing and is then nowhere: it is where it was, and goes up there
    press(&t, 1, knell)
    slide(&t, 1, to: knell + Point(x: 100, y: 0), in: 0.2)
    let held = t.top
    t.top.moved(1, at: none, time: t.time + 0.01, wiring: &t.s)
    XCTAssertTrue(t.top == held)
    run(&t, 1)
    near(mid(t, t.knell), knell + Point(x: 100, y: 0), 0.5)
    XCTAssertEqual(t.top.up(1, at: none, time: t.time, wiring: &t.s), [.putDown(t.knell)])
    XCTAssertEqual(t.top.body(of: t.knell)?.held, false)
    run(&t, 1)
    for b in t.top.bodies { XCTAssertTrue(b.at.real && b.speed.real, b.id) }
    for r in t.top.ropes { XCTAssertTrue(r.points.allSatisfy { $0.real }) }
  }

  // a thing that is put away while a finger has it, or a fiber out of it or over it: the finger holds nothing then,
  // and nothing is left hanging
  func testAThingPutAwayInTheHandIsLetGoOf() {
    var t = table { t in t.s.connect(t.pad, t.prism) }
    // (a fiber out of Knell in one hand, Tine in another, and a fiber from the Keys held over Knell in a third)
    press(&t, 1, corner(t, t.knell, 2))
    slide(&t, 1, to: mid(t, t.knell) + Point(x: -40, y: 130), in: 0.1)
    press(&t, 2, mid(t, t.tine))
    slide(&t, 2, to: mid(t, t.tine) + Point(x: 20, y: 60), in: 0.1)
    press(&t, 3, corner(t, t.keys, 3))
    slide(&t, 3, to: mid(t, t.knell), in: 0.1)
    XCTAssertEqual(t.top.loose.map { $0.from }, [t.knell, t.keys])
    XCTAssertEqual(t.top.loose.last?.over, t.knell)
    XCTAssertEqual(t.top.loose.last?.verdict?.ok, true)
    t.s.remove(t.knell)
    t.s.remove(t.tine)
    run(&t, dt)
    XCTAssertNil(t.top.frame(of: t.knell))
    XCTAssertNil(t.top.frame(of: t.tine))
    XCTAssertEqual(t.top.loose.map { $0.from }, [t.keys], "the fiber out of what is gone is gone with it")
    XCTAssertNil(t.top.pulled?.over, "and the other is over nothing now")
    XCTAssertNil(t.top.pulled?.verdict)
    slide(&t, 1, to: Point(x: 256, y: 190), in: 0.05)
    slide(&t, 2, to: Point(x: 256, y: 190), in: 0.05)
    XCTAssertEqual(lift(&t, 1), [])
    XCTAssertEqual(lift(&t, 2), [])
    XCTAssertEqual(lift(&t, 3), [.letGo(from: t.keys)])
    XCTAssertTrue(t.top.bodies.allSatisfy { !$0.held })
    XCTAssertEqual(t.s.links.count, 1)
    run(&t, 1)
    XCTAssertEqual(t.top.loose.count, 0)
    XCTAssertEqual(t.top.ropes.count, 1)
    // (two effects in two hands that the rules then make one row: the row has one hand, the first; the other holds nothing)
    press(&t, 1, mid(t, t.chorus))
    press(&t, 2, mid(t, t.filter))
    slide(&t, 1, to: mid(t, t.chorus) + Point(x: 0, y: -30), in: 0.1)
    slide(&t, 2, to: mid(t, t.filter) + Point(x: 0, y: -30), in: 0.1)
    t.s.insert(t.filter, into: t.s.row(of: t.chorus)?.id ?? "", at: 1)
    run(&t, dt)
    XCTAssertEqual(t.top.body(of: t.filter)?.id, t.top.body(of: t.chorus)?.id)
    XCTAssertEqual(lift(&t, 2), [])
    XCTAssertEqual(t.top.body(of: t.chorus)?.held, true)
    XCTAssertEqual(lift(&t, 1), [.putDown(t.chorus)])
  }

  // a thing in one hand is not taken by another; and a finger that comes down again has let go of what it had
  func testAThingInAHandIsNotTakenByAnother() {
    var t = table()
    let at = mid(t, t.knell)
    press(&t, 1, at)
    XCTAssertEqual(press(&t, 2, at + Point(x: 10, y: 10)), .thing(t.knell))
    slide(&t, 2, to: at + Point(x: 300, y: 300), in: 0.2)
    run(&t, 0.5)
    near(mid(t, t.knell), at, 1e-9, "it stays with the first")
    XCTAssertEqual(lift(&t, 2), [])
    XCTAssertEqual(t.top.body(of: t.knell)?.held, true)
    slide(&t, 1, to: at + Point(x: 0, y: 120), in: 0.2)
    run(&t, 1)
    near(mid(t, t.knell), at + Point(x: 0, y: 120), 0.5)
    XCTAssertEqual(lift(&t, 1), [.putDown(t.knell)])
    // (the same finger down twice with no up between: the system lost one; what it had is let go)
    let there = mid(t, t.knell)
    press(&t, 1, there)
    XCTAssertEqual(t.top.body(of: t.knell)?.held, true)
    XCTAssertEqual(press(&t, 1, Point(x: 256, y: 190)), .table)
    XCTAssertEqual(t.top.body(of: t.knell)?.held, false)
    slide(&t, 1, to: Point(x: 300, y: 230), in: 0.1)
    near(t.top.camera.pan, Point(x: -44, y: -40), 1e-9, "now it moves the table")
    XCTAssertEqual(lift(&t, 1), [])
    near(mid(t, t.knell), there, 1e-9)
  }

  // MARK: what a song keeps

  // where everything lies and how it is seen goes into a song as JSON and comes back as it was
  func testALayoutSurvivesJSONAndPutsEverythingBack() throws {
    var t = table { t in
      t.s.connect(t.pad, t.prism)
      t.s.connect(t.prism, t.chorus)
      t.s.insert(t.filter, into: t.s.row(of: t.chorus)?.id ?? "", at: 0)
    }
    // (things are moved about, and the table is seen from another place)
    press(&t, 1, mid(t, t.knell))
    slide(&t, 1, to: Point(x: -400, y: 1300), in: 0.4)
    run(&t, 2)
    lift(&t, 1)
    press(&t, 1, mid(t, t.chorus))
    slide(&t, 1, to: mid(t, t.chorus) + Point(x: 150, y: 260), in: 0.2)
    run(&t, 2)
    lift(&t, 1)
    run(&t, 2)
    t.top.zoom(by: 0.6, about: Point(x: 300, y: 200))
    t.top.pan(by: Point(x: -120, y: 75))
    let layout = t.top.layout
    XCTAssertEqual(Set(layout.things.keys), Set(t.s.order), "every thing by its id, the effects too")
    XCTAssertEqual(layout.camera, t.top.camera)
    XCTAssertEqual(layout.camera.zoom, 0.6, accuracy: 1e-12)
    for id in t.s.order { near(layout.things[id] ?? Point(), mid(t, id), 1e-6) }
    let data = try JSONEncoder().encode(layout)
    let back = try JSONDecoder().decode(Tabletop.Layout.self, from: data)
    XCTAssertEqual(back, layout)
    XCTAssertEqual(try JSONDecoder().decode(Tabletop.Layout.self, from: JSONEncoder().encode(back)), layout)
    // another table of the same rules, and the layout laid on it: before it saw the rules, or after
    for first in [true, false] {
      var other = Tabletop()
      if first { other.place(back) }
      other.sync(with: t.s, seats: WiringMovesTests.seats)
      if !first { other.place(back) }
      XCTAssertEqual(other.camera, t.top.camera, "the camera too")
      for id in t.s.order {
        XCTAssertEqual(other.frame(of: id)?.w, t.top.frame(of: id)?.w)
        near(other.frame(of: id)?.mid ?? Point(), mid(t, id), 1e-6, id)
      }
      XCTAssertEqual(other.body(of: t.chorus)?.things, [t.filter, t.chorus])
      XCTAssertEqual(other.ropes.map { $0.id }, t.top.ropes.map { $0.id })
      var made = Made()
      made.s = t.s
      made.top = other
      for r in other.ropes { onCorners(made, r) }
      XCTAssertTrue(other.bodies.allSatisfy { $0.speed == Point() })
      XCTAssertEqual(other.layout, layout)
    }
    // (laid on a table where a thing is still sliding: it stands where the layout has it)
    press(&t, 1, mid(t, t.tine))
    slide(&t, 1, to: mid(t, t.tine) + Point(x: 0, y: -120), in: 0.1)
    lift(&t, 1)
    XCTAssertGreaterThan(t.top.body(of: t.tine)?.speed.length ?? 0, 300)
    t.top.place(back)
    run(&t, 0.5)
    XCTAssertEqual(t.top.layout, layout)
    XCTAssertTrue(t.top.bodies.allSatisfy { $0.speed == Point() })
    // (a table that is shown the rules a part at a time: what comes later still stands where the layout has it)
    var early = t.s
    early.remove(t.tine)
    early.remove(t.eq)
    var late = Tabletop()
    late.place(back)
    late.sync(with: early, seats: WiringMovesTests.seats)
    XCTAssertNil(late.frame(of: t.tine))
    late.sync(with: t.s)
    near(late.frame(of: t.tine)?.mid ?? Point(), mid(t, t.tine), 1e-9)
    near(late.frame(of: t.eq)?.mid ?? Point(), mid(t, t.eq), 1e-9)
    // (a layout that knows a thing this table has not: nothing happens; one that lacks a thing: it stays where it is)
    var less = back
    less.things[t.tine] = nil
    less.things["sound99"] = Point(x: 1, y: 2)
    let tine = mid(t, t.tine)
    t.top.place(less)
    near(mid(t, t.tine), tine, 1e-9)
    XCTAssertNil(t.top.frame(of: "sound99"))
  }

  // every number of the feel is the designer's to set: other sizes and another hold are taken at once
  func testTheFeelCanBeSetAnew() {
    var t = table { t in
      t.s.connect(t.prism, t.chorus)
      t.s.insert(t.filter, into: t.s.row(of: t.chorus)?.id ?? "", at: 1)
    }
    let chorus = mid(t, t.chorus)
    t.top.feel.effect = Tabletop.Size(w: 60, h: 50)
    t.top.feel.slot = 100
    t.top.feel.sound = Tabletop.Size(w: 90, h: 80)
    t.top.feel.lift = 0.1
    XCTAssertEqual(t.top.frame(of: t.prism).map { [$0.w, $0.h] }, [90, 80])
    XCTAssertEqual(t.top.frame(of: t.chorus).map { [$0.w, $0.h] }, [60, 50])
    XCTAssertEqual((mid(t, t.filter) - mid(t, t.chorus)), Point(x: 100, y: 0))
    XCTAssertEqual(t.top.body(of: t.chorus)?.frame.w, 160)
    _ = chorus
    press(&t, 1, mid(t, t.filter))
    XCTAssertEqual(run(&t, 0.15).count, 1, "it came out after a tenth of a second")
  }
}
