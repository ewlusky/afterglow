// ATELIER's tests – the wiring page between two pictures (Atelier/WiringLife.swift): the table is laid when the stage is
// there, what the hands changed is told to the desk after a picture and not in it, once, when the hands are off; a song
// that something else changed is laid again; and the time the page is away is none of the table's. The desk is made
// up, the modules are the real ones (modules/*), read as the app reads them.
// SPDX-License-Identifier: MIT – Copyright (c) 2027 Evan (ewlusky).

import Foundation
import XCTest
import GlowKit
@testable import Atelier

final class WiringLifeTests: XCTestCase {
  private typealias Point = Tabletop.Point
  private typealias Step = Wiring.Song.Asked.Step

  private static let at = URL(fileURLWithPath: #filePath).deletingLastPathComponent().deletingLastPathComponent().deletingLastPathComponent().appendingPathComponent("modules")
  private static let modules: [GlowInstrument] = {
    return ((try? FileManager.default.contentsOfDirectory(atPath: at.path)) ?? []).sorted().compactMap { dir in
      guard let m = try? Data(contentsOf: at.appendingPathComponent(dir).appendingPathComponent("module.json")),
            let s = try? Data(contentsOf: at.appendingPathComponent(dir).appendingPathComponent("sounds.json")) else { return nil }
      return GlowInstrument(module: m, sounds: s)
    }
  }()

  /// A desk that is made up: it has a song, keeps what it is told, and does what it is asked (or does not).
  private final class Desk: WiringHome {
    var song: SongBody?
    var songNow: SongBody? { song }
    var shown = "" { didSet { lines.append(shown) } }
    var lines: [String] = []
    var rows: [EffectChains] = []
    var strung: [Cables] = []
    var asked: [[Step]] = []
    /// What it was told the song keeps of the table, each time. (It keeps that whatever else it does or does not.)
    var tables: [Wiring.Kept] = []
    var does = true

    func ownName(_ sound: Int) -> String? { "Own \(sound)" }
    func stand(_ rows: EffectChains, _ strung: Cables) {
      self.rows.append(rows)
      self.strung.append(strung)
      if does {
        song?.chains = rows
        song?.cables = strung
      }
    }
    func stand(_ kept: Wiring.Kept) {
      tables.append(kept)
      song?.wiring = kept
    }
    func stand(_ steps: [Step]) {
      asked.append(steps)
      guard does, var body = song else { return }
      func put(_ word: String, _ t: Int, second: Bool) {
        guard let w = Wiring.sound(of: word) else { return XCTFail(word + " is no sound") }
        if second {
          var all = body.stage.seconds ?? [GlowStage.Second?](repeating: nil, count: GlowStage.tracks)
          all[t] = GlowStage.Second(sound: w.sound, pack: w.pack)
          body.stage.seconds = all
        } else {
          if w.pack.isEmpty { body.stage.sounds[t] = w.sound }
          body.stage.packs[t] = w.pack
        }
      }
      for step in steps {
        switch step {
        case .first(let t, let word, _): put(word, t, second: false)
        case .second(let t, let word): put(word, t, second: true)
        case .noSecond(let t): body.stage.seconds?[t] = nil
        }
      }
      song = body
    }
  }

  /// The page with its desk, its clock, and what was put off until after a picture.
  private final class Page {
    let life = WiringLife(modules: WiringLifeTests.modules), desk = Desk()
    var waiting: [() -> Void] = []
    /// How often something was put off.
    var putOff = 0
    var now = 100.0
    var size = Tabletop.Size(w: 1200, h: 700)

    init(_ song: SongBody?) {
      desk.song = song
      life.soon = { [unowned self] in
        self.putOff += 1
        self.waiting.append($0)
      }
    }
    /// What was put off is done.
    func between() {
      let all = waiting
      waiting = []
      for w in all { w() }
    }
    /// So many pictures, a sixtieth of a second apart, and after each what was put off (or not).
    func pictures(_ n: Int = 1, andBetween: Bool = true) {
      for _ in 0..<n {
        now += 1.0 / 60
        life.picture(now, size, desk)
        if andBetween { between() }
      }
    }
    func shape(_ name: String) -> WiringPlan.Shape? { life.plan?.shapes.first { $0.name == name } }
    /// Where a thing is on the page (the table begins beside the list), and one of its corners.
    func mid(_ name: String) -> Point { (shape(name)?.frame.mid ?? Point(x: .nan, y: .nan)) + Point(x: WiringList.width, y: 0) }
    func corner(_ name: String, _ k: Int) -> Point { (shape(name)?.frame.corners[k] ?? Point(x: .nan, y: .nan)) + Point(x: WiringList.width, y: 0) }
    /// A finger goes from one place of the page to another in a third of a second, a picture after each move, and up.
    func drag(_ finger: Int = 1, from: Point, to: Point, lift: Bool = true, andBetween: Bool = true) {
      life.down(finger, at: from, time: now)
      for k in 1...20 {
        life.moved(finger, at: from + (to - from) * (Double(k) / 20), time: now + 1.0 / 60)
        pictures(1, andBetween: andBetween)
      }
      if lift { life.up(finger, at: to, time: now) }
    }
  }

  /// A song: the four players with an own sound each.
  private func song() throws -> SongBody {
    let engine = try XCTUnwrap(GlowEngine()), stage = GlowStage(engine: engine, keep: nil)
    var kept = stage.kept
    kept.sounds = [3, 9, 12, 20]
    kept.packs = ["", "", "", ""]
    kept.seconds = nil
    return SongBody(stage: kept, dials: Dials(reading: engine), book: ChordBook())
  }
  private func sounds(_ body: SongBody?) -> [[String]] { body.map { Wiring.Song($0, seats: WiringLife.seats.map { $0?.type }).players.map { $0.sounds } } ?? [] }
  /// A song but for what it keeps of the table: all that a song says.
  private func says(_ body: SongBody?) -> SongBody? {
    var song = body
    song?.wiring = nil
    return song
  }

  func testTheTableIsLaidWhenTheStageIsThere() throws {
    XCTAssertGreaterThan(WiringLifeTests.modules.count, 20, "the modules were not found")
    // no stage yet: no table, nothing is put off, and a finger is nobody's
    let p = Page(nil)
    p.pictures(5, andBetween: false)
    XCTAssertNil(p.life.plan)
    XCTAssertTrue(p.waiting.isEmpty)
    p.life.down(1, at: Point(x: 600, y: 300), time: p.now)
    p.life.moved(1, at: Point(x: 620, y: 300), time: p.now)
    p.life.up(1, at: Point(x: 620, y: 300), time: p.now)
    p.life.cancel(1)
    p.life.seeAll()
    XCTAssertEqual(p.life.words, "")
    // the list is there all the same, with every module
    XCTAssertEqual(p.life.list.entries.count, WiringLifeTests.modules.count)
    XCTAssertEqual(p.life.list.page, p.size)
    // a page that has no room for a table has none either
    let body = try song()
    p.desk.song = body
    for size in [Tabletop.Size(w: 0, h: 0), Tabletop.Size(w: WiringList.width, h: 700), Tabletop.Size(w: 1200, h: 0)] {
      p.size = size
      p.pictures(3)
      XCTAssertNil(p.life.plan, "\(size)")
    }
    // the stage is there, and the page has room: the four players with what they play, and Out
    p.size = Tabletop.Size(w: 1200, h: 700)
    p.pictures(1, andBetween: false)
    let plan = try XCTUnwrap(p.life.plan)
    XCTAssertEqual(plan.shapes.map { $0.name }.sorted(), ["Left pad", "Keys", "Right pad", "Fourth", "Own 3", "Own 9", "Own 12", "Own 20", "Out"].sorted())
    XCTAssertEqual(p.life.list.table, Tabletop.Size(w: 1200 - WiringList.width, h: 700))
    for s in plan.shapes { XCTAssertTrue(s.frame.x >= 0 && s.frame.y >= 0 && s.frame.maxX <= p.life.list.table.w && s.frame.maxY <= p.life.list.table.h, "\(s.name) is on the table beside the list") }
    XCTAssertTrue(p.life.words.contains("Left pad plays Own 3."), p.life.words)
    // it says what the song says: the desk is told nothing and asked nothing, however long it lies there. (The song is
    // looked at three times a second, not with every picture)
    XCTAssertEqual(WiringLife.looks, 20)
    let before = p.putOff
    p.pictures(200)
    XCTAssertEqual(p.putOff - before, 10)
    XCTAssertEqual(p.desk.lines, [])
    XCTAssertTrue(p.desk.asked.isEmpty && p.desk.rows.isEmpty && p.desk.strung.isEmpty)
    XCTAssertEqual(says(p.desk.song), body)
  }

  func testWhatTheHandLinksIsToldBetweenTwoPicturesAndOnce() throws {
    let body = try song(), p = Page(body)
    p.pictures(2)
    // a fiber from the left pad's corner is held over the sound the keys play: the line is the desk's only after the
    // picture, and however many pictures are drawn meanwhile, it is told once
    p.drag(from: p.corner("Left pad", 3), to: p.mid("Own 9"), lift: false, andBetween: false)
    let line = try XCTUnwrap(p.life.plan).line
    XCTAssertTrue(line.text.hasPrefix("Left pad plays Own 9"), line.text)
    XCTAssertEqual(line.mood, .yes)
    XCTAssertEqual(p.desk.shown, "", "not while the picture is drawn")
    XCTAssertEqual(p.waiting.count, 1, "and not once for every picture")
    p.between()
    XCTAssertEqual(p.desk.shown, line.text)
    XCTAssertTrue(p.waiting.isEmpty)
    p.pictures(30)
    XCTAssertEqual(p.desk.lines, [line.text], "what it has already is not said again")
    // nothing is written while the hand has it
    XCTAssertTrue(p.desk.asked.isEmpty && p.desk.rows.isEmpty)
    XCTAssertEqual(says(p.desk.song), body)
    // the hand lets go on the sound: after the next picture the stage is asked for it, in steps
    p.life.up(1, at: p.mid("Own 9"), time: p.now)
    XCTAssertTrue(p.desk.asked.isEmpty, "not from inside the touch either")
    p.pictures(1, andBetween: false)
    XCTAssertTrue(p.desk.asked.isEmpty)
    p.between()
    XCTAssertEqual(p.desk.asked, [[.second(0, "own/9")]])
    XCTAssertEqual(p.desk.rows, [body.chains], "the rows and the cables as they are: nothing of them was changed")
    XCTAssertEqual(p.desk.strung, [body.cables])
    XCTAssertEqual(sounds(p.desk.song), [["own/3", "own/9"], ["own/9"], ["own/12"], ["own/20"]])
    // and it is asked once: the song says now what the table says
    p.pictures(300)
    XCTAssertEqual(p.desk.asked.count, 1)
    XCTAssertEqual(p.desk.rows.count, 1)
    XCTAssertEqual(try XCTUnwrap(p.life.plan).strands.count, 5)
    // what was said of the link stays until the hand does something else; then the line is the desk's own again
    p.pictures(600)
    XCTAssertEqual(p.desk.shown, line.text)
    p.life.down(1, at: p.corner("Keys", 2), time: p.now)
    p.life.up(1, at: p.corner("Keys", 2), time: p.now + 0.05)
    p.pictures(1)
    XCTAssertEqual(p.desk.shown, "")
    XCTAssertEqual(p.desk.lines.last, "")
    XCTAssertEqual(try XCTUnwrap(p.life.plan).line.text, WiringPlan.rest)
    for (a, b) in zip(p.desk.lines, p.desk.lines.dropFirst()) { XCTAssertNotEqual(a, b, "the desk is told a line once") }
  }

  func testNothingIsWrittenWhileAHandIsOnTheTable() throws {
    let body = try song(), p = Page(body)
    p.pictures(2)
    // a fiber is linked, and before the next picture another finger takes hold of a thing
    p.drag(from: p.corner("Left pad", 3), to: p.mid("Own 9"), andBetween: false)
    XCTAssertTrue(try XCTUnwrap(p.life.plan).changed)
    p.life.down(2, at: p.mid("Fourth"), time: p.now)
    XCTAssertFalse(try XCTUnwrap(p.life.plan).idle)
    p.pictures(120)
    XCTAssertTrue(p.desk.asked.isEmpty && p.desk.rows.isEmpty, "the song waits until the hands are off")
    XCTAssertEqual(says(p.desk.song), body)
    // the finger goes: after the next picture the stage is asked
    p.life.up(2, at: p.mid("Fourth"), time: p.now)
    p.pictures(1)
    XCTAssertEqual(p.desk.asked, [[.second(0, "own/9")]])
    XCTAssertEqual(sounds(p.desk.song), [["own/3", "own/9"], ["own/9"], ["own/12"], ["own/20"]])
  }

  func testWhatSomethingElseChangedIsNeverWrittenOver() throws {
    let body = try song(), p = Page(body)
    p.pictures(2)
    // a fiber is linked and another finger holds a thing; meanwhile the right pad is given another sound somewhere else
    // (a letter of the loops comes in, an instrument's own button): the table is not laid again under the hand
    p.drag(from: p.corner("Left pad", 3), to: p.mid("Own 9"), andBetween: false)
    p.life.down(2, at: p.mid("Fourth"), time: p.now)
    var other = body
    other.stage.sounds[2] = 31
    p.desk.song = other
    p.pictures(120)
    XCTAssertNotNil(p.shape("Own 12"))
    XCTAssertNil(p.shape("Own 31"))
    XCTAssertTrue(p.desk.asked.isEmpty && p.desk.rows.isEmpty)
    // the finger goes: the table is the song's, the other one's change stands, and the hand's link, which no song
    // ever had, is not written over it. The line says so.
    p.life.up(2, at: p.mid("Fourth"), time: p.now)
    p.pictures(1)
    XCTAssertTrue(p.desk.asked.isEmpty && p.desk.rows.isEmpty, "\(p.desk.asked)")
    XCTAssertEqual(says(p.desk.song), other)
    XCTAssertNotNil(p.shape("Own 31"))
    XCTAssertNil(p.shape("Own 12"))
    XCTAssertEqual(try XCTUnwrap(p.life.plan).strands.count, 4, "the fiber is gone with the table it was on")
    XCTAssertEqual(p.desk.shown, WiringPlan.notKept)
    XCTAssertEqual(try XCTUnwrap(p.life.plan).line.mood, .no)
    // done once more it is the song's
    p.drag(from: p.corner("Left pad", 3), to: p.mid("Own 9"))
    p.pictures(1)
    XCTAssertEqual(p.desk.asked, [[.second(0, "own/9")]])
    XCTAssertEqual(sounds(p.desk.song), [["own/3", "own/9"], ["own/9"], ["own/31"], ["own/20"]])
    // the same within the third of a second between two looks at the song, with no finger down at all: the song is
    // changed, and right after it a fiber is pulled out
    let q = Page(p.desk.song)
    q.pictures(WiringLife.looks + 2)
    var third = try XCTUnwrap(q.desk.song)
    third.stage.sounds[3] = 40
    q.desk.song = third
    let nine = try XCTUnwrap(q.shape("Own 9")).frame.grown(by: 1e-6)
    let fiber = try XCTUnwrap(q.life.plan?.strands.first { $0.does == .plays && $0.player == 0 && nine.holds($0.points.last ?? Point(x: .nan, y: .nan)) })
    let on = fiber.points[fiber.points.count / 2] + Point(x: WiringList.width, y: 0)
    for _ in 0..<2 {
      q.life.down(1, at: on, time: q.now)
      q.life.up(1, at: on, time: q.now + 0.05)
    }
    XCTAssertTrue(try XCTUnwrap(q.life.plan).changed, "it was pulled out: \(q.life.plan?.line.text ?? "")")
    q.pictures(1)
    XCTAssertTrue(q.desk.asked.isEmpty)
    XCTAssertEqual(says(q.desk.song), says(third))
    XCTAssertNotNil(q.shape("Own 40"))
    XCTAssertEqual(q.desk.shown, WiringPlan.notKept)
    XCTAssertEqual(try XCTUnwrap(q.life.plan).strands.count, 5, "the fiber is there as the song has it")
  }

  func testASongThatSomethingElseChangedIsLaidAgain() throws {
    let body = try song(), p = Page(body)
    p.pictures(2)
    let synth = try XCTUnwrap(WiringLifeTests.modules.first { !$0.isEffect }), word = "/module/" + synth.id + "/" + synth.sounds[0].name
    let lay = try XCTUnwrap(p.shape("Left pad")).frame
    // the keys are given a module's sound somewhere else (the sound's page, another song), and an effect of a module
    // that calls its first sound by another name than itself: a third of a second later at most (twenty pictures) the
    // table has both, the sound by its own name and the effect by its module's, and the desk was asked nothing
    let effect = try XCTUnwrap(WiringLifeTests.modules.first { $0.isEffect && $0.sounds[0].name != $0.name })
    var other = body
    other.stage.packs[1] = word
    other.chains.put("/module/" + effect.id + "/" + effect.sounds[0].name, at: 4)
    p.desk.song = other
    p.pictures(20)
    XCTAssertNotNil(p.shape(synth.sounds[0].name), synth.sounds[0].name)
    XCTAssertNotNil(p.shape(effect.name), effect.name)
    XCTAssertNil(p.shape("Own 9"))
    XCTAssertTrue(p.desk.asked.isEmpty && p.desk.rows.isEmpty)
    XCTAssertEqual(says(p.desk.song), other)
    XCTAssertEqual(try XCTUnwrap(p.shape("Left pad")).frame, lay, "what is still there lies where it lay")
    // a module that is tapped in the list waits on the table, in no song: it stays there while the song is the same
    let row = try XCTUnwrap(p.life.list.rows.first { $0.isEffect })
    p.life.down(1, at: row.frame.mid, time: p.now)
    p.life.up(1, at: row.frame.mid, time: p.now + 0.05)
    XCTAssertNotNil(p.shape(row.name), "it is on the table at once")
    p.pictures(300)
    XCTAssertNotNil(p.shape(row.name), "and is not swept off by a table laid again for nothing")
    XCTAssertEqual(says(p.desk.song), other)
    XCTAssertTrue(p.desk.asked.allSatisfy { $0.isEmpty }, "the stage is asked for nothing")
    XCTAssertTrue(p.desk.rows.allSatisfy { $0 == other.chains })
    // the song is another again: what waits on the table waits on the one that is laid of it, where it lay, and
    // there is nothing to say
    let lay2 = try XCTUnwrap(p.shape(row.name)).frame, told = p.desk.tables.count
    var third = other
    third.stage.sounds[0] = 44
    p.desk.song = third
    p.pictures(WiringLife.looks + 1)
    XCTAssertNotNil(p.shape("Own 44"))
    // (the desk is told that table, the song's: never the one that was laid of the song before)
    XCTAssertGreaterThan(p.desk.tables.count, told)
    XCTAssertTrue(p.desk.tables.dropFirst(told).allSatisfy { kept in kept.table.things.values.contains { $0.name == "Own 44" } })
    XCTAssertEqual(p.desk.song?.wiring, p.life.plan?.kept)
    XCTAssertEqual(p.shape(row.name)?.lit, false)
    XCTAssertEqual(p.shape(row.name)?.frame.mid.far(from: lay2.mid) ?? 1, 0, accuracy: 1e-6)
    XCTAssertEqual(p.desk.shown, "")
    XCTAssertEqual(try XCTUnwrap(p.life.plan).line.mood, .plain)
    // (and once more, after a hand was on the table)
    var fourth = third
    fourth.stage.sounds[0] = 45
    p.life.down(1, at: p.corner("Keys", 2), time: p.now)
    p.life.up(1, at: p.corner("Keys", 2), time: p.now + 0.05)
    p.pictures(1)
    XCTAssertEqual(p.desk.shown, "")
    p.desk.song = fourth
    p.pictures(WiringLife.looks + 1)
    XCTAssertNotNil(p.shape("Own 45"))
    XCTAssertEqual(p.desk.shown, "")
    // a sound that nobody plays yet waits as an effect does
    let plays = try XCTUnwrap(p.life.list.rows.first { !$0.isEffect && p.shape($0.name) == nil })
    p.life.down(1, at: plays.frame.mid, time: p.now)
    p.life.up(1, at: plays.frame.mid, time: p.now + 0.05)
    p.pictures(2)
    let waiting = try XCTUnwrap(p.life.plan?.shapes.filter { !$0.lit })
    XCTAssertEqual(waiting.map { $0.kind.rawValue }.sorted(), ["effect", "sound"], "what was tapped in the list waits on the table")
    XCTAssertTrue(waiting.contains { $0.name == row.name })
    var fifth = fourth
    fifth.stage.sounds[0] = 46
    p.desk.song = fifth
    p.pictures(WiringLife.looks + 1)
    XCTAssertNotNil(p.shape("Own 46"))
    XCTAssertEqual(p.life.plan?.shapes.filter { !$0.lit }.map { $0.name }.sorted(), waiting.map { $0.name }.sorted())
    XCTAssertEqual(p.desk.shown, "")
    XCTAssertTrue(p.desk.asked.allSatisfy { $0.isEmpty }, "and the stage was asked for nothing in all that")
  }

  func testTheDeskIsToldWhatTheSongKeepsOfTheTable() throws {
    let body = try song(), p = Page(body)
    XCTAssertNil(body.wiring)
    // the table is laid: when the song is first looked at, the desk is told what the song keeps of it, once
    p.pictures(WiringLife.looks + 1)
    var plan = try XCTUnwrap(p.life.plan)
    XCTAssertEqual(p.desk.tables, [plan.kept])
    XCTAssertEqual(p.desk.song?.wiring, plan.kept)
    XCTAssertEqual(Set(plan.kept.lies.keys), Set(plan.wiring.order))
    p.pictures(200)
    XCTAssertEqual(p.desk.tables.count, 1, "and not again while nothing is another")
    XCTAssertTrue(p.desk.asked.isEmpty && p.desk.rows.isEmpty, "a song says nothing else for having been looked at")
    XCTAssertEqual(says(p.desk.song), body)
    // a thing is carried elsewhere: nothing is told while the finger has it, nor while it slides on; once it lies
    // still, once
    let id = try XCTUnwrap(p.shape("Own 9")).id, from = p.mid("Own 9"), to = from + Point(x: 140, y: 90)
    p.drag(from: from, to: to, lift: false)
    XCTAssertEqual(p.desk.tables.count, 1, "a finger has it")
    p.life.up(1, at: to, time: p.now)
    var n = 0
    while n < 600 {
      p.pictures(1)
      n += 1
      if p.life.plan?.still ?? true { break }
      XCTAssertEqual(p.desk.tables.count, 1, "it slides on")
    }
    XCTAssertTrue(n > 1 && n < 600, "it slid on and came to rest: \(n)")
    p.pictures(WiringLife.looks)
    plan = try XCTUnwrap(p.life.plan)
    guard p.desk.tables.count == 2 else { return XCTFail("the desk was told \(p.desk.tables.count) times") }
    XCTAssertEqual(p.desk.song?.wiring, plan.kept)
    XCTAssertEqual(p.desk.tables[0].table, p.desk.tables[1].table, "the table is the same one")
    XCTAssertGreaterThan(try XCTUnwrap(p.desk.tables[1].lies[id]).far(from: try XCTUnwrap(p.desk.tables[0].lies[id])), 100)
    p.pictures(200)
    XCTAssertEqual(p.desk.tables.count, 2)
    // a module is tapped in the list: it waits on the table, and the song keeps that
    let row = try XCTUnwrap(p.life.list.rows.first { $0.isEffect })
    p.life.down(1, at: row.frame.mid, time: p.now)
    p.life.up(1, at: row.frame.mid, time: p.now + 0.05)
    p.pictures(WiringLife.looks * 4)
    let waits = try XCTUnwrap(p.shape(row.name))
    XCTAssertEqual(waits.lit, false)
    XCTAssertEqual(p.desk.song?.wiring?.table.things[waits.id]?.name, row.name)
    XCTAssertNotNil(p.desk.song?.wiring?.lies[waits.id])
    XCTAssertEqual(p.desk.song?.wiring, p.life.plan?.kept)
    XCTAssertTrue(p.desk.asked.isEmpty && p.desk.rows.isEmpty, "what waits is nothing a song says")
    XCTAssertEqual(says(p.desk.song), body)
    let told = p.desk.tables.count
    p.pictures(200)
    XCTAssertEqual(p.desk.tables.count, told)
    // the app is started again with that song: the table is as the hands left it, and the desk is asked for nothing
    let next = Page(p.desk.song)
    next.pictures(WiringLife.looks * 2)
    XCTAssertEqual(next.life.plan?.wiring, p.life.plan?.wiring)
    XCTAssertEqual(next.shape(row.name)?.lit, false)
    let lies = try XCTUnwrap(p.life.plan).layout.things, now = try XCTUnwrap(next.life.plan).layout.things
    XCTAssertEqual(Set(lies.keys), Set(now.keys))
    for (id, at) in lies { XCTAssertLessThan(try XCTUnwrap(now[id]).far(from: at), 1e-9, id) }
    next.pictures(200)
    XCTAssertTrue(next.desk.asked.isEmpty && next.desk.rows.isEmpty)
    XCTAssertLessThanOrEqual(next.desk.tables.count, 1, "at most once, for a place that is a hair off")
    XCTAssertEqual(says(next.desk.song), body)
  }

  func testThePageThatLeavesTellsTheDeskWhereThingsLie() throws {
    let body = try song(), q = Page(body)
    q.pictures(WiringLife.looks + 1)
    XCTAssertEqual(q.desk.tables.count, 1)
    // a thing is moved, and before the song is looked at again the page is gone from the screen (another tab, the app
    // is put away): the desk has the table as it is now
    q.drag(from: q.mid("Own 12"), to: q.mid("Own 12") + Point(x: 60, y: 120))
    q.pictures(3)
    XCTAssertEqual(q.desk.tables.count, 1)
    XCTAssertEqual(q.life.plan?.still, false)
    q.life.rest(q.desk)
    XCTAssertEqual(q.desk.tables.count, 2)
    XCTAssertEqual(q.desk.song?.wiring, q.life.plan?.kept)
    q.life.rest(q.desk)
    XCTAssertEqual(q.desk.tables.count, 2, "what it has is not told again")
    // (not while a finger is on the table)
    q.pictures(120)
    let told = q.desk.tables.count
    q.drag(from: q.mid("Own 20"), to: q.mid("Own 20") + Point(x: 80, y: 40), lift: false)
    XCTAssertNotEqual(q.life.plan?.kept, q.desk.song?.wiring, "the thing in the hand lies elsewhere by now")
    q.life.rest(q.desk)
    XCTAssertEqual(q.desk.tables.count, told)
    q.life.cancel(1)
    // (nor a table that is not the song's any more: something else changed the song, and the page left before the
    // song was looked at again. Back on the screen, the song is laid, and the desk has that table)
    q.pictures(120)
    q.drag(from: q.mid("Own 20"), to: q.mid("Own 20") + Point(x: -50, y: 30))
    q.pictures(3)
    XCTAssertEqual(q.life.plan?.still, false)
    let sofar = q.desk.tables.count
    XCTAssertNotEqual(q.life.plan?.kept, q.desk.song?.wiring)
    q.desk.song?.stage.sounds[2] = 33
    q.life.rest(q.desk)
    XCTAssertEqual(q.desk.tables.count, sofar)
    q.pictures(WiringLife.looks * 6)
    XCTAssertNotNil(q.shape("Own 33"))
    XCTAssertEqual(q.desk.song?.wiring, q.life.plan?.kept)
    XCTAssertTrue(q.desk.asked.isEmpty && q.desk.rows.isEmpty)
    // (nor a table that says what no song has yet: that is written first, when the page is back)
    q.pictures(120)
    let before = q.desk.tables.count
    q.drag(from: q.corner("Left pad", 3), to: q.mid("Own 9"), andBetween: false)
    XCTAssertTrue(try XCTUnwrap(q.life.plan).changed)
    q.life.rest(q.desk)
    XCTAssertEqual(q.desk.tables.count, before)
    XCTAssertTrue(q.desk.asked.isEmpty)
    q.pictures(WiringLife.looks * 6)
    XCTAssertEqual(q.desk.asked, [[.second(0, "own/9")]])
    XCTAssertEqual(q.desk.song?.wiring, q.life.plan?.kept)
    // a page that was never drawn has nothing to tell
    let never = Page(body)
    never.life.rest(never.desk)
    never.life.rest()
    XCTAssertTrue(never.desk.tables.isEmpty)
  }

  func testAnotherSongIsLaidAsItsOwnTable() throws {
    let body = try song(), p = Page(body)
    p.pictures(2)
    // a module waits on this song's table, and the keys' sound lies elsewhere
    let row = try XCTUnwrap(p.life.list.rows.first { $0.isEffect })
    p.life.down(1, at: row.frame.mid, time: p.now)
    p.life.up(1, at: row.frame.mid, time: p.now + 0.05)
    p.drag(from: p.mid("Own 9"), to: p.mid("Own 9") + Point(x: 100, y: 150))
    p.pictures(WiringLife.looks * 6)
    let first = try XCTUnwrap(p.desk.song), left = try XCTUnwrap(p.life.plan)
    XCTAssertEqual(first.wiring, left.kept)
    XCTAssertNotNil(first.wiring?.table.things.values.first { $0.name == row.name })
    // another song is opened: the desk has it, and tells the page. Its table is its own: nothing of the first song's
    // waits on it, and it lies as a song is laid that kept no table
    var second = try song()
    second.stage.sounds = [5, 6, 7, 8]
    p.desk.song = second
    p.life.forget()
    XCTAssertNil(p.life.plan)
    XCTAssertEqual(p.life.words, "")
    p.pictures(WiringLife.looks + 1)
    XCTAssertNil(p.shape(row.name), "what waited on the other song's table is that song's")
    XCTAssertEqual(p.life.plan?.shapes.map { $0.name }.sorted(), ["Fourth", "Keys", "Left pad", "Out", "Own 5", "Own 6", "Own 7", "Own 8", "Right pad"])
    let fresh = Page(second)
    fresh.pictures(2)
    XCTAssertEqual(p.life.plan?.shapes, fresh.life.plan?.shapes)
    XCTAssertEqual(p.desk.shown, "")
    XCTAssertTrue(p.desk.asked.isEmpty && p.desk.rows.isEmpty)
    // the first one is opened again: its table is as it was left
    p.desk.song = first
    p.life.forget()
    p.pictures(WiringLife.looks + 1)
    XCTAssertEqual(p.life.plan?.wiring, left.wiring)
    XCTAssertEqual(p.shape(row.name)?.lit, false)
    for (id, at) in left.layout.things { XCTAssertLessThan(try XCTUnwrap(p.life.plan?.layout.things[id]).far(from: at), 1e-9, id) }
    XCTAssertTrue(p.desk.asked.isEmpty && p.desk.rows.isEmpty)
    // a finger that was carrying a module across from the list when the other song came has nothing in it
    let other = try XCTUnwrap(p.life.list.rows.first { $0.isEffect && $0.name != row.name })
    p.life.down(3, at: other.frame.mid, time: p.now)
    p.life.moved(3, at: other.frame.mid + Point(x: 300, y: 0), time: p.now + 0.1)
    XCTAssertEqual(p.life.list.carried.count, 1)
    p.desk.song = second
    p.life.forget()
    XCTAssertTrue(p.life.list.carried.isEmpty)
    p.pictures(2)
    p.life.moved(3, at: other.frame.mid + Point(x: 320, y: 0), time: p.now)
    p.life.up(3, at: other.frame.mid + Point(x: 320, y: 0), time: p.now + 0.1)
    p.pictures(2)
    XCTAssertNil(p.shape(other.name))
    XCTAssertEqual(p.life.plan?.shapes.count, 9)
  }

  func testAStageThatDoesNotDoWhatItIsAskedHasItsSongOnTheTable() throws {
    let body = try song(), p = Page(body)
    p.desk.does = false
    p.pictures(2)
    p.drag(from: p.corner("Left pad", 3), to: p.mid("Own 9"))
    XCTAssertEqual(try XCTUnwrap(p.life.plan).strands.count, 5)
    p.pictures(1)
    XCTAssertEqual(p.desk.asked, [[.second(0, "own/9")]])
    // the song is as it was: a third of a second later the table says so again, and does not ask over and over
    p.pictures(WiringLife.looks + 1)
    XCTAssertEqual(try XCTUnwrap(p.life.plan).strands.count, 4, "the fiber that made nothing is gone")
    XCTAssertEqual(try XCTUnwrap(p.life.plan).wiring.inWords(), WiringPlan(song: body, seats: WiringLife.seats, says: { Wiring.Def(kind: .sound, type: $0, name: $0) }, surface: p.life.list.table).wiring.inWords().map { $0.replacingOccurrences(of: "own/", with: "Own ") })
    p.pictures(300)
    XCTAssertEqual(p.desk.asked.count, 1)
    XCTAssertEqual(p.desk.rows.count, 1)
    XCTAssertEqual(says(p.desk.song), body)
  }

  func testTheTimeThePageIsAwayIsNoneOfTheTables() throws {
    let body = try song()
    /// A page on which a fiber was just linked: its light is on its way.
    func linked() throws -> Page {
      let p = Page(body)
      p.pictures(2)
      p.drag(from: p.corner("Left pad", 3), to: p.mid("Own 9"))
      p.pictures(3)
      XCTAssertNotNil(try XCTUnwrap(p.life.plan).strands.first { $0.lit > 0 && $0.lit < 1 })
      return p
    }
    func after(_ p: Page, _ seconds: Double) -> WiringPlan? {
      p.now += seconds
      p.life.picture(p.now, p.size, p.desk)
      p.between()
      return p.life.plan
    }
    // five seconds with no picture are a tenth of a second to the table: it does not jump
    let long = try linked(), tenth = try linked()
    XCTAssertEqual(after(long, 5), after(tenth, 0.1))
    XCTAssertNotNil(long.life.plan?.strands.first { $0.lit < 1 }, "the light is still on its way")
    // the page was away meanwhile: no time at all
    let away = try linked(), still = try linked()
    away.life.rest()
    XCTAssertEqual(after(away, 5), after(still, 0))
    // a clock that goes backwards, or says nothing, moves nothing
    let back = try linked(), none = try linked(), same = try linked()
    XCTAssertEqual(after(back, -3), after(same, 0))
    none.life.picture(.nan, none.size, none.desk)
    none.between()
    XCTAssertEqual(none.life.plan, same.life.plan)
    XCTAssertEqual(after(none, 1.0 / 60), after(same, 1.0 / 60), "and the next picture counts from the last good one")
    // and a picture's own time does move it
    let moved = try linked(), lit = moved.life.plan?.strands.first { $0.lit < 1 }?.lit ?? 1
    XCTAssertGreaterThan(after(moved, 1.0 / 60)?.strands.first { $0.lit < 1 }?.lit ?? 0, lit)
  }

  func testThePageIsTurnedAndTheFingersAreTheLists() throws {
    let body = try song(), p = Page(body)
    p.pictures(2)
    // the iPad is turned: the list and the table have the page's new size, and all of the table is still on it
    p.size = Tabletop.Size(w: 700, h: 1100)
    p.pictures(1)
    XCTAssertEqual(p.life.list.page, p.size)
    XCTAssertEqual(p.life.list.table, Tabletop.Size(w: 700 - WiringList.width, h: 1100))
    for s in try XCTUnwrap(p.life.plan).shapes { XCTAssertTrue(s.frame.x >= 0 && s.frame.y >= 0 && s.frame.maxX <= 700 - WiringList.width && s.frame.maxY <= 1100, s.name) }
    // a module carried out of the list is set down where the finger lets go, in the table's own points
    let row = try XCTUnwrap(p.life.list.rows.first { $0.isEffect }), to = Point(x: 500, y: 900), before = try XCTUnwrap(p.life.plan).shapes.count
    p.drag(from: row.frame.mid, to: to)
    let dropped = try XCTUnwrap(p.shape(row.name))
    XCTAssertEqual(try XCTUnwrap(p.life.plan).shapes.count, before + 1)
    XCTAssertEqual(dropped.frame.mid, WiringList.onTable(to))
    // a finger that the page takes away (another app comes up) lets go of what it had
    p.life.down(3, at: p.mid("Keys"), time: p.now)
    XCTAssertFalse(try XCTUnwrap(p.life.plan).idle)
    p.life.cancel(3)
    XCTAssertTrue(try XCTUnwrap(p.life.plan).idle)
    // far away and back: everything is on the page again
    p.life.down(1, at: Point(x: 300, y: 1050), time: p.now)
    p.life.down(2, at: Point(x: 500, y: 1050), time: p.now)
    p.life.moved(1, at: Point(x: 900, y: 300), time: p.now + 0.1)
    p.life.moved(2, at: Point(x: 1900, y: 300), time: p.now + 0.1)
    p.life.up(1, at: Point(x: 900, y: 300), time: p.now + 0.2)
    p.life.up(2, at: Point(x: 1900, y: 300), time: p.now + 0.2)
    XCTAssertTrue(try XCTUnwrap(p.life.plan).shapes.contains { $0.frame.maxX > 700 - WiringList.width || $0.frame.maxY > 1100 }, "some of it is off the page now")
    p.life.seeAll()
    for s in try XCTUnwrap(p.life.plan).shapes { XCTAssertTrue(s.frame.x >= 0 && s.frame.y >= 0 && s.frame.maxX <= 700 - WiringList.width && s.frame.maxY <= 1100, s.name) }
  }
}
