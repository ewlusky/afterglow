// ATELIER's tests – the list of modules at the left of the wiring table and the hands on the whole page
// (Atelier/WiringList.swift): a finger on the list moves it or carries a module onto the table, a tap puts one where
// there is room, and a finger on the table is the table's. The modules are made up.
// SPDX-License-Identifier: MIT – Copyright (c) 2027 Evan (ewlusky).

import Foundation
import XCTest
import GlowKit
@testable import Atelier

final class WiringListTests: XCTestCase {
  private typealias Point = Tabletop.Point

  private static let seats: [Wiring.Def?] = [Wiring.Def(kind: .instrument, type: "pad-left", name: "Left Pad"), Wiring.Def(kind: .instrument, type: "keys", name: "Keys"), nil, nil]
  private func says(_ word: String) -> Wiring.Def {
    let id = Wiring.effect(of: word).sound
    return Wiring.Def(kind: word.hasPrefix("fx/") ? .effect : .sound, type: word, name: id.hasPrefix("own/") ? "Own " + id.dropFirst(4) : String(id.split(separator: "/").last ?? ""))
  }
  /// Twenty made-up modules: four that play, then sixteen effects.
  private static let entries: [WiringShelf.Entry] = (0..<20).map { i in
    let effect = i >= 4, id = "made.\(effect ? "eff" : "syn").m\(i)", name = (effect ? "Effect " : "Synth ") + "\(i)"
    return WiringShelf.Entry(id: id, name: name, def: Wiring.Def(kind: effect ? .effect : .sound, type: "/module/\(id)/One", name: name, family: effect ? "motion" : nil))
  }
  private let page = Tabletop.Size(w: 1100, h: 600)
  private func both() throws -> (list: WiringList, plan: WiringPlan) {
    let engine = try XCTUnwrap(GlowEngine()), stage = GlowStage(engine: engine, keep: nil)
    let list = WiringList(WiringListTests.entries, page: page)
    let body = SongBody(stage: stage.kept, dials: Dials(reading: engine), book: ChordBook())
    return (list, WiringPlan(song: body, seats: WiringListTests.seats, says: says, surface: list.table))
  }
  private func shape(_ p: WiringPlan, _ name: String) -> WiringPlan.Shape? { p.shapes.first { $0.name == name } }

  func testTheListIsThereToDraw() throws {
    let (list, _) = try both()
    XCTAssertEqual(list.table, Tabletop.Size(w: page.w - WiringList.width, h: page.h), "the table has the rest of the page")
    XCTAssertEqual(WiringList.onTable(Point(x: WiringList.width + 30, y: 40)), Point(x: 30, y: 40))
    // the modules from the top, as they came, each on the list's side of the page, none over another
    let rows = list.rows
    XCTAssertEqual(rows.map { $0.entry }, Array(0..<rows.count))
    XCTAssertEqual(rows.first?.name, "Synth 0")
    XCTAssertEqual(rows.first?.isEffect, false)
    XCTAssertEqual(rows.first { $0.entry == 4 }?.isEffect, true)
    XCTAssertEqual(rows.first?.frame.y, WiringList.gap)
    XCTAssertLessThan(rows.count, 20, "not all of them are on a page so high")
    XCTAssertEqual(rows.count, Int((page.h / (WiringList.row + WiringList.gap)).rounded(.up)))
    for (a, b) in zip(rows, rows.dropFirst()) { XCTAssertEqual(b.frame.y - a.frame.maxY, WiringList.gap, accuracy: 1e-9) }
    XCTAssertTrue(rows.allSatisfy { $0.frame.x == WiringList.gap && $0.frame.maxX == WiringList.width - WiringList.gap && $0.frame.h == WiringList.row && !$0.carried }, "with a little room at either side")
    XCTAssertEqual(list.carried, [])
    XCTAssertEqual(list.more.above, false)
    XCTAssertEqual(list.more.below, true)
    XCTAssertEqual(list.scroll, 0)
    // a list that is all on the page has no more of itself
    let short = WiringList(Array(WiringListTests.entries.prefix(5)), page: page)
    XCTAssertEqual(short.rows.count, 5)
    XCTAssertEqual(short.more.below, false)
  }

  func testAFingerMovesTheListUpAndDown() throws {
    var (list, plan) = try both()
    let before = plan
    let all = WiringList.gap + 20 * (WiringList.row + WiringList.gap), most = all - page.h
    // up by 100: the rows go with the finger, and there is more above now
    list.down(1, at: Point(x: 80, y: 400), time: 0, plan: &plan)
    list.moved(1, at: Point(x: 82, y: 394), time: 0.02, plan: &plan)
    XCTAssertEqual(list.scroll, 0, "within its slack it does nothing yet")
    list.moved(1, at: Point(x: 84, y: 300), time: 0.1, plan: &plan)
    XCTAssertEqual(list.scroll, 94, accuracy: 1e-9, "from where it was last")
    // (a place that is no number moves nothing, and the finger goes on from where it was)
    list.moved(1, at: Point(x: 84, y: .nan), time: 0.11, plan: &plan)
    list.moved(1, at: Point(x: .infinity, y: 250), time: 0.12, plan: &plan)
    XCTAssertEqual(list.scroll, 94, accuracy: 1e-9)
    list.moved(1, at: Point(x: 84, y: 310), time: 0.13, plan: &plan)
    XCTAssertEqual(list.scroll, 84, accuracy: 1e-9)
    list.moved(1, at: Point(x: 84, y: 300), time: 0.14, plan: &plan)
    XCTAssertEqual(list.rows.first?.entry, 1, "the first has gone off the page")
    XCTAssertEqual(list.rows.first?.frame.y ?? .nan, WiringList.gap + WiringList.row + WiringList.gap - 94, accuracy: 1e-9)
    XCTAssertEqual(list.more.above, true)
    XCTAssertEqual(list.carried, [])
    XCTAssertNil(plan.leaving, "a finger of the list carries nothing of the table's")
    // across to the table after that, it still only moves the list
    list.moved(1, at: Point(x: 400, y: 290), time: 0.2, plan: &plan)
    XCTAssertEqual(list.scroll, 104, accuracy: 1e-9)
    XCTAssertEqual(list.carried, [])
    XCTAssertNil(list.up(1, at: Point(x: 400, y: 290), time: 0.3, plan: &plan))
    XCTAssertEqual(plan, before, "the table knows nothing of it")
    // no further than its end, and no further back than its beginning
    list.down(1, at: Point(x: 80, y: 500), time: 1, plan: &plan)
    list.moved(1, at: Point(x: 80, y: -4000), time: 1.1, plan: &plan)
    XCTAssertEqual(list.scroll, most, accuracy: 1e-9)
    XCTAssertEqual(list.rows.last?.entry, 19)
    XCTAssertEqual(list.rows.last?.frame.maxY ?? .nan, page.h - WiringList.gap, accuracy: 1e-9)
    XCTAssertEqual(list.more.below, false)
    list.moved(1, at: Point(x: 80, y: 9000), time: 1.2, plan: &plan)
    XCTAssertEqual(list.scroll, 0)
    XCTAssertEqual(list.more.above, false)
    list.up(1, at: Point(x: 80, y: 9000), time: 1.3, plan: &plan)
    // a page that grows higher shows more of it, and the list is not left hanging over its end
    list.down(1, at: Point(x: 80, y: 500), time: 2, plan: &plan)
    list.moved(1, at: Point(x: 80, y: -4000), time: 2.1, plan: &plan)
    list.up(1, at: Point(x: 80, y: -4000), time: 2.2, plan: &plan)
    list.page = Tabletop.Size(w: 1100, h: 900)
    XCTAssertEqual(list.scroll, all - 900, accuracy: 1e-9)
    list.page = Tabletop.Size(w: 1100, h: 2000)
    XCTAssertEqual(list.scroll, 0)
    XCTAssertEqual(list.rows.count, 20)
    // a finger that goes more down than across from a module moves the list; one that comes down beside the modules
    // and goes across carries nothing
    list.page = page
    list.down(1, at: Point(x: 80, y: 30), time: 3, plan: &plan)
    list.moved(1, at: Point(x: 100, y: 60), time: 3.1, plan: &plan)
    XCTAssertEqual(list.carried, [])
    XCTAssertEqual(list.scroll, 0, "it is at its beginning already")
    list.moved(1, at: Point(x: 300, y: 20), time: 3.15, plan: &plan)
    XCTAssertEqual(list.carried, [], "what it began to do it goes on doing")
    XCTAssertEqual(list.scroll, 40, accuracy: 1e-9)
    list.moved(1, at: Point(x: 300, y: 60), time: 3.18, plan: &plan)
    list.up(1, at: Point(x: 300, y: 60), time: 3.2, plan: &plan)
    XCTAssertEqual(list.scroll, 0)
    list.down(1, at: Point(x: 80, y: 2), time: 4, plan: &plan)
    list.moved(1, at: Point(x: 300, y: 2), time: 4.1, plan: &plan)
    XCTAssertEqual(list.carried, [], "it came down between two modules")
    list.moved(1, at: Point(x: 300, y: -28), time: 4.15, plan: &plan)
    XCTAssertEqual(list.scroll, 30, accuracy: 1e-9, "so it moves the list")
    XCTAssertNil(list.up(1, at: Point(x: 300, y: -28), time: 4.2, plan: &plan))
    list.down(1, at: Point(x: 2, y: 130), time: 4.5, plan: &plan)
    list.moved(1, at: Point(x: 300, y: 134), time: 4.6, plan: &plan)
    XCTAssertEqual(list.carried, [], "or in the room at the side of one")
    XCTAssertNil(list.up(1, at: Point(x: 300, y: 134), time: 4.7, plan: &plan))
    // nor does one that goes from a module to the left, away from the table
    list.down(1, at: Point(x: 120, y: 100), time: 5, plan: &plan)
    list.moved(1, at: Point(x: 60, y: 104), time: 5.1, plan: &plan)
    list.moved(1, at: Point(x: 400, y: 134), time: 5.2, plan: &plan)
    XCTAssertEqual(list.carried, [])
    XCTAssertEqual(list.scroll, 0)
    XCTAssertNil(list.up(1, at: Point(x: 400, y: 134), time: 5.3, plan: &plan))
    XCTAssertEqual(plan, before)
  }

  func testAModuleIsCarriedOntoTheTable() throws {
    var (list, plan) = try both()
    let before = plan
    let row = try XCTUnwrap(list.rows.first { $0.entry == 5 }), from = row.frame.mid
    // across from a module: it goes with the finger, and the list stays where it is
    list.down(1, at: from, time: 0, plan: &plan)
    list.moved(1, at: Point(x: from.x + 40, y: from.y + 8), time: 0.1, plan: &plan)
    XCTAssertEqual(list.carried, [WiringList.Carry(entry: 5, at: Point(x: from.x + 40, y: from.y + 8), lands: false)], "it is over the list still")
    XCTAssertEqual(list.rows.first { $0.entry == 5 }?.carried, true)
    XCTAssertEqual(list.rows.filter { $0.carried }.count, 1)
    list.moved(1, at: Point(x: 300, y: 40), time: 0.15, plan: &plan)
    XCTAssertEqual(list.scroll, 0, "however far up or down it goes then")
    list.moved(1, at: Point(x: 500, y: 400), time: 0.2, plan: &plan)
    XCTAssertEqual(list.scroll, 0)
    XCTAssertEqual(list.carried, [WiringList.Carry(entry: 5, at: Point(x: 500, y: 400), lands: true)])
    XCTAssertEqual(plan, before, "nothing is on the table until it is let go")
    // let go over the table it stands there, and the page says so
    let id = try XCTUnwrap(list.up(1, at: Point(x: 500, y: 400), time: 0.3, plan: &plan))
    XCTAssertEqual(list.carried, [])
    XCTAssertEqual(plan.shapes.first { $0.id == id }?.name, "Effect 5")
    XCTAssertEqual(plan.shapes.first { $0.id == id }?.frame.mid, Point(x: 500 - WiringList.width, y: 400), "the table's points begin at the list's edge")
    XCTAssertEqual(plan.line.text, "Effect 5 is on the table. Pull a fiber from one of its corners.")
    // let go over the list again, it is not dropped; nor when the touch is taken away
    let count = plan.shapes.count
    list.down(1, at: from, time: 1, plan: &plan)
    list.moved(1, at: Point(x: 400, y: 300), time: 1.1, plan: &plan)
    list.moved(1, at: Point(x: 100, y: 300), time: 1.2, plan: &plan)
    XCTAssertEqual(list.carried.first?.lands, false)
    XCTAssertNil(list.up(1, at: Point(x: 100, y: 300), time: 1.3, plan: &plan))
    list.down(1, at: from, time: 2, plan: &plan)
    list.moved(1, at: Point(x: 400, y: 300), time: 2.1, plan: &plan)
    list.cancel(1, plan: &plan)
    XCTAssertEqual(list.carried, [])
    XCTAssertNil(list.up(1, at: Point(x: 400, y: 300), time: 2.2, plan: &plan), "it has hold of nothing")
    XCTAssertEqual(plan.shapes.count, count)
    // two fingers carry two, and each stands where its finger let go
    list.down(4, at: try XCTUnwrap(list.rows.first { $0.entry == 8 }).frame.mid, time: 2.3, plan: &plan)
    list.down(2, at: try XCTUnwrap(list.rows.first { $0.entry == 7 }).frame.mid, time: 2.3, plan: &plan)
    list.moved(4, at: Point(x: 900, y: 500), time: 2.4, plan: &plan)
    list.moved(2, at: Point(x: 300, y: 520), time: 2.4, plan: &plan)
    XCTAssertEqual(list.carried.map { $0.entry }, [7, 8], "in the order of the fingers")
    XCTAssertEqual(list.rows.filter { $0.carried }.map { $0.entry }, [7, 8])
    let eight = try XCTUnwrap(list.up(4, at: Point(x: 880, y: 470), time: 2.5, plan: &plan))
    XCTAssertEqual(plan.shapes.first { $0.id == eight }?.frame.mid, Point(x: 880 - WiringList.width, y: 470), "where the finger went up, not where it last moved")
    XCTAssertEqual(list.carried.map { $0.entry }, [7])
    let seven = try XCTUnwrap(list.up(2, at: Point(x: 300, y: 520), time: 2.5, plan: &plan))
    XCTAssertEqual(plan.shapes.first { $0.id == eight }?.name, "Effect 8")
    XCTAssertEqual(plan.shapes.first { $0.id == seven }?.frame.mid, Point(x: 300 - WiringList.width, y: 520))
    let count2 = plan.shapes.count
    XCTAssertEqual(count2, count + 2)
    // a sound that is carried over is one thing, whoever plays it: the second time it is the one that is there
    list.down(1, at: try XCTUnwrap(list.rows.first { $0.entry == 1 }).frame.mid, time: 3, plan: &plan)
    list.moved(1, at: Point(x: 600, y: 200), time: 3.1, plan: &plan)
    let synth = try XCTUnwrap(list.up(1, at: Point(x: 600, y: 200), time: 3.2, plan: &plan))
    list.down(1, at: try XCTUnwrap(list.rows.first { $0.entry == 1 }).frame.mid, time: 4, plan: &plan)
    list.moved(1, at: Point(x: 700, y: 500), time: 4.1, plan: &plan)
    XCTAssertEqual(list.up(1, at: Point(x: 700, y: 500), time: 4.2, plan: &plan), synth)
    XCTAssertEqual(plan.line.text, "Synth 1 is on the table already.")
    XCTAssertEqual(plan.shapes.count, count2 + 1)
    // a finger that goes up where no number says it is goes up where it last was
    list.down(1, at: try XCTUnwrap(list.rows.first { $0.entry == 6 }).frame.mid, time: 5, plan: &plan)
    list.moved(1, at: Point(x: 800, y: 100), time: 5.1, plan: &plan)
    let lost = try XCTUnwrap(list.up(1, at: Point(x: .nan, y: 0), time: 5.2, plan: &plan))
    XCTAssertEqual(plan.shapes.first { $0.id == lost }?.frame.mid, Point(x: 800 - WiringList.width, y: 100))
    // what no finger did does nothing
    list.moved(7, at: Point(x: 300, y: 300), time: 6, plan: &plan)
    XCTAssertNil(list.up(7, at: Point(x: 300, y: 300), time: 6, plan: &plan))
    list.cancel(7, plan: &plan)
    let still = plan
    list.down(7, at: Point(x: .nan, y: 3), time: 6, plan: &plan)
    XCTAssertEqual(plan, still, "a finger that comes down nowhere is nobody's")
    XCTAssertNil(list.up(7, at: Point(x: 300, y: 300), time: 6, plan: &plan))
    XCTAssertEqual(plan, still)
  }

  func testATapPutsAModuleWhereThereIsRoom() throws {
    var (list, plan) = try both()
    func tap(_ entry: Int, _ time: Double) throws -> String? {
      let at = try XCTUnwrap(list.rows.first { $0.entry == entry }).frame.mid
      list.down(1, at: at, time: time, plan: &plan)
      list.moved(1, at: Point(x: at.x + 3, y: at.y - 2), time: time + 0.02, plan: &plan)
      return list.up(1, at: Point(x: at.x + 3, y: at.y - 2), time: time + 0.05, plan: &plan)
    }
    // each lies on the table where it is seen, on nothing that is there, and as near the middle as that allows
    var ids: [String] = []
    let mid = Point(x: list.table.w / 2, y: list.table.h / 2)
    var far = 0.0
    for n in 0..<6 {
      let want = plan.free(for: .effect, in: list.table)
      let id = try XCTUnwrap(try tap(4 + n % 2, Double(n)))
      XCTAssertEqual(plan.shapes.first { $0.id == id }?.frame.mid, want, "the \(n + 1). one: the room an effect takes")
      XCTAssertFalse(ids.contains(id), "an effect that is tapped again is another one")
      ids.append(id)
      let mine = try XCTUnwrap(plan.shapes.first { $0.id == id }).frame
      XCTAssertTrue(mine.x >= 0 && mine.y >= 0 && mine.maxX <= list.table.w && mine.maxY <= list.table.h, "\(mine) is not all on the table's page")
      for o in plan.shapes where o.id != id { XCTAssertFalse(o.frame.meets(mine), "\(o.name) is under the \(n + 1). one") }
      XCTAssertGreaterThanOrEqual(mine.mid.far(from: mid), far - 1e-9, "a nearer place was free")
      far = mine.mid.far(from: mid)
    }
    XCTAssertEqual(plan.shapes.filter { $0.name.hasPrefix("Effect") }.count, 6)
    // a sound that is tapped twice is there once
    let one = try tap(0, 10), again = try tap(0, 11)
    XCTAssertNotNil(one)
    XCTAssertEqual(one, again)
    // a table that is full takes it in the middle all the same
    var full = try both()
    for n in 0..<90 { full.plan.drop(Wiring.Def(kind: .effect, type: "/module/made.eff.m9/One", name: "Nine"), at: Point(x: 40 + Double(n % 10) * 90, y: 40 + Double(n / 10) * 64)) }
    let at = try XCTUnwrap(full.list.rows.first { $0.entry == 4 }).frame.mid
    full.list.down(1, at: at, time: 0, plan: &full.plan)
    let last = try XCTUnwrap(full.list.up(1, at: at, time: 0.05, plan: &full.plan))
    XCTAssertEqual(full.plan.shapes.first { $0.id == last }?.frame.mid, Point(x: full.list.table.w / 2, y: full.list.table.h / 2))
  }

  func testAFingerOnTheTableIsTheTables() throws {
    var (list, plan) = try both()
    let keys = try XCTUnwrap(shape(plan, "Keys")), at = Point(x: keys.frame.mid.x + WiringList.width, y: keys.frame.mid.y)
    // it takes hold of what the table has under it, in the table's own points
    list.down(1, at: at, time: 0, plan: &plan)
    XCTAssertEqual(shape(plan, "Keys")?.held, true)
    XCTAssertFalse(plan.idle)
    XCTAssertNil(plan.leaving)
    // and meanwhile another finger moves the list
    list.down(2, at: Point(x: 80, y: 400), time: 0.1, plan: &plan)
    list.moved(2, at: Point(x: 80, y: 340), time: 0.2, plan: &plan)
    XCTAssertEqual(list.scroll, 60, accuracy: 1e-9)
    XCTAssertEqual(shape(plan, "Keys")?.held, true)
    list.up(2, at: Point(x: 80, y: 340), time: 0.3, plan: &plan)
    // carried over the list, the list shows that it takes things, and the table's line says what letting go does
    list.moved(1, at: Point(x: 90, y: 300), time: 0.4, plan: &plan)
    XCTAssertEqual(plan.leaving?.goes, false)
    XCTAssertEqual(plan.line, WiringPlan.Line(text: "Keys stays on the table.", mood: .no))
    XCTAssertEqual(list.carried, [], "it is the table's thing, not a module of the list")
    XCTAssertEqual(list.scroll, 60, "and the list does not move under it")
    list.moved(1, at: Point(x: 400, y: 300), time: 0.5, plan: &plan)
    XCTAssertNil(plan.leaving)
    XCTAssertEqual(plan.line.text, WiringPlan.rest)
    list.moved(1, at: Point(x: 90, y: 300), time: 0.6, plan: &plan)
    XCTAssertNil(list.up(1, at: Point(x: 90, y: 300), time: 0.7, plan: &plan))
    XCTAssertNil(plan.leaving)
    XCTAssertTrue(plan.idle)
    XCTAssertEqual(plan.line, WiringPlan.Line(text: "Keys stays on the table.", mood: .no))
    XCTAssertEqual(shape(plan, "Keys")?.frame.x ?? .nan, 12, accuracy: 1e-6, "it is set down at the table's edge, not under the list")
    // an effect that waits is put away there, and only there: let go on the table it lies where it was let go
    let id = try XCTUnwrap(plan.drop(WiringListTests.entries[5].def, at: Point(x: 300, y: 400)))
    list.down(1, at: Point(x: 300 + WiringList.width, y: 400), time: 0.8, plan: &plan)
    list.moved(1, at: Point(x: 340 + WiringList.width, y: 440), time: 0.9, plan: &plan)
    list.up(1, at: Point(x: 340 + WiringList.width, y: 440), time: 0.95, plan: &plan)
    XCTAssertNotNil(plan.shapes.first { $0.id == id })
    let lies = try XCTUnwrap(plan.shapes.first { $0.id == id }).frame.mid
    list.down(1, at: Point(x: lies.x + WiringList.width, y: lies.y), time: 1, plan: &plan)
    list.moved(1, at: Point(x: 60, y: 380), time: 1.2, plan: &plan)
    XCTAssertEqual(plan.leaving?.id, id)
    XCTAssertEqual(plan.leaving?.goes, true)
    XCTAssertEqual(plan.line, WiringPlan.Line(text: "Let go and Effect 5 is put away."))
    list.up(1, at: Point(x: 60, y: 380), time: 1.3, plan: &plan)
    XCTAssertNil(plan.shapes.first { $0.id == id })
    XCTAssertEqual(plan.line.text, "Effect 5 is put away.")
    // a touch on the table that is taken away is taken from the table too
    list.down(1, at: at, time: 2, plan: &plan)
    list.cancel(1, plan: &plan)
    XCTAssertTrue(plan.idle)
    XCTAssertTrue(plan.shapes.allSatisfy { !$0.held })
    // a finger that comes down just right of the list's edge is the table's, just left of it the list's
    list.down(1, at: Point(x: WiringList.width, y: 590), time: 3, plan: &plan)
    XCTAssertFalse(plan.idle)
    list.up(1, at: Point(x: WiringList.width, y: 590), time: 3.05, plan: &plan)
    list.down(1, at: Point(x: WiringList.width - 0.5, y: 590), time: 4, plan: &plan)
    XCTAssertTrue(plan.idle)
    list.cancel(1, plan: &plan)
  }
}
