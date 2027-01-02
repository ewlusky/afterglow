// ATELIER's screens without a screen: where everything stands in a window of any size, the line that says what to do, the
// settings that are kept, and that a layout drawn is the layout played. Nothing of Apple's here: it runs on Linux
// (linux.sh), where ATELIER's plain files are compiled as a module of their own.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import Foundation
import XCTest
import GlowCore
import GlowKit
@testable import Atelier

final class DeskTests: XCTestCase {
  // MARK: where everything stands

  /// Every iPad's screen less its bars, both ways up, and the windows beside another app.
  private static let windows: [(Double, Double)] = [
    (1133, 700), (1024, 724), (1080, 766), (1180, 776), (1194, 790), (1210, 790), (1366, 980), (1376, 988),
    (744, 1089), (768, 980), (810, 1036), (820, 1136), (834, 1150), (1024, 1322), (1032, 1332),
    (678, 980), (981, 980), (694, 790), (590, 776), (639, 980)
  ]

  func testEverythingFitsInEveryWindow() {
    for (w, h) in DeskTests.windows {
      for touched in [true, false] {
        let l = StageLayout(width: w, height: h, touched: touched), at = "\(Int(w))x\(Int(h)) \(touched)"
        let fixed = StageLayout.header + (l.lineBelow ? 44 : 0) + StageLayout.foot + StageLayout.names
        if l.wide {
          XCTAssertEqual(2 * l.margin + 2 * l.pad + 2 * StageLayout.gap + l.keysWidth, w, accuracy: 0.01, at)
          XCTAssertLessThanOrEqual(fixed + StageLayout.label + l.pad + l.art, h, at)
          XCTAssertGreaterThan(l.keysWidth, l.pad * 1.2, "the keys are the widest \(at)")
        } else {
          XCTAssertLessThanOrEqual(2 * l.margin + 2 * l.pad + StageLayout.gap, w, at)
          XCTAssertLessThanOrEqual(fixed + 2 * StageLayout.label + l.pad + l.keysHeight + l.art, h, at)
        }
        XCTAssertGreaterThan(l.art, 89, "the players have a floor \(at)")
        // (four pads a side on the glass, each as large as a finger)
        if touched { XCTAssertGreaterThanOrEqual(l.pad / 5, 44, "a finger's pads \(at)") }
        let whites = Keys.whites(width: l.keysWidth)
        XCTAssertGreaterThanOrEqual(whites, 8, at)
        XCTAssertGreaterThanOrEqual(l.keysWidth / Double(whites), 44, "a finger's keys \(at)")
      }
    }
  }

  // MARK: the bench

  /// The room its modules have in a window.
  private func bench(_ setup: BenchSetup, _ w: Double, _ h: Double, folded: Bool = false) -> (layout: BenchLayout, width: Double, room: Double) {
    let l = StageLayout(width: w, height: h, touched: true), width = w - 2 * l.margin
    let height = h - StageLayout.header - (l.lineBelow ? 44 : 0) - StageLayout.foot - 8, b = BenchLayout(setup, folded: folded, width: width, height: height)
    return (b, width, height - BenchLayout.bar - 8 - (setup.keys ? b.keysHeight + BenchLayout.gap : 0))
  }

  /// Every setup that comes ready, with keys along the foot and without, in every window: each module once, none lower than
  /// it can be, and nothing over the edge.
  func testEverySetupFitsInEveryWindow() {
    for (w, h) in DeskTests.windows {
      for ready in BenchBook.ready {
        for keys in [true, false] {
          var setup = ready
          setup.keys = keys
          for folded in [false, true] {
            let (l, width, room) = bench(setup, w, h, folded: folded), at = "\(ready.name) \(Int(w))x\(Int(h)) keys \(keys) folded \(folded)"
            let cells = l.screens.flatMap { $0.flatMap { $0 } }
            XCTAssertEqual(cells.map { $0.index }, Array(setup.slots.indices), at)
            XCTAssertEqual(Set(cells.map { $0.module }).count, cells.count, "none is there twice \(at)")
            for c in cells { XCTAssertGreaterThanOrEqual(c.height + 0.01, c.module.least(c.face), "\(c.module) \(at)") }
            for s in l.screens {
              let n = Double(s.count)
              XCTAssertTrue(s.count == 1 || (width - (n - 1) * BenchLayout.gap) / n >= BenchLayout.column, at)
              for c in s { XCTAssertLessThanOrEqual(c.reduce(0) { $0 + $1.height } + Double(c.count - 1) * BenchLayout.gap, room, at) }
            }
          }
        }
      }
    }
  }

  /// The sounds give their very place to what is behind them: nothing else moves under anybody's hand.
  func testFoldingTheSoundsMovesNothingElse() {
    for (w, h) in DeskTests.windows {
      for setup in BenchBook.ready where setup.has(.sounds) {
        let open = bench(setup, w, h).layout, away = bench(setup, w, h, folded: true).layout
        let a = open.screens.map { $0.map { $0.map { $0.height } } }, b = away.screens.map { $0.map { $0.map { $0.height } } }
        XCTAssertEqual(a, b, setup.name)
        XCTAssertNil(away.screen(of: .sounds))
        XCTAssertEqual(away.screen(of: setup.behind!.module), open.screen(of: .sounds))
      }
    }
  }

  /// On the smallest iPad on its side the first setup has the sounds, what alters one, the effects and the chords in sight at once.
  func testTheFirstSetupOnASmallIPad() {
    let l = bench(BenchBook.ready[0], 1133, 700).layout
    XCTAssertEqual(l.modules(on: 0), [.sounds, .shape, .effects, .chords])
    XCTAssertEqual(l.modules(on: 1), [.arp, .mixer])
  }

  func testModulesAreSwapped() {
    var s = BenchBook.ready[0]
    s.put(.chords, at: 0)
    XCTAssertEqual(s.slots.map { $0.module }, [.chords, .shape, .effects, .sounds, .arp, .mixer], "two that are there change places")
    XCTAssertTrue(s.slots[0].alone, "a place stays as wide as it was")
    s.put(.leftPad, at: 1)
    XCTAssertFalse(s.has(.shape))
    XCTAssertEqual(s.behind?.module, .loops)
    s.add(.loops)
    XCTAssertEqual(s.behind?.module, .shape, "what is on the bench is not behind it as well")
    s.setBehind(.sounds)
    s.setBehind(.arp)
    XCTAssertEqual(s.behind?.module, .shape)
    s.look(.rings, at: 0)
    XCTAssertEqual(s.slots[0].face, .settings, "a look that the module has not")
    for m in BenchModule.allCases { s.add(m) }
    XCTAssertNil(s.behind)
    XCTAssertFalse(bench(s, 1133, 700, folded: true).layout.screens.isEmpty)
    for _ in 0..<20 { s.remove(at: 0) }
    XCTAssertEqual(s.slots.count, 1)
  }

  func testSetupsAreKept() throws {
    let name = "bench-tests-\(getpid())", store = try XCTUnwrap(UserDefaults(suiteName: name))
    defer { store.removePersistentDomain(forName: name) }
    XCTAssertNil(BenchBook.kept(in: store))
    var b = BenchBook()
    b.change { $0.look(.field, at: 1) }
    XCTAssertTrue(b.isChanged)
    b.choose("loops")
    XCTAssertFalse(b.isChanged)
    b.choose("play")
    XCTAssertEqual(b.now.slots[1].face, .field, "it keeps what was changed in it")
    b.copy(as: "  Friday  ", id: "x")
    XCTAssertEqual(b.now.name, "Friday")
    XCTAssertEqual(b.now.slots[1].face, .field)
    b.keep(in: store)
    XCTAssertEqual(BenchBook.kept(in: store), b)
    b.delete()
    XCTAssertEqual(b.now, BenchBook.ready[0], "as it came")
    b.delete()
    XCTAssertEqual(b.all, BenchBook.ready)

    // what a later version kept: a module, a look and a setup that this one does not know
    let later = """
    {"on":"y","own":[{"id":"y","name":"Y","slots":[{"module":"theremin","face":"plain"},{"module":"arp","face":"cogs","alone":true},{"module":"arp"}],"picked":"gong"},
    {"id":"z","name":"Z","slots":[{"module":"theremin"}]}]}
    """
    store.set(Data(later.utf8), forKey: "desk.bench.v1")
    let got = try XCTUnwrap(BenchBook.kept(in: store))
    XCTAssertEqual(got.own.count, 1)
    XCTAssertEqual(got.now.slots, [BenchSlot(.arp, alone: true)])
  }

  /// The arp's rows: all of the longest pattern fits the list, within its edges, and the step that plays is lit.
  func testTheArpAsRowsOfSteps() {
    let rings = [ArpRing(on: true, steps: 32, hits: .max), ArpRing(on: true, steps: 7, hits: 0b1010101), ArpRing(on: false, steps: 16, hits: 1)]
    func drawn(_ at: [Int]) -> [LightShape] {
      var list = LightList(room: ArpLight.room)
      ArpLight.rows(rings, at: at, fresh: [1, 1, 1], width: 330, height: 80, ink: .sky, in: &list)
      return list.shapes
    }
    let still = drawn([]), plays = drawn([3, 1, 0])
    XCTAssertEqual(still.count, 32 + 7 + 16)
    XCTAssertEqual(plays.count, still.count + 1, "a note that is played shines, a rest does not")
    XCTAssertLessThan(plays.count, ArpLight.room)
    for s in still {
      XCTAssertTrue(s.centre.x - s.extent.x >= 0 && s.centre.x + s.extent.x <= 330 && s.centre.y - s.extent.y >= 0 && s.centre.y + s.extent.y <= 80)
    }
  }

  /// What is read on ATELIER's dark glass can be read (as LookTests asks of the iPhone's page).
  func testWordsCanBeReadOnTheGlass() {
    for ink in Ink.of + Ink.effects + [Ink.bone] {
      for ground in [Ink.table, Ink.board, Ink.raised, ink.panel, ink.button] { XCTAssertGreaterThan(Ink.cream.contrast(ground), 4.5) }
      for ground in [Ink.table, ink.panel] {
        XCTAssertGreaterThan(ink.say.contrast(ground), 4.5)
        XCTAssertGreaterThan(Ink.quiet.contrast(ground), 4.5)
        XCTAssertGreaterThan(Ink.dim.contrast(ground), 4.5)
      }
      XCTAssertGreaterThan(Ink.onLight.contrast(ink.high), 4.5)
    }
  }

  // MARK: the line

  private func stage() throws -> StageGuide.Moment {
    var m = StageGuide.Moment()
    let engine = try XCTUnwrap(GlowEngine())
    m.names = ["Glass Harp", "Night Keys", "Low Tide", "Paper Kit"]
    m.picture = GlowStage(engine: engine, keep: nil).picture()
    m.picture.playing = true
    m.live = m.picture.live
    m.key = "A minor"
    return m
  }

  func testTheLineSaysWhatHappens() throws {
    var m = try stage()
    XCTAssertEqual(StageGuide.line(m).small, "Play any of them. Tap a name to change its sound.")
    m.live.playedLast = 0
    XCTAssertEqual(StageGuide.line(m).small, "Tap Record and play: it becomes a loop.")
    m.played = true
    XCTAssertEqual(StageGuide.line(m).small, "Like that? Tap Keep that and it goes round.")
    m.played = false

    // a change to the loops, and the way back beside it
    m.picture.canUndo = true
    (m.picture.saidCode, m.picture.saidArgument) = (13, 0)
    XCTAssertEqual(StageGuide.line(m).big, "All loops are gone.")
    XCTAssertNil(StageGuide.offer(m), "Undo stands at the foot")
    (m.picture.saidCode, m.picture.saidArgument) = (25, 1 << 9 | 1 << 10 | 1 << 11)
    m.picture.canRedo = true
    XCTAssertEqual(StageGuide.offer(m), .redo)
    (m.picture.saidCode, m.picture.saidArgument) = (23, 2 << 8 | 88 << 16)
    m.picture.tempoBefore = 100
    XCTAssertEqual(StageGuide.offer(m), .stay(100))
    m.note = "A pack is there."
    XCTAssertNil(StageGuide.offer(m), "the line tells of something else")
    m.note = ""
    m.picture.saidCode = 0
    XCTAssertNil(StageGuide.offer(m))

    m.picture.recording = 0
    m.picture.strips[0].loop.state = .armed
    m.live.countIn = 3
    XCTAssertEqual(StageGuide.line(m).big, "Recording Glass Harp in 3")
    m.live.countIn = 0
    XCTAssertEqual(StageGuide.line(m).big, "Get ready")

    m.picture.strips[0].loop.state = .recording
    m.live.bars = [2, 0, 0, 0]
    XCTAssertEqual(StageGuide.line(m).big, "Recording Glass Harp, bar 2")
    XCTAssertEqual(StageGuide.line(m).tone, .records)
    m.picture.strips[0].loop.closesAt = 4
    XCTAssertEqual(StageGuide.line(m).big, "Glass Harp loops by itself in 3 bars")
    XCTAssertEqual(StageGuide.line(m).small, "Keep playing: it will be 4 bars long.")
    XCTAssertEqual(StageGuide.state(0, m, chords: false, arp: false), "Recording, 3 bars left")
    m.live.bars[0] = 4
    XCTAssertEqual(StageGuide.line(m).big, "Glass Harp loops by itself after this bar")

    m.picture.strips[0].loop.state = .layering
    m.picture.strips[0].loop.layers = 1
    XCTAssertEqual(StageGuide.line(m).big, "Adding layer 2 to Glass Harp")
  }

  /// Record for a second player while the first is recorded: the line says when the first closes and who is next.
  func testWhoRecordsNextIsTold() throws {
    var m = try stage()
    m.picture.recording = 0
    m.picture.strips[0].loop.state = .recording
    m.picture.strips[0].loop.closesAt = 4
    m.live.bars = [2, 0, 0, 0]
    m.picture.next = GlowStage.Next(closing: 0, asked: 1, was: .recording)
    XCTAssertEqual(StageGuide.line(m).big, "Glass Harp loops by itself in 3 bars")
    XCTAssertEqual(StageGuide.line(m).small, "Then Night Keys records by itself.")
    m.live.bars = [4, 0, 0, 0]
    XCTAssertEqual(StageGuide.line(m).big, "Glass Harp loops by itself after this bar")
    m.picture.strips[0].loop.state = .layering
    m.picture.next = GlowStage.Next(closing: 0, asked: 1, was: .layering)
    XCTAssertEqual(StageGuide.line(m).big, "Glass Harp’s layer ends after this bar")
    // (called off: the first is recorded as before)
    m.picture.next = nil
    XCTAssertTrue(StageGuide.line(m).big?.hasPrefix("Adding layer") ?? false)
  }

  // MARK: the loops

  func testNothingInTheFootStandsOnAnotherThing() {
    for (w, h) in DeskTests.windows {
      let l = StageLayout(width: w, height: h, touched: true), inside = w - 2 * l.margin, at = "\(Int(w))x\(Int(h))"
      XCTAssertGreaterThanOrEqual(l.footSide, 44, at)
      if w < 700 {
        XCTAssertLessThanOrEqual(l.footWords + l.footButtons, inside, at)
        continue
      }
      let beside = (inside - l.footButtons) / 2
      XCTAssertLessThanOrEqual(l.footWords, beside - 10, "the bars \(at)")
      if let fader = l.footMix {
        XCTAssertLessThanOrEqual(fader + StageLayout.mixSign, beside - 19, "the whole mix \(at)")
        XCTAssertGreaterThanOrEqual(fader, 110, at)
      }
    }
    XCTAssertNotNil(StageLayout(width: 1133, height: 700, touched: true).footMix, "an iPad mini has room for the whole mix")
  }

  func testTheLoopsPageFitsInEveryWindow() {
    for (w, h) in DeskTests.windows {
      let page = StageLayout(width: w, height: h, touched: true), width = w - 2 * page.margin
      let height = h - StageLayout.header - (page.lineBelow ? 44 : 0) - StageLayout.foot - 8
      for parts in 1...Parts.most {
        let l = LoopsLayout(width: width, height: height, parts: parts), at = "\(Int(w))x\(Int(h)), \(parts) parts"
        XCTAssertEqual(l.main + l.shown + l.side + 2 * LoopsLayout.between, width, accuracy: 0.01, at)
        XCTAssertLessThanOrEqual(l.rows + LoopsLayout.over + LoopsLayout.foot, height + 0.01, at)
        XCTAssertGreaterThanOrEqual(l.row, 44, at)
        XCTAssertGreaterThanOrEqual(l.tile, 44, at)
        XCTAssertGreaterThan(l.main - l.faces, 130, "the loop that plays can be read \(at)")
        XCTAssertGreaterThanOrEqual(l.shown, min(l.whole, 2 * (l.tile + LoopsLayout.column)), at)
        if l.shown < l.whole {
          let cut = l.shown.truncatingRemainder(dividingBy: l.tile + LoopsLayout.column)
          XCTAssertTrue(cut > 10 && cut < l.tile - 5, "a column is cut in its middle, \(at): \(cut)")
        }
      }
    }
  }

  /// The loops as a module of the bench, a column wide: what stands in it fits, and the long tiles stay long enough for words.
  func testTheLoopsFitAModule() {
    for width in stride(from: BenchLayout.column - 24, through: 760, by: 4) {
      for parts in 1...Parts.most {
        let l = LoopsLayout(width: width, height: 266, parts: parts), at = "\(width), \(parts) parts"
        XCTAssertEqual(l.main + l.side + (l.tiles ? l.shown + 2 * LoopsLayout.between : LoopsLayout.between), width, accuracy: 0.01, at)
        XCTAssertGreaterThan(l.main - l.faces, 130, at)
        XCTAssertEqual(l.tiles, l.shown > 0, at)
        XCTAssertLessThanOrEqual(l.rows + LoopsLayout.over + LoopsLayout.foot, 266.01, at)
      }
    }
  }

  func testTheLineBeforeOtherLoopsComeIn() throws {
    var m = try stage()
    m.page = .loops
    XCTAssertEqual(StageGuide.line(m).small, "Tap a row to record it, or for what its loop can do.")
    for t in 0..<2 {
      m.picture.strips[t].slots.bars[0] = 2
      m.picture.strips[t].slots.bars[1] = 4
      m.picture.strips[t].loop.state = .playing
      m.picture.strips[t].loop.bars = 2
    }
    XCTAssertTrue(StageGuide.line(m).small.contains("whole part"))
    XCTAssertLessThan(StageGuide.line(m).small.count, 62)
    // one of them
    m.picture.strips[1].slots.queued = 1
    m.live.beatsToSwitch = 2.3
    XCTAssertEqual(StageGuide.line(m).big, "Loop B in 3 beats")
    XCTAssertTrue(StageGuide.line(m).small.contains("Night Keys"))
    // a part of the song
    m.picture.strips[0].slots.queued = 1
    XCTAssertEqual(StageGuide.line(m).big, "B in 3 beats")
    m.live.letters.next = 1
    m.live.letters.asked = .end
    m.live.letters.beatsToGo = 11.2
    XCTAssertEqual(StageGuide.line(m).big, "B when A ends")
    m.live.letters.beatsToGo = 1.2
    XCTAssertEqual(StageGuide.line(m).big, "B in 2 beats")
    m.live.letters = GlowLetters()
    m.picture.strips[0].slots.queued = 3
    XCTAssertEqual(StageGuide.line(m).big, "New loops in 3 beats")
    // a new one at an empty place
    m.picture.strips[1].slots.queued = nil
    m.lays = 0
    XCTAssertEqual(StageGuide.line(m).big, "Recording Glass Harp in 3")
    // (the one being recorded is news, not what waits behind it)
    m.picture.recording = 0
    m.picture.strips[0].loop.state = .layering
    XCTAssertTrue(StageGuide.line(m).big?.hasPrefix("Adding layer") ?? false)
    XCTAssertEqual(Parts.beats(m.picture.sets, toGo: 2.3), 0)
  }

  /// The whole of it on the real engine: a tap on an empty place, and the new loop is recorded there on the bar line with no
  /// second tap; the first one waits with its notes and comes back with them; what was only played is kept beside them.
  func testANewLoopAtAnEmptyPlace() throws {
    let engine = try XCTUnwrap(GlowEngine()), stage = GlowStage(engine: engine, keep: nil), band = Band()
    var p = stage.picture(), clock = 1.0, made: [Int] = []
    stage.setTempo(240)                                  // (a bar a second)
    stage.setClick(3)                                    // (a recording starts at once)
    band.sets = { p.sets }
    band.now = { p.strips.map { s in
      var n = FaceLife.Now()
      n.amps = p.live.loud[s.track]
      n.peak = Double(p.live.peaks[s.track])
      n.loop = FaceLife.Loop(state: s.loop.state.face, bars: s.loop.bars, place: p.live.positions[s.track], laid: Double(p.live.bars[s.track]), target: s.loop.closesAt)
      n.running = p.playing
      return n
    } }
    band.lay = { stage.record(track: $0) }
    band.closed = { made.append($0) }
    /// Thirty pictures a second, as a screen has them.
    var l = [Float](repeating: 0, count: 1600), r = l
    func go(_ seconds: Double) {
      for _ in 0..<Int((seconds * 30).rounded()) {
        engine.pump()
        glow_render(engine.raw, &l, &r, 1600, 0)
        p = stage.picture()
        clock += 1.0 / 30
        band.step(clock)
      }
    }
    func play(_ note: Int) {
      stage.touch(.keys, finger: 0, note: note, on: true)
      go(0.3)
      stage.touch(.keys, finger: 0, note: note, on: false)
    }
    go(0.1)
    let low = p.strips[1].notes[3], high = p.strips[1].notes[10]
    stage.record(track: 1)
    play(low)
    go(0.5)
    stage.record(track: 1)
    go(2.4)
    XCTAssertEqual(p.strips[1].loop.state, .playing)
    XCTAssertEqual(made, [1])
    XCTAssertTrue(band.faces[1].ear.ring.contains { $0.notes[low] != nil })
    XCTAssertEqual(Parts.place(p.sets, 1, 1), .free(first: true))

    // the plus beside it
    band.shelf.lay(1, 1)
    stage.queue(track: 1, slot: 1)
    var waited = 0
    while p.recording != 1, waited < 60 {
      go(1.0 / 30)
      waited += 1
      if p.recording != 1, p.strips[1].slots.queued == 1 { XCTAssertEqual(Parts.place(p.sets, 1, 1), .comes(lays: true)) }
    }
    XCTAssertLessThan(waited, 36, "a bar is thirty pictures")
    XCTAssertEqual(p.strips[1].slots.at, 1)
    XCTAssertEqual(p.strips[1].loop.state, .recording, "with no second tap")
    XCTAssertEqual(Parts.place(p.sets, 1, 0), .waits)
    XCTAssertTrue(band.shelf.drawn[1][0]?.contains { $0.notes[low] != nil } ?? false, "it waits with its notes")
    play(high)
    go(0.4)
    stage.record(track: 1)
    go(2.4)
    XCTAssertEqual(p.strips[1].slots.playing, 1)
    XCTAssertTrue(band.faces[1].ear.ring.contains { $0.notes[high] != nil })
    XCTAssertFalse(band.faces[1].ear.ring.contains { $0.notes[low] != nil })

    // the first part again, by its number
    stage.queueSet(0)
    go(1.2)
    XCTAssertEqual(p.strips[1].slots.playing, 0)
    XCTAssertTrue(Parts.plays(p.sets, 0))
    XCTAssertTrue(band.faces[1].ear.ring.contains { $0.notes[low] != nil }, "it came back as it was heard")
    XCTAssertTrue(band.shelf.drawn[1][1]?.contains { $0.notes[high] != nil } ?? false)

    // played, not recorded: it is kept in the next place
    play(high + 2)
    XCTAssertEqual(stage.keep(track: 1), 2)
    go(0.1)
    XCTAssertEqual(p.saidCode, 23)
    XCTAssertEqual(p.saidArgument & 3, 1)
    XCTAssertEqual(Parts.place(p.sets, 1, 2), .waits)
    XCTAssertEqual(Parts.rows(p.sets), 4)
    // and Undo, for the player who was kept, lets it go
    stage.undo(track: 1)
    go(0.1)
    XCTAssertEqual(Parts.place(p.sets, 1, 2), .free(first: true))
    XCTAssertEqual(p.strips[1].loop.layers, 1, "the loop that plays stays")
  }

  /// Whatever the state, there is something to read, and it has room: about 60 letters fit beside the tabs of the smallest
  /// iPad on its side.
  func testEveryPageAndPanelHasItsLine() throws {
    let panels: [StagePanel?] = [nil, .sounds, .layouts(.left), .layouts(.right), .song, .songs, .instruments]
    for page in StagePage.allCases {
      for panel in panels {
        for front in 0..<4 {
          var m = try stage()
          m.page = page
          m.panel = panel
          m.front = front
          let l = StageGuide.line(m)
          XCTAssertFalse((l.big ?? "").isEmpty && l.small.isEmpty)
          XCTAssertLessThan(l.small.count, 62, l.small)
          XCTAssertLessThan((l.big ?? "").count, 48)
        }
      }
    }
    for code in 0..<30 {
      for arg in [0, 1, 0x12, 0x33] {
        var m = try stage()
        m.picture.saidCode = code
        m.picture.saidArgument = arg
        let l = StageGuide.line(m)
        XCTAssertFalse((l.big ?? "").isEmpty && l.small.isEmpty, "message \(code)")
      }
    }
  }

  func testWhatAPlayerDoes() throws {
    var m = try stage()
    XCTAssertEqual(StageGuide.state(1, m, chords: false, arp: false), "No loop")
    XCTAssertEqual(StageGuide.state(1, m, chords: true, arp: true), "Chords and arp on")
    m.picture.strips[1].loop.state = .playing
    m.picture.strips[1].loop.bars = 4
    m.live.bars = [0, 3, 0, 0]
    XCTAssertEqual(StageGuide.state(1, m, chords: true, arp: false), "Bar 3 of 4")
    m.picture.strips[1].muted = true
    XCTAssertEqual(StageGuide.state(1, m, chords: false, arp: false), "Muted")
    m.away = [2]
    m.loading = "Low Tide"
    XCTAssertEqual(StageGuide.state(2, m, chords: false, arp: false), "On its way")
    XCTAssertEqual(StageGuide.line(m).small, "Low Tide is on its way.")
    m.single = [3]
    XCTAssertEqual(StageGuide.state(3, m, chords: true, arp: false), "No loop", "no chord comes out of one note at a time")
  }

  // MARK: the wheel

  /// Every place of the wheel is somebody's, and a finger in the middle of a chord plays that chord.
  func testAFingerPlaysTheChordUnderIt() {
    let wheel = ChordWheel(key: 9, scale: [0, 2, 3, 5, 7, 8, 10])
    for s in wheel.spots {
      XCTAssertEqual(wheel.near(s.x, s.y), s.id)
      XCTAssertEqual(wheel.near(s.x + s.radius * 0.5, s.y - s.radius * 0.5), s.id, "off the middle of \(s.id)")
    }
    XCTAssertNil(wheel.near(0, 0), "the middle of the wheel is nobody's")
  }

  /// The notes that sound on a track, as pitch classes.
  private func tones(_ snap: [Float], track: Int) -> Set<Int> {
    var out: Set<Int> = []
    for v in 0..<16 where snap.count > 16 + v * 8 + 5 && Int(snap[16 + v * 8]) == track && snap[16 + v * 8 + 5] > 0 { out.insert(Int(snap[16 + v * 8 + 2].rounded()) % 12) }
    return out
  }

  /// Whatever the key, the scale and the player's own chords are: what the wheel says is what is heard; and what may go
  /// into a loop is what the loop will play again, by the player's chords alone.
  func testTheWheelPlaysWhatItSays() throws {
    var open = 0, shut = 0
    for (key, scale) in [(0, 0), (9, 1), (7, 9), (4, 14), (11, 18)] {
      for (type, shape, chords) in [(0, 1, true), (0, 0, true), (1, 1, true), (2, 1, false)] {
        let engine = try XCTUnwrap(GlowEngine()), t = 1
        engine.set(GS_KEY, 0, Float(key))
        engine.set(GS_SCALE, 0, Float(scale))
        engine.set(GS_CH_ON, t, chords ? 1 : 0)
        engine.set(GS_CH_TYPE, t, Float(type))
        engine.set(GS_CH_CPLX, t, Float(shape))
        engine.source(GlowStage.surface(.keys), track: t)
        // (a sound that is over soon)
        engine.set(GS_SOUND, t, Float(try XCTUnwrap((0..<engine.builtinCount).first { engine.soundName($0) == "CHIP PLUCK" })))
        _ = render(engine)
        var d = Dials(reading: engine).tracks[t]
        XCTAssertEqual(d.type, type)
        let wheel = ChordWheel(key: key, scale: NoteLook(engine: engine, track: t).scale)
        for s in wheel.spots {
          for laying in [false, true] {
            d = Dials(reading: engine).tracks[t]
            let way = ChordWay.of(s.kind, root: s.root, track: t, d, laying: laying, engine), at = "\(key) \(scale) \(type) \(shape) \(chords): \(s.root) \(s.kind) \(way)"
            let note = ChordWheel.note(s.root, from: 48)
            var notes = [note]
            if way == .cannot {
              shut += 1
              XCTAssertTrue(laying && chords, at)
              continue
            }
            if laying { open += 1 }
            if way == .notes { notes = s.kind.notes.map { note + $0 } }
            if laying && chords { XCTAssertEqual(way, .own, at) }
            if way == .own && !laying { engine.set(GS_CH_ON, t, 1) }
            if case .set(let k, let size) = way {
              engine.set(GS_CH_ON, t, 1)
              engine.set(GS_CH_TYPE, t, Float(k))
              engine.set(GS_CH_CPLX, t, Float(size))
            }
            for (i, n) in notes.enumerated() { engine.midi(.screen, from: GlowStage.surface(.keys), pad: true, 0x90 | (1 + i), n, 90) }
            engine.set(GS_CH_ON, t, chords ? 1 : 0)
            engine.set(GS_CH_TYPE, t, Float(type))
            engine.set(GS_CH_CPLX, t, Float(shape))
            let heard = tones(render(engine, 1200), track: t)
            // (a player set to fifths plays fifths into its loop)
            let want = laying && chords && shape == 0 ? s.tones.subtracting([(s.root + s.kind.notes[1]) % 12]) : s.tones
            XCTAssertEqual(heard, want, at)
            for (i, n) in notes.enumerated() { engine.midi(.screen, from: GlowStage.surface(.keys), pad: true, 0x80 | (1 + i), n, 64) }
            _ = render(engine, 36000)
          }
        }
      }
    }
    XCTAssertGreaterThan(open, 150)
    XCTAssertGreaterThan(shut, 50)
  }

  /// Any chord can have any shape, on the circle and in the key, whatever the player's own chords are: what is written on it
  /// is what is heard, and the player's settings stand as they were.
  func testAChordPlaysTheShapeItWasGiven() throws {
    for (key, scale) in [(0, 0), (9, 1), (4, 14), (2, 9)] {
      for (type, shape, chords) in [(0, 1, true), (0, 2, true), (2, 1, false), (6, 2, true)] {
        let engine = try XCTUnwrap(GlowEngine()), t = 1
        engine.set(GS_KEY, 0, Float(key))
        engine.set(GS_SCALE, 0, Float(scale))
        engine.set(GS_CH_ON, t, chords ? 1 : 0)
        engine.set(GS_CH_TYPE, t, Float(type))
        engine.set(GS_CH_CPLX, t, Float(shape))
        engine.source(GlowStage.surface(.keys), track: t)
        engine.set(GS_SOUND, t, Float(try XCTUnwrap((0..<engine.builtinCount).first { engine.soundName($0) == "CHIP PLUCK" })))
        _ = render(engine)
        let d = Dials(reading: engine).tracks[t], semitones = NoteLook(engine: engine, track: t).scale
        for inKey in [false, true] {
          for given in ChordShape.allCases {
            let bare = ChordWheel(key: key, scale: semitones, inKey: inKey)
            let shapes = Dictionary(uniqueKeysWithValues: bare.spots.map { ($0.place, given) })
            let wheel = ChordWheel(key: key, scale: semitones, shapes: shapes, inKey: inKey)
            for s in wheel.spots where s.id % 6 == 0 || inKey {
              let way = ChordWay.of(s.kind, root: s.root, track: t, d, laying: false, engine), at = "\(key) \(scale) \(type) \(shape) \(inKey) \(s.root) \(s.kind) \(way)"
              var held = Strikes()
              func send(_ status: Int, _ a: Int, _ b: Int, _ t: Int) { engine.midi(.screen, from: GlowStage.surface(.keys), pad: true, status, a, b) }
              way.play(s, on: engine, track: t, d) { held.down(1, $0, track: t, press: 45, velocity: 90, send: send) }
              let heard = tones(render(engine, 1200), track: t)
              if shape == 1 || s.kind.notes.count > 3 { XCTAssertEqual(heard, s.tones, at) } else { XCTAssertTrue(s.tones.isSubset(of: heard), at) }
              held.allUp(send: send)
              _ = render(engine, 24000)
              XCTAssertEqual(Dials(reading: engine).tracks[t], d, at)
            }
          }
        }
      }
    }
  }

  /// The strings are the held chord's notes, low to high; one is one note, whatever the player's chords are, and leaves the
  /// player's settings as they were.
  func testTheStringsAreTheChords() throws {
    let engine = try XCTUnwrap(GlowEngine()), t = 1
    engine.set(GS_CH_ON, t, 1)
    engine.set(GS_CH_CPLX, t, 3)
    engine.source(GlowStage.surface(.keys), track: t)
    engine.set(GS_SOUND, t, Float(try XCTUnwrap((0..<engine.builtinCount).first { engine.soundName($0) == "CHIP PLUCK" })))
    _ = render(engine)
    let d = Dials(reading: engine).tracks[t]
    for shape in ChordShape.allCases {
      let wheel = ChordWheel(key: 9, scale: [0, 2, 3, 5, 7, 8, 10], shapes: Dictionary(uniqueKeysWithValues: (0..<7).map { (100 + $0, shape) }), inKey: true)
      for s in wheel.spots {
        let notes = ChordStrings.notes(s)
        XCTAssertEqual(notes.count, ChordStrings.count)
        XCTAssertEqual(notes, Array(Set(notes)).sorted())
        XCTAssertEqual(Set(notes.map { $0 % 12 }), s.tones)
        XCTAssertLessThanOrEqual(try XCTUnwrap(notes.last), 96)
        var held = Strikes()
        func send(_ status: Int, _ a: Int, _ b: Int, _ t: Int) { engine.midi(.screen, from: GlowStage.surface(.keys), pad: true, status, a, b) }
        ChordStrings.play(notes[2], on: engine, track: t, d) { held.down(202, $0, track: t, press: 45, velocity: 90, send: send) }
        XCTAssertEqual(tones(render(engine, 1200), track: t), [notes[2] % 12])
        held.allUp(send: send)
        _ = render(engine, 24000)
        XCTAssertEqual(Dials(reading: engine).tracks[t], d)
      }
    }
  }

  /// Notes are named by their letters: no chord mixes sharps and flats, and a key's own chords are named as it is.
  func testChordsAreSpelled() {
    let major = [0, 2, 4, 5, 7, 9, 11], minor = [0, 2, 3, 5, 7, 8, 10]
    func said(_ key: Int, _ scale: [Int], _ step: Int, _ shape: ChordShape = .own, turn: Int = 0) -> String {
      let w = ChordWheel(key: key, scale: scale, shapes: [100 + step: shape], hands: [100 + step: ChordHand(turn: turn)], inKey: true), s = w.spots[step]
      return s.words(w.says(s)) + ": " + s.said(w.says(s))
    }
    XCTAssertEqual(said(3, minor, 0, .minorSeven, turn: 1), "E♭m7/G♭: G♭ B♭ D♭ E♭")
    XCTAssertEqual(said(3, minor, 2), "G♭: G♭ B♭ D♭")
    XCTAssertEqual(said(4, major, 2), "G♯m: G♯ B D♯")
    XCTAssertEqual(said(6, major, 0), "F♯: F♯ A♯ C♯")
    XCTAssertEqual(said(5, minor, 0), "Fm: F A♭ C")
    XCTAssertEqual(said(0, major, 0, .seven), "C7: C E G B♭")
    XCTAssertEqual(said(0, major, 0, .augmented), "C+: C E G♯")
    XCTAssertEqual(said(0, major, 0, .diminishedSeven), "C°7: C E♭ G♭ A")
    XCTAssertEqual(said(2, major, 0), "D: D F♯ A")
    for key in 0..<12 { for scale in [major, minor] { for step in 0..<7 { for shape in ChordShape.allCases {
      let s = said(key, scale, step, shape)
      if shape != .augmented && shape != .diminishedSeven && shape != .halfDiminished && shape != .diminished { XCTAssertFalse(s.contains("♯") && s.filter { $0 == "♭" }.count > (s.contains("♭5") ? 1 : 0), s) }
    } } } }
  }

  /// No inversion loses a note, and each has another one at the bottom: a chord built by hand may have a note twice, or a gap.
  func testAnInversionKeepsEveryNote() {
    XCTAssertEqual(ChordWheel.voiced([0, 4, 7], turn: 1, base: 48), [52, 55, 60])
    XCTAssertEqual(ChordWheel.voiced([0, 12], turn: 1, base: 48), [48, 60])
    XCTAssertEqual(ChordWheel.voiced([0, 14], turn: 1, base: 48), [50, 60])
    for made in [[0, 12], [0, 14], [0, 4, 7, 12], [0, 7, 12, 16], [0, 4, 7, 10, 14], [0, 28]] {
      var n = made
      for _ in 0..<12 {
        n = ChordWheel.voiced(n, turn: 1, base: 48).map { $0 - 48 }
        XCTAssertEqual(n.count, made.count, "\(made)")
        XCTAssertEqual(Set(n.map { $0 % 12 }), Set(made.map { $0 % 12 }))
        XCTAssertLessThanOrEqual(n.last! + 48, ChordKeys.high, "\(made)")
      }
    }
  }

  /// A chord is turned through its inversions in one place, built on the piano, and always called what it is.
  func testAChordIsChangedByHand() throws {
    let names = ["C", "C♯", "D", "E♭", "E", "F", "F♯", "G", "A♭", "A", "B♭", "B"], name = { (n: Int) in names[n] }
    var book = ChordBook()
    func home() -> ChordWheel.Spot { ChordWheel(key: 0, scale: [0, 2, 3, 5, 7, 8, 10], shapes: book.tracks[1], hands: book.hands[1], inKey: true).spots[0] }
    XCTAssertEqual(home().voiced, [48, 51, 55])
    XCTAssertTrue(book.edit(.shape(.minorSeven), home(), track: 1))
    XCTAssertEqual(home().words(name), "Cm7")
    for (notes, words, i) in [([51, 55, 58, 60], "Cm7/E♭", 1), ([55, 58, 60, 63], "Cm7/G", 2), ([58, 60, 63, 67], "Cm7/B♭", 3), ([48, 51, 55, 58], "Cm7", 0)] {
      XCTAssertTrue(book.edit(.turn, home(), track: 1))
      XCTAssertEqual(home().voiced, notes)
      XCTAssertEqual(home().words(name), words)
      XCTAssertEqual(home().inversion, i)
    }
    // (a triad has no third inversion: one that was there is the last there is)
    for _ in 0..<3 { _ = book.edit(.turn, home(), track: 1) }
    XCTAssertTrue(book.edit(.shape(.sus4), home(), track: 1))
    XCTAssertEqual(home().inversion, 2)
    XCTAssertTrue(book.edit(.reset, home(), track: 1))
    XCTAssertEqual(book, ChordBook())

    // key by key: what has a shape is kept as that shape, and the engine makes it
    XCTAssertTrue(book.edit(.key(51), home(), track: 1))
    XCTAssertEqual(home().words(name), "C5")
    XCTAssertTrue(book.edit(.key(53), home(), track: 1))
    XCTAssertEqual(home().shape, .sus4)
    XCTAssertFalse(home().byHand)
    XCTAssertTrue(book.edit(.key(62), home(), track: 1))
    XCTAssertTrue(home().byHand)
    XCTAssertEqual(home().voiced, [48, 53, 55, 62])
    XCTAssertEqual(home().said(name), "C F G D")
    // (it is kept, it goes along into another key, and it stays on the piano's keys)
    let name2 = "hand-tests-\(getpid())", store = try XCTUnwrap(UserDefaults(suiteName: name2))
    defer { store.removePersistentDomain(forName: name2) }
    book.keep(in: store)
    XCTAssertEqual(ChordBook.kept(in: store), book)
    let there = ChordWheel(key: 11, scale: [0, 2, 3, 5, 7, 8, 10], hands: book.hands[1], inKey: true).spots[0]
    XCTAssertEqual(there.voiced, [59, 64, 66, 73])
    // (a chord never loses its last note, and never has more than its most)
    for n in [53, 55, 62] { XCTAssertTrue(book.edit(.key(n), home(), track: 1)) }
    XCTAssertFalse(book.edit(.key(48), home(), track: 1))
    for n in 60..<67 { XCTAssertTrue(book.edit(.key(n), home(), track: 1)) }
    XCTAssertFalse(book.edit(.key(70), home(), track: 1))

    // a book from before has only shapes
    let old = try JSONEncoder().encode(["tracks": book.tracks])
    var was = try XCTUnwrap(JSONSerialization.jsonObject(with: old) as? [String: Any])
    was["inKey"] = true
    let read = try JSONDecoder().decode(ChordBook.self, from: JSONSerialization.data(withJSONObject: was))
    XCTAssertTrue(read.inKey)
    XCTAssertEqual(read.hands, ChordBook().hands)
  }

  func testWhatNotesAreCalled() {
    func called(_ notes: [Int], _ root: Int) -> String? { ChordName.of(notes, root: root).map { "\($0.root)" + $0.sign } }
    XCTAssertEqual(called([51, 55, 58, 60], 0), "0m7", "from the chord's own root")
    XCTAssertEqual(called([51, 55, 58, 60], 3), "36")
    XCTAssertEqual(called([48, 52, 55, 57], 0), "06")
    XCTAssertEqual(called([48, 52, 55, 57], 9), "9m7")
    XCTAssertEqual(called([48, 50, 55], 0), "0sus2")
    XCTAssertEqual(called([48, 50, 55], 7), "7sus4")
    XCTAssertEqual(called([53, 57, 60], 2), "5", "without its root it is another chord")
    XCTAssertEqual(called([48, 52, 55, 58, 62], 0), "09")
    XCTAssertEqual(called([48, 52], 0), "0(no 5)")
    XCTAssertNil(called([48, 49, 50], 0))
    // every shape has the name its button gives it
    for c in ChordShape.allCases { if let k = c.kind { XCTAssertEqual(called(k.notes.map { 48 + $0 }, 0), "0" + k.sign, "\(c)") } }
  }

  /// Every shape is met once on the way up and down, and the chord's own is in it.
  func testTheLadderHasEveryShape() {
    let w = ChordWheel(key: 0, scale: [0, 2, 4, 5, 7, 9, 11], inKey: true)
    for s in w.spots {
      let l = w.ladder(s)
      XCTAssertEqual(l.count, Set(l).count)
      XCTAssertEqual(Set(l), Set(ChordShape.allCases.filter { $0 == .own || $0.kind != s.bare }), "\(s.root)")
      XCTAssertEqual(l[(l.firstIndex(of: .own) ?? 0) - 1], .sus4)
    }
    XCTAssertEqual(w.ladder(w.spots[4]).drop { $0 != .own }.dropFirst().first, .seven, "the dominant has the small seventh")
    XCTAssertEqual(w.ladder(w.spots[0]).drop { $0 != .own }.dropFirst().first, .majorSeven)
  }

  /// A held chord that is changed keeps the notes both have; one the engine made of a single note is struck anew.
  func testAHeldChordChangesNoteByNote() {
    var held = Strikes(), sent: [(Int, Int)] = []
    let send: Strikes.Send = { status, a, _, _ in if status & 0xE0 == 0x80 { sent.append((status & 0xF0, a)) } }
    held.down(1, [48, 51, 55], track: 0, press: 45, velocity: 90, bare: true, send: send)
    sent = []
    held.change(1, to: [48, 52, 55, 58], track: 0, press: 45, velocity: 90, send: send)
    XCTAssertEqual(sent.map { $0.0 }, [0x80, 0x90, 0x90])
    XCTAssertEqual(sent.map { $0.1 }, [51, 52, 58])
    sent = []
    held.up(1, send: send)
    XCTAssertEqual(Set(sent.map { $0.1 }), [48, 52, 55, 58])
    held.down(1, [48], track: 0, press: 45, velocity: 90, send: send)
    sent = []
    held.change(1, to: [48, 52], track: 0, press: 45, velocity: 90, send: send)
    XCTAssertEqual(sent.map { $0.0 }, [0x80, 0x90, 0x90])
    held.allUp(send: send)
    XCTAssertTrue(held.isEmpty)
    let down = Strikes.strummed([48, 55, 51], -50)
    XCTAssertEqual(down.map { $0.note }, [55, 51, 48])
    XCTAssertEqual(down[2].after, 0.12, accuracy: 1e-9)
  }

  /// The engine plays an inverted chord and one built by hand as they stand on the piano, whatever the player's chords are.
  func testAChordMadeByHandIsHeard() throws {
    let engine = try XCTUnwrap(GlowEngine()), t = 1
    engine.set(GS_CH_ON, t, 1)
    engine.set(GS_CH_CPLX, t, 3)
    engine.source(GlowStage.surface(.keys), track: t)
    engine.set(GS_SOUND, t, Float(try XCTUnwrap((0..<engine.builtinCount).first { engine.soundName($0) == "CHIP PLUCK" })))
    _ = render(engine)
    let d = Dials(reading: engine).tracks[t]
    for hand in [ChordHand(turn: 1), ChordHand(turn: 2), ChordHand(notes: [0, 1, 7, 14]), ChordHand(notes: [4, 7, 12, 19])] {
      let s = ChordWheel(key: 0, scale: [0, 2, 4, 5, 7, 9, 11], hands: [100: hand], inKey: true).spots[0]
      XCTAssertEqual(ChordWay.of(s, track: t, d, laying: true, engine), .cannot, "a loop would play another chord")
      let way = ChordWay.of(s, track: t, d, laying: false, engine)
      XCTAssertEqual(way, .notes)
      var held = Strikes()
      func send(_ status: Int, _ a: Int, _ b: Int, _ t: Int) { engine.midi(.screen, from: GlowStage.surface(.keys), pad: true, status, a, b) }
      way.play(s, on: engine, track: t, d) { held.down(1, $0, track: t, press: 45, velocity: 90, bare: true, send: send) }
      XCTAssertEqual(tones(render(engine, 1200), track: t), s.tones)
      held.allUp(send: send)
      _ = render(engine, 24000)
      XCTAssertEqual(Dials(reading: engine).tracks[t], d)
    }
  }

  /// The whole chord is on the piano, with keys a finger can hit.
  func testThePianoShowsTheWholeChord() {
    for width in [280.0, 343, 420, 700] {
      for chord in [[48, 52, 55], [59, 62, 65, 69, 73], [58, 60, 63, 67], [48, 76]] {
        for moved in [-30, 0] {
          let b = ChordKeys.board(chord, width: width, moved: moved), keys = b.keys(width: width, height: 100).map { $0.note }
          if moved == 0 { XCTAssertTrue(Set(chord).isSubset(of: Set(keys)), "\(width) \(chord)") }
          XCTAssertTrue(KeyBoard.isWhite(b.low))
          XCTAssertGreaterThanOrEqual(b.low, ChordKeys.low)
          XCTAssertLessThanOrEqual(b.high, ChordKeys.high)
        }
      }
    }
  }

  /// ATELIER's piano stays where it is: the same keys from the same first one under every chord the wheel makes, turned any
  /// way, in any width, so that a chord is learnt by where it lies.
  func testThePianoStaysWhereItIs() {
    var boards = Set<[Int]>(), chords = 0
    for width in [336.0, 430, 700] {
      for root in 0..<12 {
        for shape in ChordShape.allCases {
          guard let kind = shape.kind else { continue }
          for turn in 0..<kind.notes.count {
            let chord = ChordWheel.voiced(kind.notes, turn: turn, base: ChordWheel.note(root, from: ChordWheel.base))
            let b = ChordKeys.board(chord, width: width, stays: true)
            boards.insert([b.low, b.whites])
            XCTAssertTrue(Set(chord).isSubset(of: Set(b.keys(width: width, height: 100).map { $0.note })), "\(width) \(chord)")
            chords += 1
          }
        }
      }
    }
    XCTAssertEqual(boards, [[ChordKeys.low, ChordKeys.stay]])
    XCTAssertEqual(chords, 3 * 12 * 69)
  }

  /// A chord built by hand above those keys brings more of them, and the first one still stays. One whose highest note is a
  /// black key gets the white key behind it, or it would not be there.
  func testAChordAboveThePianoBringsMoreKeys() {
    for (chord, whites) in [([77], 19), ([59, 62, 78], 19), ([72, 75, 80], 20), ([59, 62, 81], 20), ([48, 88], 24)] {
      let b = ChordKeys.board(chord, width: 430, stays: true)
      XCTAssertEqual(b.low, ChordKeys.low, "\(chord)")
      XCTAssertEqual(b.whites, whites, "\(chord)")
      XCTAssertTrue(Set(chord).isSubset(of: Set(b.keys(width: 430, height: 100).map { $0.note })), "\(chord)")
      XCTAssertLessThanOrEqual(b.high, ChordKeys.high)
    }
  }

  /// A finger still slides that piano along, by white keys, and no further than its last key.
  func testAFingerSlidesThePianoThatStays() {
    XCTAssertEqual(ChordKeys.board([48, 52, 55], width: 430, moved: 3, stays: true).low, 53)
    for moved in [-30, 3, 30] {
      let b = ChordKeys.board([48, 52, 55], width: 430, moved: moved, stays: true)
      XCTAssertEqual(b.whites, ChordKeys.stay)
      XCTAssertTrue(KeyBoard.isWhite(b.low))
      XCTAssertGreaterThanOrEqual(b.low, ChordKeys.low)
      XCTAssertLessThanOrEqual(b.high, ChordKeys.high)
    }
    XCTAssertEqual(ChordKeys.board([48, 52, 55], width: 430, moved: 30, stays: true).high, ChordKeys.high)
  }

  /// On keys that nothing moves, a chord that is not on them is shown whole octaves off, the nearest way, and says how many:
  /// a mark can tell.
  func testAChordOutOfReachIsShownOctavesOff() {
    let board = KeyBoard(low: 48, whites: 14)   // (C3 to B4)
    XCTAssertEqual(ChordKeys.shown([48, 52, 55], on: board), ChordKeys.Shown(notes: [48, 52, 55]))
    XCTAssertEqual(ChordKeys.shown([60, 64, 71], on: board), ChordKeys.Shown(notes: [60, 64, 71]))
    XCTAssertEqual(ChordKeys.shown([67, 71, 74], on: board), ChordKeys.Shown(notes: [55, 59, 62], octaves: -1))
    XCTAssertEqual(ChordKeys.shown([36, 40, 43], on: board), ChordKeys.Shown(notes: [48, 52, 55], octaves: 1))
    XCTAssertEqual(ChordKeys.shown([84, 88, 91], on: board), ChordKeys.Shown(notes: [60, 64, 67], octaves: -2))
    XCTAssertEqual(ChordKeys.shown([55, 52, 48, 52], on: board), ChordKeys.Shown(notes: [48, 52, 55]))
    XCTAssertEqual(ChordKeys.shown([], on: board), ChordKeys.Shown(notes: []))
    // (the black key on the last white one's shoulder is not there: C sharp 4 on keys that end with C4)
    XCTAssertEqual(ChordKeys.shown([57, 61], on: KeyBoard(low: 48, whites: 8)), ChordKeys.Shown(notes: [49, 57], octaves: 0, folded: [49]))
    XCTAssertEqual(ChordKeys.shown([49, 61], on: KeyBoard(low: 48, whites: 8)), ChordKeys.Shown(notes: [49]))
    // every chord of the wheel is somewhere on two octaves and a half, and whole
    for root in 0..<12 {
      for shape in ChordShape.allCases {
        guard let kind = shape.kind else { continue }
        for turn in 0..<kind.notes.count {
          let chord = ChordWheel.voiced(kind.notes, turn: turn, base: ChordWheel.note(root, from: ChordWheel.base))
          let s = ChordKeys.shown(chord, on: KeyBoard(low: 48, whites: 17))
          XCTAssertEqual(s.notes, chord.map { $0 + 12 * s.octaves }, "\(chord)")
          XCTAssertTrue(s.folded.isEmpty && abs(s.octaves) <= 1, "\(chord)")
        }
      }
    }
  }

  /// A chord wider than the keys: as much of it as can be stays together, and each note beyond comes onto a key of its name
  /// by itself, which is told too.
  func testAChordWiderThanTheKeysIsFolded() {
    let octave = KeyBoard(low: 48, whites: 7)   // (C3 to B3)
    XCTAssertEqual(ChordKeys.shown([52, 55, 60], on: octave), ChordKeys.Shown(notes: [48, 52, 55], octaves: 0, folded: [48]))
    // (as near as both are, down comes first; a note that comes onto a key the chord has anyway is no second one)
    XCTAssertEqual(ChordKeys.shown([64, 67, 72, 76], on: octave), ChordKeys.Shown(notes: [48, 52, 55], octaves: -1, folded: [48]))
    XCTAssertEqual(ChordKeys.shown([48, 76], on: KeyBoard(low: 48, whites: 14)), ChordKeys.Shown(notes: [48, 64], octaves: 0, folded: [64]))
    // (keys that have no key of a note's name: it is left out)
    XCTAssertEqual(ChordKeys.shown([60, 66], on: KeyBoard(low: 48, whites: 3)), ChordKeys.Shown(notes: [48], octaves: -1))
  }

  /// A fast hand skips no string, a faster one plays harder, and only so many ring at once.
  func testAStrum() {
    XCTAssertEqual(ChordStrings.crossed(from: 1, to: 4), [2, 3, 4])
    XCTAssertEqual(ChordStrings.crossed(from: 4, to: 1), [3, 2, 1])
    XCTAssertEqual(ChordStrings.crossed(from: 3, to: 3), [])
    XCTAssertLessThan(ChordStrings.velocity(100), ChordStrings.velocity(900))
    XCTAssertLessThanOrEqual(ChordStrings.velocity(1e6), 127)
    XCTAssertGreaterThan(ChordStrings.velocity(0), 0)
    var ring = ChordStrings.Ring()
    for i in 0..<ChordStrings.most { XCTAssertNil(ring.pluck(i)) }
    XCTAssertNil(ring.pluck(2), "a string that rings takes its own place")
    XCTAssertEqual(ring.pluck(7), 0)
    XCTAssertEqual(ring.order.count, ChordStrings.most)
  }

  /// A name that begins with what was typed comes first, then one that has it, then a sound whose pack or kind has it.
  func testASoundIsFound() {
    let all = [("Soft Bass", "Bass"), ("Bassoon", "Keys"), ("Rubber", "Bass Vault"), ("Été", "Pads"), ("Glass", "Keys")].map { (name: $0.0, about: $0.1) }
    XCTAssertEqual(SoundFinder.find("bass", in: all), [1, 0, 2])
    XCTAssertEqual(SoundFinder.find(" BASS soft ", in: all), [0])
    XCTAssertEqual(SoundFinder.find("ete", in: all), [3])
    XCTAssertEqual(SoundFinder.find("  ", in: all), [])
    XCTAssertEqual(SoundFinder.find("tuba", in: all), [])
    XCTAssertEqual(SoundFinder.find("a", in: Array(repeating: (name: "A", about: ""), count: 5000)).count, SoundFinder.most)
  }

  func testTheShelfKeepsWhatIsLoved() throws {
    let name = "shelf-test", store = try XCTUnwrap(UserDefaults(suiteName: name))
    defer { store.removePersistentDomain(forName: name) }
    XCTAssertNil(SoundShelf.kept(in: store))
    var s = SoundShelf()
    for n in ["A", "B"] { s.love(SoundShelf.own(n)) }
    s.love(SoundShelf.own("A"))
    XCTAssertEqual(s.loved, ["own/B"])
    for i in 0..<40 { s.stayed(with: SoundShelf.mine("\(i)")) }
    s.stayed(with: SoundShelf.mine("30"))
    XCTAssertEqual(s.recent.count, SoundShelf.remembers)
    XCTAssertEqual(Array(s.recent.prefix(3)), ["mine/30", "mine/39", "mine/38"])
    XCTAssertEqual(Set(s.recent).count, s.recent.count)
    s.keep(in: store)
    XCTAssertEqual(SoundShelf.kept(in: store), s)
  }

  /// Every scale of the engine's menu stands in one group, and the three groups are there.
  func testTheScalesInGroups() throws {
    let engine = try XCTUnwrap(GlowEngine()), menu = engine.scaleMenu, groups = ScaleGroups.of(menu) { engine.scaleName($0) }
    XCTAssertEqual(groups.map { $0.scales.count }, [8, 6, 5])
    XCTAssertEqual(groups.flatMap { $0.scales }.sorted(), menu.sorted())
  }

  /// A ring turns to its step the short way, over the end of its round too, and stands there before a fast arp's next one.
  func testARingTurnsToItsStep() {
    for (from, to, steps) in [(0, 1, 16), (15, 0, 16), (6, 0, 7), (3, 2, 12), (0, 0, 5)] {
      var t = Double(from)
      for _ in 0..<12 {
        t = ArpLight.turned(t, to: to, of: steps, dt: 1.0 / 120)
        if t == Double(to) { break }
      }
      let left = abs((t - Double(to)).remainder(dividingBy: Double(steps)))
      XCTAssertLessThan(left, 0.1, "\(from) to \(to) of \(steps)")
    }
    var t = 15.0
    for _ in 0..<60 { t = ArpLight.turned(t, to: 0, of: 16, dt: 1.0 / 60) }
    XCTAssertEqual(t, 0)
  }

  func testEveryRingIsCountedTheSameWay() {
    XCTAssertEqual(ArpRing(on: true, steps: 16, hits: 0b1111, length: 24).said, "4 notes a bar")
    XCTAssertEqual(ArpRing(on: true, steps: 16, hits: 0xFF, length: 48).said, "4 notes a bar")
    XCTAssertEqual(ArpRing(on: true, steps: 16, hits: 0xFF, length: 36).said, "about 5 notes a bar")
    XCTAssertEqual(ArpRing(on: false, steps: 16, hits: 0xFF).said, "silent")
  }

  /// The chords of the key are those the engine makes on its steps, in every scale it has.
  func testTheChordsOfTheKeyAreTheEngines() throws {
    let engine = try XCTUnwrap(GlowEngine()), names = glow_names_of(engine.raw).pointee
    engine.set(GS_CH_TYPE, 0, 0)
    for size in [1, 2] {
      engine.set(GS_CH_CPLX, 0, Float(size))
      for scale in 0..<engine.scaleCount {
        engine.set(GS_SCALE, 0, Float(scale))
        let mine = (0..<12).filter { engine.inScale(note: 60 + Int(engine.get(GS_KEY)) + $0) }, steps = ChordWheel.steps(mine)
        if mine.count == 12 { continue }               // (chromatic: the engine makes major chords, the page shows the major key's)
        for (d, s) in steps.enumerated() {
          XCTAssertGreaterThan(Int(names.g_degree_chord(0, Int32(d))), 2, "\(scale) \(d)")
          let ivs = Int(names.g_degree_ivs()), root = Int(names.g_degree_root())
          XCTAssertEqual(root, (Int(engine.get(GS_KEY)) + s.over) % 12, "\(scale) \(d)")
          XCTAssertEqual([ivs >> 5 & 31, ivs >> 10 & 31], Array(s.kind.notes.dropFirst()), "\(scale) \(d)")
          if size == 2 { XCTAssertEqual(ivs >> 15 & 31, ChordWheel.seventh(mine, d)[3], "\(scale) \(d)") }
        }
      }
    }
  }

  /// The seven chords of C major by name, a tile under every finger, and a shape that stays with its chord.
  func testTheSevenChordsOfAKey() throws {
    let major = [0, 2, 4, 5, 7, 9, 11], w = ChordWheel(key: 0, scale: major, inKey: true)
    XCTAssertEqual(w.spots.map { ChordWheel.numeral($0) }, ["I", "ii", "iii", "IV", "V", "vi", "vii°"])
    XCTAssertEqual(w.spots.map { $0.root }, major)
    XCTAssertEqual(w.stepName(w.spots[1]), "Supertonic")
    XCTAssertEqual(w.stepName(w.spots[6]), "Leading")
    let minor = ChordWheel(key: 9, scale: [0, 2, 3, 5, 7, 8, 10], inKey: true)
    XCTAssertEqual(minor.stepName(minor.spots[6]), "Subtonic")
    for n in 5...7 { for i in 0..<n {
      let t = ChordWheel.tile(i, of: n)
      XCTAssertGreaterThanOrEqual(t.x, 0)
      XCTAssertLessThanOrEqual(t.x + t.w, 1.0001)
    } }
    for (i, s) in w.spots.enumerated() {
      let t = ChordWheel.tile(i, of: 7)
      XCTAssertEqual(w.tile(at: t.x + t.w * 0.5, t.y + t.h * 0.5), s.id)
    }
    XCTAssertNil(w.tile(at: 1.2, 0.5))

    var book = ChordBook()
    book.give(.sus4, to: 104, track: 2)
    book.give(.seven, to: 101, track: 2)
    let g = ChordWheel(key: 0, scale: major, shapes: book.tracks[2], inKey: true)
    XCTAssertEqual(g.spots[4].kind, .sus4)
    XCTAssertEqual(g.spots[1].tones, [2, 6, 9, 0])
    XCTAssertEqual(ChordWheel(key: 5, scale: major, shapes: book.tracks[2], inKey: true).spots[4].kind, .sus4, "it goes along into another key")
    XCTAssertEqual(ChordWheel(key: 0, scale: major, shapes: book.tracks[1], inKey: true), w, "the other players' chords are theirs")
    // (C sus2 and G sus4 are the same notes: the one under the finger is the one that is lit)
    let twins = ChordWheel(key: 0, scale: major, shapes: [100: .sus2, 104: .sus4], inKey: true)
    XCTAssertEqual(twins.heard([48, 50, 55])?.id, 0)
    XCTAssertEqual(twins.heard([48, 50, 55], down: [4])?.id, 4)
    XCTAssertEqual(twins.heard([43, 48, 50])?.id, 4)
    XCTAssertNil(twins.heard([48, 50, 55], arp: true), "an arp's notes are no chord that anybody chose")
    XCTAssertEqual(twins.heard([48], down: [3], arp: true)?.id, 3, "the one that is held keeps its light between the arp's notes")
    XCTAssertNil(twins.heard([48, 50, 55], down: [3]), "an arp's notes light no chord beside the one that is held")

    let name = "book-tests-\(getpid())", store = try XCTUnwrap(UserDefaults(suiteName: name))
    defer { store.removePersistentDomain(forName: name) }
    XCTAssertNil(ChordBook.kept(in: store))
    book.inKey = true
    book.keep(in: store)
    XCTAssertEqual(ChordBook.kept(in: store), book)
    book.give(.own, to: 104, track: 2)
    XCTAssertNil(book.tracks[2][104])
  }

  /// Of two effects of one family one is left on at most.
  func testNoEffectIsLeftOnInVain() {
    var d = Dials()
    func shares(_ a: Int, _ b: Int) -> Bool { a / 4 == b / 4 }
    for (i, k) in [1, 2, 9, 13].enumerated() { d.slots[i].kind = k }
    for i in 0..<4 { d.slots.leave(i, on: true, shares: shares) }
    XCTAssertEqual(d.slots.map { $0.stays }, [false, true, true, true])
    d.slots.leave(0, on: true, shares: shares)
    XCTAssertEqual(d.slots.map { $0.stays }, [true, false, true, true])
    d.slots.leave(0, on: false, shares: shares)
    XCTAssertEqual(d.slots.map { $0.stays }, [false, false, true, true])
  }

  /// The sounds of one note at a time are told of, so that the chords' page can say so.
  func testWhichSoundsPlayOneNoteAtATime() throws {
    let engine = try XCTUnwrap(GlowEngine()), all = (0..<engine.builtinCount).filter { engine.soundIsMono($0) }
    XCTAssertFalse(all.isEmpty)
    XCTAssertLessThan(all.count, engine.builtinCount / 2)
    for s in all { XCTAssertFalse(engine.soundIsKit(s)) }
  }

  // MARK: the settings

  private func render(_ engine: GlowEngine, _ frames: Int = 4800) -> [Float] {
    var l = [Float](repeating: 0, count: frames), r = l
    glow_render(engine.raw, &l, &r, Int32(frames), 0)
    return engine.snapshot() ?? []
  }

  /// Something other than what the engine starts with, everywhere.
  private func turned() -> Dials {
    var d = Dials()
    for t in d.tracks.indices {
      d.tracks[t] = Dials.Track(knobs: [0.25, 0.75, 0.125 * Double(t + 1)], chords: t % 2 == 0, type: t + 1, shape: 2, strum: 10 * t - 20, bass: t == 1, voicing: 2, slide: 30,
                                arp: t == 3, rhythm: t + 3, order: 2, busy: 75, octaves: 2, stays: t == 2)
    }
    for i in d.slots.indices { d.slots[i] = Dials.Card(kind: Effects.first[i], x: 0.25 * Double(i), y: 0.75, z: 0.625, stays: i == 2) }
    (d.key, d.scale, d.volume, d.tone, d.space, d.tempo, d.click) = (9, 3, 0.75, 0.25, 0.875, 132, 2)
    d.aim(3, at: 1)
    d.aim(1, at: 4)
    return d
  }

  func testTheEngineHoldsWhatIsPutOnIt() throws {
    let engine = try XCTUnwrap(GlowEngine()), d = turned()
    d.put(on: engine)
    _ = render(engine)
    XCTAssertEqual(Dials(reading: engine), d)
  }

  /// What an effect works on: a song from before there was this has none, and what makes no sense is everything.
  func testWhatAnEffectWorksOn() throws {
    var d = Dials()
    XCTAssertFalse(String(decoding: try JSONEncoder().encode(d), as: UTF8.self).contains("aims"))
    d.aim(2, at: 4)
    XCTAssertEqual((0..<5).map { d.aim($0) }, [0, 0, 4, 0, 0])
    XCTAssertEqual(try JSONDecoder().decode(Dials.self, from: try JSONEncoder().encode(d)), d)
    d.aim(2, at: 9)
    d.aim(7, at: 1)
    XCTAssertEqual(d, Dials())
  }

  func testOnlyWhatChangedIsSaidAgain() throws {
    let engine = try XCTUnwrap(GlowEngine()), d = turned()
    d.put(on: engine)
    _ = render(engine)
    engine.set(GS_TEMPO, 0, 90)                      // (somebody else turned the speed: a knob's move leaves it)
    var e = d
    e.tracks[2].knobs[1] = 0.5
    e.slots[1].x = 1
    e.put(on: engine, over: d)
    _ = render(engine)
    var want = e
    want.tempo = 90
    XCTAssertEqual(Dials(reading: engine), want)
    // another effect on a card comes with the card's own places, not with those of its own
    var f = e
    f.slots[0].kind = 5
    f.put(on: engine, over: e)
    _ = render(engine)
    XCTAssertEqual(Dials(reading: engine).slots[0], f.slots[0])
  }

  func testSettingsAreKept() throws {
    let name = "desk-tests-\(getpid())", store = try XCTUnwrap(UserDefaults(suiteName: name))
    defer { store.removePersistentDomain(forName: name) }
    XCTAssertNil(Dials.kept(in: store))
    let d = turned()
    d.keep(in: store)
    XCTAssertEqual(Dials.kept(in: store), d)
    store.set(Data("{\"tracks\":[]}".utf8), forKey: "desk.dials.v1")
    XCTAssertNil(Dials.kept(in: store), "what makes no sense is left")
  }

  /// A new song after another one is as the first song was, with the effects' knobs where each effect has them.
  func testANewSongStartsAsTheFirstDid() throws {
    let name = "desk-tests-new-\(getpid())", store = try XCTUnwrap(UserDefaults(suiteName: name))
    defer { store.removePersistentDomain(forName: name) }
    let first = Dials.begin(try XCTUnwrap(GlowEngine()), store)
    XCTAssertEqual(first.new, first.now, "nothing was kept")
    XCTAssertEqual(first.new.slots.map { $0.kind }, Effects.first)
    XCTAssertFalse(first.new.slots.contains { $0.stays })
    let d = turned()
    d.keep(in: store)
    let engine = try XCTUnwrap(GlowEngine()), second = Dials.begin(engine, store)
    XCTAssertEqual(second.new, first.new)
    XCTAssertEqual(second.now, d)
    XCTAssertEqual(Dials.wear(second.new, engine), first.new)
    XCTAssertEqual(Dials.wear(d, engine), d, "and back")
  }

  func testWhatWasTurnedOnASynthIsKept() throws {
    let name = "turned-tests-\(getpid())", store = try XCTUnwrap(UserDefaults(suiteName: name))
    defer { store.removePersistentDomain(forName: name) }
    XCTAssertNil(SynthKnobs.kept(in: store))
    var t = SynthKnobs()
    t.set("/module/a/One", "cutoff", 440)
    t.set("/module/a/One", "drive", 0.25)
    t.set("/module/a/Two", "cutoff", 100)
    t.set("/module/a/Two", "cutoff", nil)
    XCTAssertEqual(t.of, ["/module/a/One": ["cutoff": 440, "drive": 0.25]], "nothing is kept of a sound that is as it came")
    t.keep(in: store)
    XCTAssertEqual(SynthKnobs.kept(in: store), t)
    t.reset("/module/a/One")
    XCTAssertEqual(t, SynthKnobs())
  }

  /// Every knob of a synth is on one of its screens once, and nothing is wider than the room.
  func testASynthsKnobsFitTheRoom() {
    func c(_ i: Int, _ k: GlowInstrument.Control.Kind = .knob) -> GlowInstrument.Control { GlowInstrument.Control(kind: k, rows: [i], part: "") }
    let pages = [GlowInstrument.Page(name: "Tone", controls: (0..<9).map { c($0) }), GlowInstrument.Page(name: "Steps", controls: [c(9), c(10, .steps), c(11)])]
    for (w, h) in [(324.0, 240.0), (324, 290), (700, 500), (60, 60)] {
      let s = SynthScreen.fit(pages, width: w, height: h), all = s.flatMap { $0.lines.flatMap { $0.flatMap { $0.rows } } }
      XCTAssertEqual(all, Array(0..<12), "\(w)x\(h)")
      for l in s.flatMap({ $0.lines }) {
        XCTAssertLessThanOrEqual(l.count, max(1, Int(w / SynthScreen.cell.width)))
        XCTAssertTrue(l.count == 1 || !l.contains { $0.kind == .steps })
      }
      XCTAssertEqual(Set(s.map { $0.title }).count, s.count)
    }
    XCTAssertEqual(SynthScreen.fit(pages, width: 324, height: 290).map { $0.title }, ["Tone", "Tone 2", "Steps", "Steps 2"])
  }

  /// Whatever its face leaves out, every knob of every module is on the pages behind it, on both iPads and in a narrow window. An
  /// effect in a chain has no other place where it could be turned.
  func testEveryKnobOfAnOpenModuleCanBeReached() throws {
    let folder = URL(fileURLWithPath: #filePath).deletingLastPathComponent().deletingLastPathComponent().deletingLastPathComponent().appendingPathComponent("modules")
    var effects = 0, left = 0
    for id in try FileManager.default.contentsOfDirectory(atPath: folder.path).sorted() {
      let at = folder.appendingPathComponent(id)
      guard let m = try? Data(contentsOf: at.appendingPathComponent("module.json")), let s = try? Data(contentsOf: at.appendingPathComponent("sounds.json")), let i = GlowInstrument(module: m, sounds: s) else { continue }
      if i.isEffect { effects += 1 }
      if let f = i.face, Set(f.items.filter { $0.isControl }.flatMap { $0.rows }).count < i.rows.count { left += 1 }
      // (the room under the frame of SynthFacePage)
      for (w, h) in [(1334.0, 930.0), (992, 1270), (1101, 650), (712, 1040), (343, 600)] {
        let there = Set(SynthScreen.fit(i.pages, width: w, height: h - SynthScreen.tabs).flatMap { $0.lines.flatMap { $0.flatMap { $0.rows } } })
        XCTAssertEqual(there, Set(i.rows.indices), "\(id) at \(w)x\(h)")
      }
    }
    XCTAssertGreaterThan(effects, 8)
    XCTAssertGreaterThan(left, 0, "faces do leave knobs out: that is what the pages are for")
    XCTAssertEqual(OpenSide.shown(face: true, knobs: false, back: false), .face)
    XCTAssertEqual(OpenSide.shown(face: true, knobs: true, back: false), .knobs)
    XCTAssertEqual(OpenSide.shown(face: false, knobs: false, back: false), .knobs, "a module without a face still opens")
    XCTAssertEqual(OpenSide.shown(face: false, knobs: false, back: true), .back)
  }

  /// A song as the first build with songs writes it, letter for letter: every later one has to open it with all it has. A word
  /// that a later build adds does no harm, and dials that make no sense do not cost the song.
  func testASongOpensWithAllItHas() throws {
    let folder = FileManager.default.temporaryDirectory.appendingPathComponent("desk-songs-\(UUID().uuidString)")
    defer { try? FileManager.default.removeItem(at: folder) }
    let shelf = SongShelf(folder: folder)
    try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
    let id = "6F1D3C52-0B1E-4B0E-9C55-3A0D5B7E2A11", file = folder.appendingPathComponent(id + ".json")
    let track = #"{"knobs":[0.25,0.5,0.75],"chords":true,"type":2,"shape":3,"strum":30,"bass":true,"voicing":2,"slide":40,"arp":false,"rhythm":4,"order":1,"busy":70,"octaves":2,"stays":true}"#
    let card = #"{"kind":10,"x":0.25,"y":0.75,"z":0.5,"stays":true}"#
    let json = """
      {"format":1,"id":"\(id)","name":"Rain","changed":800000000.5,"loops":"QUdMSwIDAAAAAAAAAAAAAA==",
       "stage":{"sounds":[28,0,10,21],"packs":["","a pack/a sound","",""],"levels":[0.5,0.25,0.75,1],"pans":[-0.5,0,0.5,0],"muted":[false,true,false,false]},
       "dials":{"tracks":[\(track),\(track),\(track),\(track)],"slots":[\(card),\(card),\(card),\(card)],"key":7,"scale":3,"volume":0.5,"tone":0.25,"space":0.75,"tempo":133,"click":1},
       "book":{"tracks":[{},{"5":"sus4"},{},{}],"inKey":true},"modules":{"punch":{"on":true}}}
      """
    try Data(json.utf8).write(to: file)
    let s = try XCTUnwrap(shelf.all().first, "it is not opened at all"), d = s.body.dials, t = d.tracks[3]
    XCTAssertEqual(s.name, "Rain")
    XCTAssertEqual(s.count, 3)
    XCTAssertEqual(s.body.stage.sounds, [28, 0, 10, 21])
    XCTAssertEqual(s.body.turned, SynthKnobs())
    XCTAssertEqual(s.body.stage.packs[1], "a pack/a sound")
    XCTAssertEqual(s.body.stage.levels, [0.5, 0.25, 0.75, 1])
    XCTAssertEqual(s.body.stage.pans, [-0.5, 0, 0.5, 0])
    XCTAssertEqual(s.body.stage.muted, [false, true, false, false])
    XCTAssertEqual([d.key, d.scale, d.click], [7, 3, 1])
    XCTAssertEqual([d.volume, d.tone, d.space, d.tempo], [0.5, 0.25, 0.75, 133])
    XCTAssertEqual([t.type, t.shape, t.strum, t.voicing, t.slide, t.rhythm, t.order, t.busy, t.octaves], [2, 3, 30, 2, 40, 4, 1, 70, 2])
    XCTAssertEqual(d.slots[2], Dials.Card(kind: 10, x: 0.25, y: 0.75, z: 0.5, stays: true))
    XCTAssertEqual(s.body.book.shape(5, track: 1), .sus4)
    try shelf.write(s)
    XCTAssertEqual(shelf.read(s.id), s, "written and read again")

    try Data(json.replacingOccurrences(of: "\"slots\"", with: "\"slats\"").utf8).write(to: file)
    let odd = try XCTUnwrap(shelf.read(s.id))
    XCTAssertEqual(odd.body.dials, .plain)
    XCTAssertEqual(odd.body.stage, s.body.stage)
    XCTAssertEqual(odd.loops, s.loops)
    try Data(json.replacingOccurrences(of: "\"stage\"", with: "\"state\"").utf8).write(to: file)
    XCTAssertNil(shelf.read(s.id), "without its sounds it is no song")
  }

  /// The four effects a new stage starts with can all be heard at once.
  func testTheFirstEffectsDoNotTakeTurns() throws {
    let engine = try XCTUnwrap(GlowEngine())
    let families = Set(Effects.first.map { Effects.family($0, engine) })
    XCTAssertEqual(families.count, Dials.cards)
    for k in 0..<Effects.count {
      XCTAssertFalse(Effects.name(k, engine).isEmpty)
      XCTAssertFalse(Effects.says(k).isEmpty)
      for i in 0..<3 { XCTAssertFalse(Effects.knob(k, i, engine).isEmpty, "effect \(k) knob \(i)") }
    }
  }

  // MARK: what is drawn is what plays

  /// The pitch of the loudest voice in a snapshot (ipad/core/glue.c g_snap: 16 numbers, then eight a voice).
  private func pitch(_ snap: [Float]) -> Float {
    var best: Float = 0, pitch: Float = -1
    for v in 0..<16 where snap.count > 16 + v * 8 + 5 && snap[16 + v * 8] >= 0 && snap[16 + v * 8 + 5] > best {
      best = snap[16 + v * 8 + 5]
      pitch = snap[16 + v * 8 + 2]
    }
    return pitch
  }

  /// A finger in the middle of every pad of every layout, in two keys: the note that sounds is the note that is drawn.
  func testEveryPadPlaysTheNoteItShows() throws {
    XCTAssertEqual(Layouts.names.count, GlowTouch.count)
    XCTAssertEqual(Layouts.says.count, GlowTouch.count)
    for (key, scale) in [(0, 9), (9, 1)] {
      for n in 0..<Layouts.drums {
        let engine = try XCTUnwrap(GlowEngine()), touch = try XCTUnwrap(GlowTouch(engine: engine))
        engine.set(GS_KEY, 0, Float(key))
        engine.set(GS_SCALE, 0, Float(scale))
        XCTAssertEqual(touch.follow(track: 0, layout: n), n)
        let drawn = Layouts.layout(n, look: NoteLook(engine: engine, track: 0))
        XCTAssertGreaterThan(drawn.pads.count, 8)
        XCTAssertFalse(drawn.controls.isEmpty)
        for p in drawn.pads {
          let x = p.x + p.w / 2, y = p.y + p.h / 2
          XCTAssertEqual(drawn.pad(x, y).map { drawn.pads[$0].note }, p.note)
          touch.finger(.down, 0, x: x, y: y, z: 0.8)
          XCTAssertEqual(pitch(render(engine, 1200)), Float(p.note), accuracy: 0.01, "\(Layouts.names[n]) \(key) \(x),\(y)")
          touch.finger(.up, 0, x: x, y: y, z: 0)
          _ = render(engine, 48000)
        }
      }
    }
  }

  func testAKitShowsItsDrums() throws {
    let engine = try XCTUnwrap(GlowEngine()), touch = try XCTUnwrap(GlowTouch(engine: engine))
    let kit = try XCTUnwrap((0..<engine.builtinCount).first { engine.soundIsKit($0) })
    engine.set(GS_SOUND, 0, Float(kit))
    let look = NoteLook(engine: engine, track: 0)
    XCTAssertTrue(look.kit)
    XCTAssertEqual(touch.follow(track: 0), Layouts.drums)
    let drawn = Layouts.layout(Layouts.drums, look: look)
    XCTAssertEqual(drawn.pads.map { $0.note }, Array(36..<52))
    XCTAssertEqual(Set(drawn.pads.map { $0.tile.label }).count, 16, "sixteen drums, each by its name")
  }

  // MARK: the punch-ins

  // MARK: the chord pad

  /// What a finger touches on the glass is what it would touch on a Lightpad.
  func testTheChordPadIsUnderItsFinger() {
    for (w, h) in [(208.0, 208.0), (300, 300), (420, 260), (640, 700)] {
      let b = Quad.Board(width: w, height: h)
      for q in 0..<4 {
        let at = b.corner(q), mid = b.pad(at.x + b.cell.w / 2, at.y + b.cell.h / 2)
        XCTAssertEqual(mid.x, q & 1 == 0 ? 400 : 1600, "\(q)")
        XCTAssertEqual(mid.y, q < 2 ? 400 : 1600, "\(q)")
        XCTAssertEqual(b.quad(at.x + b.cell.w / 2, at.y + b.cell.h / 2), q)
      }
      XCTAssertEqual(b.quad(w / 2, h / 2), Quad.hold)
      XCTAssertEqual([b.pad(0, 0).x, b.pad(w, h).x, b.pad(-9, h + 9).y], [0, 2000, 2000])
      var last = -1
      for i in 0...400 {
        let x = b.pad(w * Double(i) / 400, 0).x
        XCTAssertGreaterThanOrEqual(x, last)
        last = x
      }
    }
    XCTAssertEqual(Quad.colours.count, 9)
    XCTAssertEqual([Quad.shape(turn: 0, wide: 0), Quad.shape(turn: 2, wide: 0), Quad.shape(turn: -1, wide: 2), Quad.shape(turn: 0, wide: 1)], ["As played", "Up 2", "Down 1, wide", "Low voice"])
  }

  /// The joystick's words touch neither each other nor its ring nor HOLD, on every iPad's pads.
  func testTheChordPadsWordsHaveRoom() {
    var seen = 0
    for (w, h) in [(1133.0, 744.0), (744, 1133), (1194, 834), (834, 1194), (1376, 1032), (1032, 1376)] {
      for touched in [true, false] {
        let pad = StageLayout(width: w, height: h, touched: touched).pad - 12, b = Quad.Board(width: pad, height: pad)
        guard b.words else { continue }
        seen += 1
        let high = b.small * 1.1, cx = b.cell.w / 2, cy = b.cell.h / 2
        let boxes = (1...8).map { c -> (x0: Double, x1: Double, y0: Double, y1: Double) in
          let at = b.word(c)
          return (at.x - b.wide(c) / 2, at.x + b.wide(c) / 2, at.y - high / 2, at.y + high / 2)
        }
        func off(_ r: (x0: Double, x1: Double, y0: Double, y1: Double), _ x: Double, _ y: Double) -> Double { hypot(max(r.x0 - x, 0, x - r.x1), max(r.y0 - y, 0, y - r.y1)) }
        for (i, r) in boxes.enumerated() {
          let said = "\(Quad.colour(i + 1)) on \(w) x \(h)"
          XCTAssertTrue(r.x0 >= 0 && r.x1 <= b.cell.w && r.y0 >= 0 && r.y1 <= b.cell.h, said)
          XCTAssertGreaterThan(off(r, cx, cy), b.ring, said)
          XCTAssertGreaterThan(off(r, b.width / 2, b.height / 2), b.middle, said)
          for o in boxes[(i + 1)...] { XCTAssertTrue(r.x1 + 2 < o.x0 || o.x1 + 2 < r.x0 || r.y1 < o.y0 || o.y1 < r.y0, said) }
        }
      }
    }
    XCTAssertGreaterThanOrEqual(seen, 6, "every iPad has them where its glass is played")
  }

  func testTheChordPadsPictureFits() {
    var s = Quad.Scene(), list = LightList(room: Quad.room + 1)
    s.lit = [Double](repeating: 1, count: Quad.count)
    s.ring = [Double](repeating: 1, count: GlowQuads.strings)
    s.state.hold = true
    for c in 0...8 {
      s.state.colour = c
      list.clear()
      Quad.draw(s, in: &list)
      XCTAssertLessThanOrEqual(list.shapes.count, Quad.room)
      XCTAssertEqual(list.shapes.filter { $0.kind == LightShape.tile }.count, 4)
    }
  }

  /// Fingers on the glass alter the chord that the keys hold, and it is itself again when they leave.
  func testTheChordPadAltersWhatSounds() throws {
    let engine = try XCTUnwrap(GlowEngine()), stage = GlowStage(engine: engine, keep: nil), t = GlowStage.Seat.keys.rawValue
    let quads = try XCTUnwrap(GlowQuads(engine: engine, track: t, slot: 2, runs: false)), b = Quad.Board(width: 300, height: 300)
    var ms: UInt32 = 1000, changes = 0
    quads.onChange = { changes += 1 }
    var d = Dials(reading: engine)
    d.scale = 0
    d.tracks[t].chords = true
    d.tracks[t].type = 1
    d.tracks[t].voicing = 0
    d.put(on: engine)
    // (five seconds: a note that was let go sounds on for a while)
    func later() -> [Int] {
      var l = [Float](repeating: 0, count: 480), r = l
      for _ in 0..<500 {
        ms += 10
        quads.tick(ms: ms)
        engine.pump()
        glow_render(engine.raw, &l, &r, 480, 0)
      }
      return stage.picture().strips[t].sounding.sorted()
    }
    func at(_ phase: GlowQuads.Phase, _ x: Double, _ y: Double) {
      let p = b.pad(x, y)
      quads.finger(phase, 1, x: p.x, y: p.y, z: 0.5, ms: ms)
    }
    engine.midi(.screen, from: GlowStage.surface(.keys), pad: true, 0x91, 60, 100)
    let plain = later()
    XCTAssertEqual(plain.count, 3, "\(plain)")
    at(.down, 73, 73)
    at(.moved, 73, 20)
    let other = later()
    XCTAssertEqual(quads.state.colour, 1)
    XCTAssertNotEqual(other, plain, "the third is the other one")
    XCTAssertEqual(zip(plain, other).map { abs($0 - $1) }.reduce(0, +), 1)
    at(.up, 73, 20)
    XCTAssertEqual(later(), plain)
    // the effect is on while the finger is there
    at(.down, 290, 160)
    _ = later()
    XCTAssertTrue(quads.state.effect)
    XCTAssertGreaterThan(Dials(reading: engine).slots[2].x, 0.9)
    XCTAssertGreaterThan(Dials(reading: engine).slots[2].y, 0.9)
    at(.up, 290, 160)
    _ = later()
    XCTAssertFalse(quads.state.effect)
    // HOLD keeps it after the key
    quads.hold = true
    _ = later()
    engine.midi(.screen, from: GlowStage.surface(.keys), pad: true, 0x81, 60, 0)
    XCTAssertEqual(later(), plain)
    quads.hold = false
    _ = later()
    XCTAssertEqual(later(), [])
    XCTAssertGreaterThan(changes, 5)
  }

  /// A Lightpad's side button: a tap turns the pad over or ends the take, held it records; turned over, the keys' loop.
  func testTheSideButton() throws {
    let engine = try XCTUnwrap(GlowEngine()), stage = GlowStage(engine: engine, keep: nil)
    let pad = GlowSource(id: 1, name: "Lightpad", kind: .lightpad, shows: .lit, detail: "", port: 20, serial: "LPMMADEUP0000001")
    stage.update([pad])
    stage.setClick(3)
    func later() -> Int {
      var l = [Float](repeating: 0, count: 4800), r = l
      engine.pump()
      glow_render(engine.raw, &l, &r, 4800, 0)
      return stage.picture().recording
    }
    XCTAssertEqual(later(), -1)
    XCTAssertTrue(stage.sideTap(pad, turned: false))
    XCTAssertEqual(later(), -1, "a tap records nothing")
    stage.sideButton(pad, turned: true)
    XCTAssertEqual(later(), GlowStage.Seat.keys.rawValue)
    XCTAssertFalse(stage.sideTap(pad, turned: true), "and a tap ends it")
    stage.undo(track: GlowStage.Seat.keys.rawValue)
    XCTAssertEqual(later(), -1)
    stage.sideButton(pad)
    XCTAssertEqual(later(), GlowStage.Seat.left.rawValue)
    XCTAssertFalse(stage.sideTap(pad, turned: true), "its own take too, turned over meanwhile")
  }

  /// A song from before there was "pressing adds notes" opens, and has it off, whatever was on.
  func testAnOlderSongHasNoLean() throws {
    let engine = try XCTUnwrap(GlowEngine())
    var d = Dials(reading: engine)
    d.tracks[1].lean = true
    d.put(on: engine)
    XCTAssertEqual(Dials(reading: engine).tracks[1].lean, true)
    let text = try XCTUnwrap(String(data: JSONEncoder().encode(d), encoding: .utf8))
    let old = text.replacingOccurrences(of: "\"lean\":true,", with: "").replacingOccurrences(of: ",\"lean\":true", with: "")
      .replacingOccurrences(of: "\"lean\":false,", with: "").replacingOccurrences(of: ",\"lean\":false", with: "")
    XCTAssertFalse(old.contains("lean"))
    let song = try JSONDecoder().decode(Dials.self, from: Data(old.utf8))
    XCTAssertEqual(Dials.wear(song, engine).tracks[1].lean, false)
  }

  func testThePunchInsAreTheEngines() throws {
    let engine = try XCTUnwrap(GlowEngine())
    XCTAssertEqual(Punch.pads.count, Punch.count)
    for p in 0..<Punch.count {
      if p < Punch.effects { XCTAssertEqual(Punch.pads[p].name, engine.kitPadName(GlowEngine.punchIns, pad: p)) }
      XCTAssertEqual(Punch.pads[p].steps.count, 4)
      for z in 0..<4 {
        for i in 0...200 {
          for deal in [0, 7, 15] {
            let v = Punch.shape(p, Double(i) / 200, step: z, deal: deal, time: 3.3)
            XCTAssertTrue(v >= 0 && v <= 1.01, "\(Punch.pads[p].name) \(z) at \(i): \(v)")
          }
        }
        // (what is said of it fits the line)
        var m = try stage()
        m.page = .effects
        m.punching = true
        m.punch = (name: "Triplet", does: Punch.pads[p].steps[z], all: z == 3)
        let l = StageGuide.line(m)
        XCTAssertLessThan((l.big ?? "").count, 48)
        XCTAssertLessThan(l.small.count, 62)
      }
    }
    // an effect's pad is the card's: another effect there, another name
    engine.set(GS_FX_KIND, 0, 13)
    XCTAssertEqual(engine.kitPadName(GlowEngine.punchIns, pad: Punch.effects), Effects.name(13, engine))
    XCTAssertEqual([0, 0.22, 0.3, 0.6, 1].map { Punch.step($0) }, [0, 0, 1, 2, 3])
    XCTAssertNil(Punch.spoken(GlowStage.Punches()).map { $0.pad })
    XCTAssertEqual(Punch.spoken(GlowStage.Punches(down: 1 << 2 | 1 << 13, now: 2, step: 1)).map { [$0.pad, $0.step] }, [2, 1])
    XCTAssertEqual(Punch.spoken(GlowStage.Punches(down: 1 << Punch.gate, now: -1, step: 3)).map { [$0.pad, $0.step] }, [Punch.gate, 3])
    XCTAssertEqual(Punch.spoken(GlowStage.Punches(down: 1 << 13, now: -1, step: 0)).map { $0.pad }, 13)
  }

  func testEveryPunchInIsUnderItsFinger() {
    for (w, h) in [(1093.0, 420.0), (704.0, 800.0), (388.0, 388.0), (258.0, 258.0), (188.0, 188.0)] {
      let b = Punch.Board(width: w, height: h)
      XCTAssertEqual(4 * b.cell.w + 3 * b.gap, w, accuracy: 0.01)
      XCTAssertEqual(4 * b.cell.h + 3 * b.gap, h, accuracy: 0.01)
      for p in 0..<Punch.count {
        XCTAssertEqual(b.pad(b.middle(p).x, b.middle(p).y), p)
        XCTAssertEqual(b.pad(b.corner(p).x + 1, b.corner(p).y + 1), p)
        XCTAssertEqual(b.pad(b.corner(p).x + b.cell.w - 1, b.corner(p).y + b.cell.h - 1), p)
      }
      XCTAssertEqual(b.pad(1, h - 1), 0, "the first is at the foot on the left")
      XCTAssertEqual(b.pad(w - 1, 1), 15)
      XCTAssertNil(b.pad(-1, 5))
      XCTAssertEqual(b.lean(up: 0, force: 0), 0, "a light touch is the effect as it is meant to be")
      XCTAssertEqual(b.lean(up: -80, force: 0), 0)
      XCTAssertEqual(b.lean(up: 160, force: 0), 1, "a thumb's way is all of it")
      XCTAssertEqual(b.lean(up: 0, force: 1), 1)
      XCTAssertGreaterThan(b.lean(up: 60, force: 0), b.lean(up: 30, force: 0))

      // what is drawn stays on its pad, and in the room the GPU has for it
      var s = Punch.Scene(), strings = Punch.Strings(), list = LightList(room: Punch.room + 1)
      (s.width, s.height, s.loud, s.time) = (w, h, 1, 12.3)
      s.held = 0xFFFF
      s.lit = [Double](repeating: 1, count: Punch.count)
      s.step = [Int](repeating: 3, count: Punch.count)
      Punch.draw(s, &strings, in: &list)
      XCTAssertLessThanOrEqual(list.shapes.count, Punch.room)
      XCTAssertEqual(list.shapes.filter { $0.kind == LightShape.tile }.count, Punch.count)
      for q in list.shapes {
        XCTAssertGreaterThan(Double(q.centre.x - q.extent.x), -1)
        XCTAssertGreaterThan(Double(q.centre.y - q.extent.y), -1)
        XCTAssertLessThan(Double(q.centre.x + q.extent.x), w + 1)
        XCTAssertLessThan(Double(q.centre.y + q.extent.y), h + 1)
      }
    }
  }

  /// A finger on a punch-in is the screen's own, or a note of the player whose sound they are, for as long as it is down.
  func testAPunchInIsHeldAsItCameDown() {
    var hands = PunchHands(), own: [String] = [], sent: [[Int]] = []
    func touch(_ pad: Int, _ lean: Double?, _ track: Int?) {
      hands.touch(pad, lean, track: track, own: { own.append("\($0) " + ($1.map { String(format: "%.2f", $0) } ?? "up")) }) { sent.append([$0, $1, $2, $3]) }
    }
    touch(3, 0, nil)
    touch(3, 0.001, nil)                                // (nothing that is heard)
    touch(3, 0.5, 2)                                   // (the player came to have them meanwhile)
    touch(3, nil, 2)
    XCTAssertEqual(own, ["3 0.00", "3 0.50", "3 up"])
    XCTAssertTrue(sent.isEmpty)
    touch(0, 0, 2)
    touch(15, 1, 2)
    XCTAssertTrue(hands.holds(0) && hands.holds(15))
    XCTAssertEqual(sent, [[0xE1, 0, 64, 2], [0xB1, 74, 64, 2], [0xD1, 0, 0, 2], [0x91, 36, 100, 2], [0xE2, 0, 64, 2], [0xB2, 74, 64, 2], [0xD2, 127, 0, 2], [0x92, 51, 100, 2]])
    sent = []
    touch(0, 1, nil)
    touch(0, nil, nil)
    touch(15, nil, nil)
    touch(15, nil, nil)
    touch(16, 1, nil)
    XCTAssertEqual(sent, [[0xD1, 127, 0, 2], [0x81, 36, 64, 2], [0x82, 51, 64, 2]])
    XCTAssertEqual(own.count, 3)
  }

  /// And the engine takes those notes as they are meant: a pad, leaned into.
  func testAPlayersPunchInsLeanIn() throws {
    let engine = try XCTUnwrap(GlowEngine()), stage = GlowStage(engine: engine, keep: nil)
    stage.setSound(GlowEngine.punchIns, track: 2)
    var hands = PunchHands()
    func touch(_ pad: Int, _ lean: Double?) {
      hands.touch(pad, lean, track: 2, own: { _, _ in XCTFail("the screen's own") }) { s, a, b, t in
        engine.midi(.screen, from: GlowStage.surface(GlowStage.Seat(rawValue: t) ?? .left), pad: true, s, a, b)
      }
    }
    // (not `render`: that takes the engine's newest picture for itself)
    func later() -> GlowStage.Punches {
      var l = [Float](repeating: 0, count: 9600), r = l
      engine.pump()
      glow_render(engine.raw, &l, &r, 9600, 0)
      return stage.picture().punches
    }
    XCTAssertEqual(later().down, 0)
    touch(10, 0)
    XCTAssertEqual(later().down, 1 << 10)
    touch(10, nil)
    touch(4, 0)
    XCTAssertEqual(later(), GlowStage.Punches(down: 1 << 4, now: 4, step: 0))
    touch(4, 1)
    XCTAssertEqual(later().step, 3)
    touch(4, nil)
    XCTAssertEqual(later().down, 0)
  }

  // MARK: the modules

  private func modules() -> HubList {
    func sound(_ id: String, _ words: String) -> HubItem.Sound { HubItem.Sound(id: "mine/" + id, name: id.capitalized, words: words) }
    return HubList(items: [
      HubItem(id: "p", shelf: .packs, name: "Tape Box", about: "A pack of your own.", sounds: [sound("hiss", "pad"), sound("warble", "keys")]),
      HubItem(id: "e", shelf: .effects, name: "Long Echo", about: "Repeats that fade.", sounds: [sound("slap", "echo")]),
      HubItem(id: "s", shelf: .synths, name: "Knock", about: "Struck metal.", sounds: [sound("bell", "pluck"), sound("gong", "bass low")])
    ] + HubItem.tools(BenchModule.allCases))
  }

  func testModulesStandOnTheirShelves() {
    let l = modules()
    XCTAssertEqual(l.shelves, [.synths, .effects, .packs, .tools], "an empty shelf is not there")
    XCTAssertEqual(l.shown().prefix(3).map { $0.id }, ["s", "e", "p"])
    XCTAssertEqual(l.shown().count, l.items.count, "every module is listed")
    XCTAssertEqual(l.shown(on: .effects).map { $0.id }, ["e"])
    XCTAssertEqual(l.shown(on: .tools).count, BenchModule.allCases.count)
    XCTAssertEqual(Set(l.items.map { $0.id }).count, l.items.count)
    XCTAssertEqual(l.shown(loved: ["mine/warble"]).map { $0.id }, ["p"])
    XCTAssertTrue(l.shown(loved: []).isEmpty)
  }

  func testEffectsStandInChainsOfTheirOwn() throws {
    var c = EffectChains()
    XCTAssertTrue(c.of.isEmpty)
    for i in 0..<EffectChains.long {
      XCTAssertEqual(c.room(in: 1), 4 + i)
      c.put("fx\(i)", at: 4 + i)
    }
    XCTAssertNil(c.room(in: 1), "it has four")
    XCTAssertEqual(c.room(in: EffectChains.everything), 16)
    XCTAssertNil(c.room(in: 9))
    c.put("nowhere", at: EffectChains.places)
    XCTAssertEqual(c.of.count, 4)
    let first = try XCTUnwrap(c[4]?.key)
    c.move(4, by: 1)
    XCTAssertEqual(c.inChain(1).map { $0?.sound }, ["fx1", "fx0", "fx2", "fx3"])
    XCTAssertEqual(c[5]?.key, first, "what it was turned to goes with it")
    c.move(7, by: 1)
    c.move(4, by: -1)
    XCTAssertEqual(c.of.count, 4)
    XCTAssertNil(c[8], "none leaves its chain")
    c.pass(5, true)
    c.exchange(5, for: "other")
    XCTAssertEqual(c[5]?.off, true)
    c.clear(4)
    XCTAssertEqual(c.room(in: 1), 4, "the others stay where they are")
    c.put("other", at: 4)
    XCTAssertEqual(Set(c.of.values.map { $0.key }).count, 4, "the same effect twice has knobs of its own each time")
    XCTAssertEqual(try JSONDecoder().decode(EffectChains.self, from: JSONEncoder().encode(c)), c)
    let odd = #"{"2":{"sound":"a","tag":1,"off":false},"3":{"sound":"b","tag":1,"off":false},"99":{"sound":"c","tag":2,"off":false}}"#
    XCTAssertEqual(try JSONDecoder().decode(EffectChains.self, from: Data(odd.utf8)).of.keys.sorted(), [2])
  }

  func testAReadyChainTakesTheWholeChain() throws {
    var c = EffectChains()
    c.put("a", at: 4)
    c.put("b", at: 7)
    c.put("c", at: 0)
    let old = Set(c.of.values.map { $0.key }), keys = c.fill(1, with: ["x", "x", "y"])
    XCTAssertEqual(c.inChain(1).map { $0?.sound }, ["x", "x", "y", nil])
    XCTAssertEqual(c[0]?.sound, "c", "the other chains stay")
    XCTAssertEqual(Set(keys).count, 3)
    XCTAssertTrue(old.isDisjoint(with: keys))
    XCTAssertEqual(c.fill(9, with: ["x"]), [])
    // the ones that are in the app: each says what it is, and finds the sounds it names
    let modules = URL(fileURLWithPath: #filePath).deletingLastPathComponent().deletingLastPathComponent().deletingLastPathComponent().appendingPathComponent("modules")
    let all = ReadyChain.read(try Data(contentsOf: modules.appendingPathComponent("chains.json")))
    XCTAssertGreaterThan(all.count, 8)
    for r in all { for e in r.effects {
      let at = modules.appendingPathComponent(e.module)
      let i = try XCTUnwrap(GlowInstrument(module: Data(contentsOf: at.appendingPathComponent("module.json")), sounds: Data(contentsOf: at.appendingPathComponent("sounds.json"))))
      XCTAssertTrue(i.isEffect && i.sounds.contains { $0.name == e.sound }, "\(r.id): \(e.id)")
      XCTAssertTrue((e.knobs ?? [:]).keys.allSatisfy { k in i.rows.contains { $0.key == k } })
    } }
    let l = HubList(items: HubItem.chains(all))
    XCTAssertEqual(l.shelves, [.chains])
    XCTAssertEqual(l.shown(typed: "dub").first?.name, "Dub Room")
  }

  func testThePageKnowsWhoseChainsHaveAnEffect() throws {
    let l = modules()
    var c = EffectChains()
    c.put("slap", at: 5)
    c.put("slap", at: 17)
    XCTAssertEqual(l.chains(with: try XCTUnwrap(l.item("e")), c), [1, EffectChains.everything])
    XCTAssertTrue(l.chains(with: try XCTUnwrap(l.item("s")), c).isEmpty)
  }

  func testACablesDepthIsSetAndSaid() {
    var c = Cables.One(from: .player(0, .press), to: .player(0), module: "m", row: "r", depth: 0.4)
    XCTAssertEqual(c.far, "+40 %")
    c.reach(-0.256)
    XCTAssertEqual(c.depth, -0.256)
    XCTAssertEqual(c.far, "-26 %")
    c.reach(0.029)                                // (near the middle it is nothing)
    XCTAssertEqual(c.depth, 0)
    XCTAssertEqual(c.far, "0 %")
  }

  /// A cable is of the seat: it waits while another module is there, and goes with an effect that is taken out.
  func testCablesAreKeptAndFindTheirEnds() throws {
    let modules = URL(fileURLWithPath: #filePath).deletingLastPathComponent().deletingLastPathComponent().deletingLastPathComponent().appendingPathComponent("modules")
    func read(_ id: String) throws -> GlowInstrument {
      let at = modules.appendingPathComponent(id)
      return try XCTUnwrap(GlowInstrument(module: Data(contentsOf: at.appendingPathComponent("module.json")), sounds: Data(contentsOf: at.appendingPathComponent("sounds.json"))))
    }
    let synth = try read("atelier.syn.example"), punch = try read("atelier.eff.punch")
    XCTAssertEqual(synth.gives.map { $0.key }, ["loud"])
    XCTAssertEqual(punch.gives.map { $0.name }, ["Each cut", "Lean"])
    XCTAssertFalse(synth.gives.contains { $0.both })
    let at = modules.appendingPathComponent("atelier.syn.example"), text = try String(contentsOf: at.appendingPathComponent("module.json"), encoding: .utf8).replacingOccurrences(of: "\"dir\": \"out\", \"min\": 0", with: "\"dir\": \"out\", \"min\": -1")
    let swings = try XCTUnwrap(GlowInstrument(module: Data(text.utf8), sounds: Data(contentsOf: at.appendingPathComponent("sounds.json"))))
    XCTAssertEqual(swings.gives.map { $0.both }, [true], "what goes from -1 to 1 moves a knob to both sides")
    let row = try XCTUnwrap(synth.rows.firstIndex { !$0.steps }), key = synth.rows[row].key
    var chains = EffectChains()
    chains.put("a", at: 5)
    let tag = try XCTUnwrap(chains[5]).tag
    func stands(_ e: Cables.End, _ module: String) -> Cables.Stands? { e == .player(1) ? (of: synth, seat: 3) : e == .effect(tag) ? (of: punch, seat: Int(GLOW_SEAT_PLACE) + 5) : nil }
    var c = Cables()
    func put(_ f: Cables.From, _ r: String, _ d: Double) { XCTAssertTrue(c.put(Cables.One(from: f, to: .player(1), module: synth.id, row: r, depth: d))) }
    put(.player(2, .press), key, 0.5)
    put(.wave(.ramp, 8), key, -4)
    put(.out(.effect(tag), module: punch.id, port: "lean"), key, 0.25)
    put(.out(.player(0), module: synth.id, port: "loud"), key, 1)
    put(.wave(.sine, 1), "gone", 1)
    let lean = Int(GLOW_SOCKETS) * (Int(GLOW_SEAT_PLACE) + 5) + 1, player = Int(GLOW_SOCKETS) * (Int(GLOW_SEAT_PLACE) + Int(GLOW_FX_PLACES)), wave = Int(GLOW_LANE_WAVE_AT)
    XCTAssertEqual(Int(GLOW_LANE_HAND_AT), player + 16)
    XCTAssertEqual(wave, Int(GLOW_LANE_HAND_AT) + 3 * GlowSteer.hands)
    let want = [GlowWire(lane: player + 9, row: row, depth: 0.5), GlowWire(lane: wave + 6 + 3, row: row, depth: -1), GlowWire(lane: lean, row: row, depth: 0.25)]
    XCTAssertEqual(c.wires(into: [.player(1)], of: synth, stands), want, "what is not there now, and a knob there is not, are left out")
    XCTAssertEqual(c.wires(into: [.player(1)], of: punch, stands), [], "they wait while another module is there")
    XCTAssertEqual(try JSONDecoder().decode(Cables.self, from: JSONEncoder().encode(c)), c)

    let odd = #"[{"from":"wave/sine/3","to":"p1","module":"m","row":"r","depth":1},{"from":"moon","to":"p1","module":"m","row":"r","depth":1},{"from":"player/0/loud","to":"p1","module":"m","row":"r","depth":0.5,"new":true},7]"#
    XCTAssertEqual(try JSONDecoder().decode(Cables.self, from: Data(odd.utf8)).all.map { $0.from }, [.player(0, .loud)], "one that makes no sense does not cost the others")

    c.put(Cables.One(from: .wave(.chance, 2), to: .effect(tag), module: punch.id, row: "x", depth: 1))
    chains.move(5, by: 1)
    var same = c
    same.stay(with: chains)
    XCTAssertEqual(same, c, "an effect that moves keeps its cables")
    chains.clear(6)
    c.stay(with: chains)
    XCTAssertEqual(c.all.count, 4, "to it and from it: both are gone with it")
    while c.put(Cables.One(from: .wave(.sine, 1), to: .player(1), module: synth.id, row: key, depth: 0)) {}
    XCTAssertEqual(c.into(.player(1), synth.id).count, Cables.most)
  }

  /// A pad that steers: its cables, whose words are in songs, and a finger that moves what they come from.
  func testAPadSteers() throws {
    XCTAssertEqual(GlowSteer.hands, GlowStage.tracks + 1)
    for h in 0..<GlowSteer.hands { for p in Cables.Push.allCases {
      let f = Cables.From.steer(h, p)
      XCTAssertEqual(Cables.From(f.word), f)
    } }
    XCTAssertEqual(Cables.From.steer(2, .up).word, "steer/2/up")
    XCTAssertEqual(Cables.lane(.steer(2, .up)) { _, _ in nil }, Int(GLOW_LANE_HAND_AT) + 7)
    for odd in ["steer/5/up", "steer/-1/up", "steer/0/down", "steer/0"] { XCTAssertNil(Cables.From(odd), odd) }

    let engine = try XCTUnwrap(GlowEngine())
    XCTAssertNil(GlowSteer(engine: engine, hand: GlowSteer.hands, runs: false))
    let s = try XCTUnwrap(GlowSteer(engine: engine, hand: 0, runs: false))
    var told = 0
    s.onChange = { told += 1 }
    s.finger(.down, 1, x: 1000, y: 1000, z: 0.2, ms: 100)
    s.finger(.moved, 1, x: 1500, y: 0, z: 0.5, ms: 110)
    XCTAssertEqual([s.state.across, s.state.up, s.state.press], [0.5, 1, 0.5])
    XCTAssertEqual([s.state.x, s.state.y, s.state.x0, s.state.y0], [0.75, 0, 0.5, 0.5])
    XCTAssertEqual(told, 2)
    s.hold = true
    XCTAssertFalse(s.state.holds, "the finger is there")
    s.finger(.up, 1, x: 1500, y: 0, z: 0, ms: 120)
    s.tick(ms: 400)
    XCTAssertTrue(s.state.holds)
    XCTAssertEqual([s.state.across, s.state.up, s.state.press], [0.5, 1, 0])
    s.letGo()
    XCTAssertFalse(s.state.holds)
    XCTAssertTrue(s.hold, "the next push is held again")
    s.sides = [.right, .deep]
    XCTAssertEqual(s.sides.rawValue, 17)
  }

  private func backGroups(modules: Int, pads: Int = 1) -> [BackGroup] {
    let ink = RGB(0xF7A92B)
    return BackGroup.players(["Left pad", "Keys", "Right pad", "Fourth"], [ink, ink, ink, ink]) + [.waves(ink)] + (0..<pads).map { .steers($0, "Left pad steers") } + (0..<modules).map { m in
      BackGroup(name: "Chops", letter: "B", ink: ink, sources: (0...(m % 3)).map { BackSource(from: .out(.player(0), module: "m\(m)", port: "\($0)"), name: "Out", sign: .letter("B"), ink: ink) })
    }
  }
  /// The back of a module: every socket and knob is there, a finger's size apart, on each iPad and both ways up.
  func testTheBackOfAModuleFits() {
    for (w, h) in [(1101.0, 650.0), (712.0, 1030.0), (1334, 930), (992, 1260)] {
      for (modules, pads) in [(0, 0), (1, 1), (4, 1), (4, 5), (12, 2)] {
        let groups = backGroups(modules: modules, pads: pads), at = "\(w)x\(h), \(modules), \(pads)"
        var seen = Set<Int>(), pages = 1, page = 0
        while page < pages {
          let p = BackPlan(width: w, height: h, groups: groups, knobs: 40, page: page)
          pages = p.sourcePages
          let all = p.rows.flatMap { $0.sockets }
          for (i, a) in all.enumerated() {
            XCTAssertTrue(a.x > 40 && a.y > 40 && a.x < w - 36 && a.y < h - 36, at)
            for b in all[(i + 1)...] { XCTAssertGreaterThanOrEqual(hypot(a.x - b.x, a.y - b.y), 44, at) }
            for c in p.cells { XCTAssertGreaterThan(hypot(a.x - c.x, a.y - c.y), 60, at) }
          }
          XCTAssertGreaterThanOrEqual(p.cells.count, 8, at)
          for (i, a) in p.cells.enumerated() {
            XCTAssertTrue(a.x > 70 && a.x < w - 70 && a.y > 60 && a.y + 90 <= p.foot.y + 6, at)
            for b in p.cells[(i + 1)...] { XCTAssertTrue(abs(a.x - b.x) >= 116 || abs(a.y - b.y) >= 146, at) }
            XCTAssertEqual(p.under(BackPlan.Spot(x: a.x + 36, y: a.y + 10), plugs: []), .knob(i), at)
            XCTAssertEqual(p.drop(a), i, at)
          }
          for (r, row) in p.rows.enumerated() { for (n, s) in row.sockets.enumerated() { XCTAssertEqual(p.under(s, plugs: []), .source(row: r, n: n), at) } }
          XCTAssertTrue(p.foot.x > 20 && p.foot.x + p.foot.width < w - 16 && p.foot.y + p.foot.height < h - 16, at)
          seen.formUnion(p.rows.map { $0.group })
          page += 1
        }
        XCTAssertEqual(seen.count, groups.count, "every source is on some page: " + at)
      }
    }
  }

  /// What a hand does there: pull a cable in, turn its ring, pull it out, and nothing is lost when the touch is taken away.
  func testAHandAtTheBackOfAModule() {
    var hand = BackHand(end: .player(0), module: "m"), c = Cables()
    let rows = ["a", "b"], source: (Int, Int) -> Cables.From = { _, n in .player(1, Cables.Does.allCases[n]) }
    func spot(_ x: Double, _ y: Double) -> BackPlan.Spot { BackPlan.Spot(x: x, y: y) }
    @discardableResult func down(_ u: BackPlan.Under?, _ x: Double, _ y: Double) -> Bool { hand.down(u, spot(x, y), source: source, row: { rows.indices.contains($0) ? rows[$0] : nil }, &c) }
    down(.source(row: 0, n: 1), 100, 100)
    hand.move(spot(300, 200), &c)
    XCTAssertTrue(c.isEmpty, "it hangs from the hand")
    XCTAssertTrue(hand.up(onto: "a", &c))
    XCTAssertEqual(c.all, [Cables.One(from: .player(1, .press), to: .player(0), module: "m", row: "a", depth: 0.4)])
    XCTAssertEqual(hand.picked, 0)
    down(.knob(0), 100, 100)
    hand.move(spot(100, 25), &c)
    XCTAssertTrue(hand.up(onto: nil, &c))
    XCTAssertEqual(c.all[0].depth, 0.9, accuracy: 0.001)
    down(.knob(0), 100, 100)
    hand.move(spot(100, 900), &c)
    XCTAssertTrue(hand.up(onto: nil, &c))
    XCTAssertEqual(c.all[0].depth, -1)
    down(.plug(0), 100, 100)
    hand.move(spot(200, 100), &c)
    XCTAssertTrue(c.isEmpty)
    XCTAssertTrue(hand.up(onto: nil, lost: true, &c))
    XCTAssertEqual(c.all.map { $0.row }, ["a"], "the touch was taken away: it is in as before")
    down(.plug(0), 100, 100)
    hand.move(spot(200, 100), &c)
    XCTAssertTrue(hand.up(onto: "b", &c))
    XCTAssertEqual(c.all.map { [$0.row, "\($0.depth)"] }, [["b", "-1.0"]], "in another knob, and as far as before")
    down(.source(row: 0, n: 0), 10, 10)
    XCTAssertTrue(hand.up(onto: nil, &c))
    XCTAssertEqual(hand.armed, .player(1, .loud))
    down(.knob(0), 100, 100)
    XCTAssertTrue(hand.up(onto: nil, &c))
    XCTAssertEqual(c.all.count, 2, "a socket and a knob tapped: it is in without a drag")
    XCTAssertNil(hand.armed)
    down(.source(row: 0, n: 2), 10, 10)
    XCTAssertTrue(hand.up(onto: nil, &c))
    down(.plug(1), 100, 100)
    XCTAssertTrue(hand.up(onto: nil, &c))
    XCTAssertEqual(c.all.map { $0.row }, ["b", "a", "a"], "and beside a cable that the knob has already, though the finger lands on its plug")
    XCTAssertNil(hand.armed)
    XCTAssertEqual(hand.picked, 2)
    hand.pullOut(&c)
    down(.source(row: 0, n: 2), 10, 10)
    XCTAssertTrue(hand.up(onto: nil, &c))
    down(.source(row: 0, n: 3), 10, 10)
    hand.move(spot(200, 100), &c)
    XCTAssertTrue(hand.up(onto: "b", &c))
    XCTAssertNil(hand.armed, "a cable that is pulled in takes the place of a socket that was tapped before")
    hand.pullOut(&c)
    down(.plug(1), 1, 1)
    XCTAssertTrue(hand.up(onto: nil, &c))
    hand.pullOut(&c)
    XCTAssertEqual(c.all.map { $0.row }, ["b"])
    down(.plug(0), 1, 1)
    XCTAssertTrue(hand.up(onto: nil, &c))
    XCTAssertEqual(hand.picked, 0, "a tap on a plug picks it")
    while c.put(Cables.One(from: .wave(.sine, 1), to: .player(0), module: "m", row: "a", depth: 0)) {}
    down(.source(row: 0, n: 0), 10, 10)
    hand.move(spot(200, 100), &c)
    XCTAssertFalse(hand.up(onto: "a", &c), "there is room for no more")
    XCTAssertFalse(hand.busy)
    XCTAssertTrue(hand.full, "and the page can say so")
    down(nil, 1, 1)
    XCTAssertTrue(hand.up(onto: nil, &c))
    XCTAssertFalse(hand.full)
  }

  /// A finger that moves does what it does without a tapped socket; and what a touch did that is taken away is undone.
  func testATappedSocketWaitsOnlyForATap() {
    var hand = BackHand(end: .player(0), module: "m"), c = Cables()
    let rows = ["a", "b"]
    func spot(_ x: Double, _ y: Double) -> BackPlan.Spot { BackPlan.Spot(x: x, y: y) }
    func down(_ u: BackPlan.Under?, _ x: Double, _ y: Double) { XCTAssertTrue(hand.down(u, spot(x, y), source: { _, n in .player(1, Cables.Does.allCases[n]) }, row: { rows.indices.contains($0) ? rows[$0] : nil }, &c)) }
    func tap(_ u: BackPlan.Under) {
      down(u, 100, 100)
      XCTAssertTrue(hand.up(onto: nil, &c))
    }
    c.put(Cables.One(from: .wave(.sine, 4), to: .player(0), module: "m", row: "a", depth: 0.2))
    tap(.source(row: 0, n: 1))
    down(.knob(0), 100, 100)
    hand.move(spot(100, 25), &c)
    XCTAssertTrue(hand.up(onto: nil, &c))
    XCTAssertEqual(c.all.map { $0.depth }, [0.7], "a ring turns, and no cable goes in")
    XCTAssertNil(hand.armed)
    down(.knob(0), 100, 100)
    hand.move(spot(100, 175), &c)
    XCTAssertEqual(c.all[0].depth, 0.2, accuracy: 0.001)
    XCTAssertTrue(hand.up(onto: nil, lost: true, &c))
    XCTAssertEqual(c.all[0].depth, 0.7, "the touch was taken away: the ring stands as before")
    tap(.source(row: 0, n: 1))
    down(.plug(0), 100, 100)
    hand.move(spot(200, 100), &c)
    XCTAssertTrue(c.isEmpty, "a plug that is pulled comes out")
    XCTAssertTrue(hand.up(onto: "b", &c))
    XCTAssertEqual(c.all.map { $0.row }, ["b"])
    XCTAssertNil(hand.armed)
    tap(.source(row: 0, n: 1))
    down(.knob(0), 100, 100)
    XCTAssertTrue(hand.up(onto: nil, lost: true, &c))
    XCTAssertEqual(c.all.count, 1, "a tap that was taken away puts nothing in")
    XCTAssertNotNil(hand.armed)
    hand.otherKnobs()
    XCTAssertNotNil(hand.armed, "it waits for a knob of another page too")
    tap(.knob(0))
    XCTAssertEqual(c.all.map { $0.row }, ["b", "a"])
    tap(.source(row: 0, n: 1))
    hand.otherSources()
    XCTAssertNil(hand.armed, "its socket is out of sight")
    tap(.source(row: 0, n: 1))
    down(.knob(1), 100, 100)
    hand.move(spot(100, 60), &c)
    XCTAssertTrue(hand.up(onto: "b", &c))
    XCTAssertEqual(c.all.count, 2, "a finger that moves over a knob without a cable puts nothing in")
    XCTAssertNil(hand.armed, "and the socket is forgotten")
    down(.knob(1), 100, 100)
    XCTAssertTrue(hand.up(onto: nil, &c))
    XCTAssertEqual(c.all.count, 2)
  }

  /// Steer's weave: a finger that lands moves nothing, sliding takes the threads along, and let go it swings back and rests.
  func testTheWeaveFollowsAndComesToRest() {
    var s = Steering.Scene(), list = LightList(room: Steering.room + 1)
    func rests(within seconds: Double, frame: Double = 1.0 / 120) -> Bool {
      for _ in 0..<Int(seconds / frame) {
        if s.step(frame) { return true }
        XCTAssertLessThan(abs(s.sway.0) + abs(s.sway.1), 3.6, "the spring runs away")
      }
      return false
    }
    XCTAssertTrue(s.step(1.0 / 120), "nobody is there")
    let flat = s.bent(0.3, 0.7)
    XCTAssertEqual([flat.x, flat.y, flat.near], [0.3, 0.7, 0])
    (s.state.on, s.state.x0, s.state.y0, s.state.x, s.state.y) = (true, 0.3, 0.6, 0.3, 0.6)
    XCTAssertTrue(rests(within: 1))
    let held = s.bent(0.3, 0.6)
    XCTAssertEqual(held.x, 0.3, accuracy: 0.001)
    XCTAssertEqual(held.y, 0.6, accuracy: 0.001)
    // (all the way to the right and half the way up)
    (s.state.across, s.state.up, s.state.x, s.state.y) = (1, 0.5, 1, 0.3)
    XCTAssertTrue(rests(within: 1.5))
    let taken = s.bent(0.3, 0.6)
    XCTAssertEqual(taken.x, 1, accuracy: 0.01, "the thread is under the finger")
    XCTAssertEqual(taken.y, 0.3, accuracy: 0.01)
    for e in [0.0, 1] { XCTAssertEqual(s.bent(e, 0.5).x, e, accuracy: 0.001, "the frame holds the edges") }
    s.state.press = 1
    XCTAssertTrue(rests(within: 1))
    s.knobs = Steering.Side.allCases.flatMap { side in (0..<3).map { Steering.Knob(name: "K\($0)", side: side, stands: 0.4, far: 0.5) } }
    s.boxes = Steering.boxes(s.knobs, width: s.width, height: s.height)
    s.state.hold = true
    Steering.draw(s, in: &list)
    XCTAssertLessThanOrEqual(list.shapes.count, Steering.room)
    XCTAssertTrue(list.shapes.allSatisfy { $0.centre.x.isFinite && $0.centre.y.isFinite && $0.extent.x >= 0 && $0.extent.y >= 0 })
    s.state = GlowSteer.State()
    XCTAssertTrue(rests(within: 6), "it swings and comes to rest")
    s.state.across = 1
    XCTAssertTrue(rests(within: 20, frame: 0.1), "also where the frames are slow")
  }

  func testTheNamesOfSteersKnobsStandApart() {
    func knob(_ side: Steering.Side, _ far: Double = 0.5) -> Steering.Knob { Steering.Knob(name: "Shimmer", side: side, stands: 0.5, far: far) }
    for size in [(240.0, 240.0), (300, 420), (548, 548), (700, 380)] {
      for each in 1...4 {
        let all = Steering.Side.allCases.flatMap { [Steering.Knob](repeating: knob($0), count: each) }, b = Steering.boxes(all, width: size.0, height: size.1).compactMap { $0 }
        XCTAssertGreaterThanOrEqual(b.count, 4, "\(each) on \(size)")
        for (i, one) in b.enumerated() {
          XCTAssertTrue(one.x >= 0 && one.y >= 0 && one.x + one.width <= size.0 && one.y + one.height <= size.1, "\(each) on \(size)")
          for other in b[(i + 1)...] { XCTAssertFalse(one.meets(other), "\(each) on \(size)") }
        }
      }
    }
    var s = GlowSteer.State()
    (s.across, s.press) = (-1, 1)
    XCTAssertEqual([knob(.left).now(s), knob(.right).now(s), knob(.right, 0.2).now(s), knob(.deep, -0.3).now(s)], [1, 0, 0.3, 0.2])
  }

  /// A song says which pads have Steer behind their notes; one from before has the chord pad behind all.
  func testASongKnowsWhichPadsSteer() throws {
    let engine = try XCTUnwrap(GlowEngine()), stage = GlowStage(engine: engine, keep: nil)
    let song = SongBody(stage: stage.kept, dials: Dials(reading: engine), book: ChordBook(), steers: [-1, 2])
    XCTAssertEqual(try JSONDecoder().decode(SongBody.self, from: JSONEncoder().encode(song)), song)
    var o = try XCTUnwrap(JSONSerialization.jsonObject(with: JSONEncoder().encode(song)) as? [String: Any]), want = song
    want.steers = []
    let plain = try XCTUnwrap(JSONSerialization.jsonObject(with: JSONEncoder().encode(want)) as? [String: Any])
    XCTAssertNil(plain["steers"], "without Steer it is the song it was")
    XCTAssertNotNil(plain["cables"])
    XCTAssertNotNil(o.removeValue(forKey: "steers"))
    XCTAssertEqual(plain as NSDictionary, o as NSDictionary)
    XCTAssertEqual(try JSONDecoder().decode(SongBody.self, from: JSONSerialization.data(withJSONObject: o)), want)
    o["steers"] = "x"
    XCTAssertEqual(try JSONDecoder().decode(SongBody.self, from: JSONSerialization.data(withJSONObject: o)), want)
    o["steers"] = [0, 9, -7]
    XCTAssertEqual(try JSONDecoder().decode(SongBody.self, from: JSONSerialization.data(withJSONObject: o)).steers, [0])
  }

  /// An effect put in place of another, the newest in the song, is another one: a cable into the old one goes with it.
  func testAReplacedEffectLosesItsCables() throws {
    var chains = EffectChains()
    chains.put("a", at: 1)
    chains.put("b", at: 5)
    let old = try XCTUnwrap(chains[5]).tag
    var cables = Cables()
    XCTAssertTrue(cables.put(Cables.One(from: .wave(.sine, 4), to: .effect(old), module: "m", row: "r", depth: 0.5)))
    chains.put("c", at: 5)
    XCTAssertNotEqual(chains[5]?.tag, old)
    cables.stay(with: chains)
    XCTAssertTrue(cables.isEmpty)
  }

  /// A song from before there were cables opens as it was, with none; and one whose cables make no sense still opens.
  func testAnOlderSongHasNoCables() throws {
    let engine = try XCTUnwrap(GlowEngine()), stage = GlowStage(engine: engine, keep: nil)
    var chains = EffectChains()
    chains.put("a", at: 5)
    var dials = Dials(reading: engine)
    dials.tracks[1].lean = true
    var cables = Cables()
    XCTAssertTrue(cables.put(Cables.One(from: .wave(.sine, 4), to: .player(1), module: "m", row: "r", depth: 0.5)))
    let song = SongBody(stage: stage.kept, dials: dials, book: ChordBook(), chains: chains, cables: cables)
    XCTAssertEqual(try JSONDecoder().decode(SongBody.self, from: JSONEncoder().encode(song)), song)
    var o = try XCTUnwrap(JSONSerialization.jsonObject(with: JSONEncoder().encode(song)) as? [String: Any])
    XCTAssertNotNil(o.removeValue(forKey: "cables"))
    var want = song
    want.cables = Cables()
    XCTAssertEqual(try JSONDecoder().decode(SongBody.self, from: JSONSerialization.data(withJSONObject: o)), want, "all else is as it was")
    for odd in ["x", 7, ["a": 1], [1, "y"]] as [Any] {
      o["cables"] = odd
      XCTAssertEqual(try JSONDecoder().decode(SongBody.self, from: JSONSerialization.data(withJSONObject: o)), want)
    }
  }

  func testTheEngineHasAPlaceForEach() throws {
    let engine = try XCTUnwrap(GlowEngine())
    XCTAssertEqual(EffectChains.places, Int(GLOW_FX_PLACES))
    XCTAssertEqual(EffectChains.long, Int(GLOW_CHAIN))
    engine.set(GS_FX_OFF, EffectChains.places - 1, 1)
    _ = render(engine)
    XCTAssertEqual(engine.get(GS_FX_OFF, EffectChains.places - 1), 1)
    XCTAssertEqual(engine.get(GS_FX_OFF, 0), 0)
  }

  func testAModuleIsFoundByItsNameItsKindAndItsSounds() {
    let l = modules()
    XCTAssertEqual(l.shown(typed: "kno").first?.id, "s")
    XCTAssertEqual(l.shown(typed: "echo").map { $0.id }, ["e"])
    XCTAssertEqual(l.shown(typed: "bass").map { $0.id }, ["s"], "one of its sounds is one")
    XCTAssertEqual(l.item("s")?.sounds(for: "bass").map { $0.name }, ["Gong"])
    XCTAssertEqual(l.item("s")?.sounds(for: "knock").count, 2, "the module was meant: all it has")
    XCTAssertTrue(l.shown(typed: "zither").isEmpty)
    XCTAssertEqual(l.shown(typed: "  ").count, l.items.count)
  }

  func testWhoHasAModule() {
    let l = modules(), now = ["mine/bell", "own/PIANO", "mine/gong", "mine/slap"]
    XCTAssertEqual(l.players(with: l.item("s")!, now), [0, 2])
    XCTAssertEqual(l.players(with: l.item("p")!, now), [])
    XCTAssertEqual(l.players(with: l.item("s")!, now, [nil, now[0], now[1], "nobody"]), [0, 1, 2], "in either of its places, and once")
    XCTAssertEqual(l.item(with: "mine/slap")?.id, "e")
    XCTAssertNil(l.item(with: "own/PIANO"))
    XCTAssertEqual(l.item("s")?.first(loved: ["mine/gong"])?.name, "Gong")
    XCTAssertEqual(l.item("s")?.first(loved: [])?.name, "Bell")
    XCTAssertEqual(SoundShelf.id(SoundShelf.mine("a/b")), "a/b")
  }

  // MARK: the rack

  func testTheRackFitsAndEveryPlaceIsAFingersSize() {
    for (w, h) in DeskTests.windows {
      let l = StageLayout(width: w, height: h, touched: false), wide = l.wide ? w - 2 * l.margin - max(300, w * 0.29) : w - 2 * l.margin
      for tall in [RackPlan.least, 312, 420] {
        let p = RackPlan(width: wide, height: tall), all = p.players + p.places + [p.all], at = "\(Int(w))x\(Int(h)) \(tall)"
        XCTAssertEqual(p.places.count, EffectChains.places)
        for (i, a) in all.enumerated() {
          XCTAssertGreaterThanOrEqual(min(a.w, a.h), 44, at)
          XCTAssertTrue(a.x >= 0 && a.y >= 0 && a.right <= wide + 0.01 && a.foot <= tall + 0.01, at)
          for b in all[(i + 1)...] { XCTAssertFalse(a.x < b.right - 0.01 && b.x < a.right - 0.01 && a.y < b.foot - 0.01 && b.y < a.foot - 0.01, "two lie on each other \(at)") }
        }
        XCTAssertGreaterThan(p.all.x, p.turn + 9 + 5 * 3, "the strands climb beside the whole \(at)")
      }
    }
  }

  func testWhatAFingerCarries() {
    for l in [RackLoad.module("/module/x:y"), .place(0), .place(19)] { XCTAssertEqual(RackLoad(words: l.words), l) }
    for s in ["", "hello", "atelier-rack:", "atelier-rack:p:20", "atelier-rack:p:-1", "atelier-rack:p:x"] { XCTAssertNil(RackLoad(words: s), s) }
    var c = EffectChains()
    c.put("a", at: 1)
    c.put("b", at: 17)
    let a = c[1]?.key
    c.trade(1, 17)
    XCTAssertEqual([c[1]?.sound, c[17]?.sound], ["b", "a"])
    XCTAssertEqual(c[17]?.key, a, "its knobs go with it")
    c.trade(17, 6)
    XCTAssertNil(c[17])
    c.trade(6, 99)
    XCTAssertEqual(c[6]?.sound, "a")
  }

  func testTheBoardsOfTheShelves() {
    let items = modules().shown(), all = HubBoard.boards(items, across: 2)
    XCTAssertEqual(all.flatMap { $0.items }, items)
    XCTAssertEqual(all.first?.parts, [HubBoard.Part(shelf: .synths, at: 0, long: 1), HubBoard.Part(shelf: .effects, at: 1, long: 1)])
    XCTAssertTrue(all.allSatisfy { $0.parts.first?.at == 0 }, "each board says what begins it")
    XCTAssertTrue(HubBoard.boards([], across: 0).isEmpty)
    XCTAssertEqual(HubBoard.boards(items, across: 0).count, items.count)
  }

  func testEveryEffectDoesSomethingToAStrand() throws {
    for (name, turn) in [("Big Reverb", Strand.Turn.hall), ("Room Reverb", .room), ("Bitcrusher", .crush), ("Chorus", .weave), ("Compressor", .squeeze), ("EQ", .hills), ("Flanger", .flange), ("Grain Delay", .grain),
                         ("Noise Gate", .gate), ("Phaser", .phase), ("Punch-ins", .cut), ("Simple Delay", .echo), ("Simple Dist", .bite), ("Utility Gain", .gain), ("Zog", .bend)] {
      XCTAssertEqual(Strand.Turn(name: name, about: ""), turn, name)
    }
    XCTAssertEqual(Strand.Turn(name: "Zog", about: "Repeats, like an echo in a valley."), .echo)
    func line(_ s: Strand) -> [Double] { s.threads.flatMap { one in (0..<200).map { one.y(Double($0) / 180, 3.1) } } }
    let plain = Strand.sound(1, loud: 1)
    let gaps = line(plain.through(.grain)).map { $0.isNaN }
    for t in [Strand.Turn.bite, .gate, .squeeze, .hills, .gain, .bend] {
      XCTAssertEqual(line(plain.through([.grain, t])).map { $0.isNaN }, gaps, "\(t) leaves the grain's gaps open")
    }
    for t in Strand.Turn.allCases {
      let s = plain.through(t), y = line(s)
      XCTAssertTrue(s.threads.count != 1 || zip(y, line(plain)).contains { abs($0 - $1) > 0.05 }, "\(t) is seen")
      XCTAssertTrue(y.allSatisfy { $0.isNaN || abs($0) < 4 }, "\(t)")
      XCTAssertGreaterThan(y.filter { $0.isFinite }.count, 100, "\(t)")
    }
    let most = plain.through([.echo, .hall, .grain, .weave])
    XCTAssertEqual(most.threads.count, Strand.most)
    XCTAssertLessThan(line(Strand.sound(1, loud: 0)).map { abs($0) }.max() ?? 1, 0.1, "a silent one is nearly still")
  }

  // MARK: the keys

  func testTheKeysFollowTheHand() {
    for whites in [8, 14, 15, 22, 29] {
      for note in 21...108 {
        let low = Keys.follow(note, low: 48, whites: whites)
        XCTAssertEqual(low % 12, 0, "from a C")
        if note >= 24, note < 84 + 12 { XCTAssertTrue((low...Keys.high(low: low, whites: whites)).contains(note), "\(note) in sight of \(whites) from \(low)") }
      }
      XCTAssertEqual(Keys.follow(55, low: 48, whites: whites), 48, "what is in sight stays")
    }
  }

  // MARK: the readout at the top

  func testTheReadoutStandsInTheMiddle() {
    for (w, h) in DeskTests.windows {
      let l = StageLayout(width: w, height: h, touched: true), inside = w - 2 * l.margin, at = "\(Int(w))x\(Int(h))"
      if l.lineBelow {
        XCTAssertLessThanOrEqual(l.readout, inside, at)
      } else {
        XCTAssertLessThanOrEqual(Double(StagePage.allCases.count) * StageLayout.tab, (inside - l.readout) / 2 - 11, "the pages' signs \(at)")
      }
      XCTAssertGreaterThanOrEqual(l.readout, 320, at)
    }
    XCTAssertEqual(Set(StagePage.allCases.map { $0.sign }).count, StagePage.allCases.count, "each page has a sign of its own")
    for sign in Sign.allCases {
      XCTAssertEqual(sign.layers.count, 4, sign.rawValue)
      XCTAssertFalse(sign.layers.allSatisfy { $0.isEmpty }, sign.rawValue)
      XCTAssertFalse(sign.says.isEmpty, sign.rawValue)
    }
  }

  func testEveryLineOfTheReadoutStaysInside() {
    for plot in TracePlot.allCases {
      for k in 0...20 {
        let p = Double(k) / 20, all = (0...200).map { plot.line(Double($0) / 200, p) }, ring = plot.ring(p)
        XCTAssertTrue(all.allSatisfy { $0 >= 0 && $0 <= 1 }, "\(plot) at \(p)")
        XCTAssertTrue((0...1).contains(ring.u) && (0...1).contains(ring.v), "\(plot)'s ring at \(p)")
      }
      let low = (0...200).map { plot.line(Double($0) / 200, 0.2) }, high = (0...200).map { plot.line(Double($0) / 200, 0.8) }
      XCTAssertTrue(zip(low, high).contains { abs($0 - $1) > 0.1 }, "what \(plot) does is seen")
    }
    XCTAssertEqual(TracePlot.of("Cutoff"), .cut)
    XCTAssertEqual(TracePlot.of("Growl"), .growl)
    XCTAssertEqual(TracePlot.of("Glide"), .glide)
    XCTAssertNil(TracePlot.known("Xyz"), "a name that says nothing stays beside its knob")
  }

  func testTheReadoutSaysWhatWasTurned() throws {
    let names = Told.Names(knob: { t, i in "Knob \(t)\(i)" }, effect: { "Effect \($0)" }, effectKnob: { "Part \($1) of \($0)" }, key: { "Key \($0)" }, scale: { "Scale \($0)" })
    let old = Dials.plain
    XCTAssertNil(Told.change(old, old, names))
    func said(_ change: (inout Dials) -> Void) throws -> TraceReading {
      var new = old
      change(&new)
      return try XCTUnwrap(Told.change(old, new, names)).reading
    }
    XCTAssertEqual(try said { $0.tracks[2].knobs[1] = 0.8 }, TraceReading(name: "Knob 21", value: "80", unit: "%", at: 0.8))
    XCTAssertEqual(try said { $0.tempo = 120 }.value, "120")
    XCTAssertEqual(try said { $0.tracks[0].arp = true }, TraceReading.flag("Arp", true))
    XCTAssertEqual(try said { $0.tracks[0].rhythm = 1 }.value, HandWords.rhythm[1])
    XCTAssertEqual(try said { $0.key = 3 }.value, "Key 3")
    // (a finger on a field moves two: the one that went farther is said)
    XCTAssertEqual(try said { ($0.slots[0].x, $0.slots[0].y) = ($0.slots[0].x + 0.05, $0.slots[0].y + 0.2) }.name, "Part 1 of \(old.slots[0].kind)")
  }

  func testTheReadoutRemembersWhereAKnobStood() {
    func at(_ v: Double) -> TraceReading { .percent("Bright", v) }
    let first = TraceTold.next(at(0.4), from: 0.3, after: nil, at: 10), then = TraceTold.next(at(0.6), from: 0.4, after: first, at: 10.5)
    XCTAssertEqual(then.was, 0.3, "the same turn goes on")
    XCTAssertEqual(TraceTold.next(at(0.7), from: 0.6, after: then, at: 13).was, 0.6, "a new one begins where the knob stands")
    XCTAssertEqual(TraceTold.next(.percent("Room", 0.7), from: 0.5, after: then, at: 10.6).was, 0.5)
    XCTAssertEqual(TraceReading(name: "Cutoff", said: "1.8 kHz", at: 0.5).unit, "kHz")
    XCTAssertEqual(TraceReading(name: "Shape", said: "Slow up", at: 0.5).value, "Slow up")
  }

  func testTheReadoutRestsWhenThereIsNothingToKnow() {
    var m = StageGuide.Moment()
    for page in StagePage.allCases {
      m.page = page
      XCTAssertNil(StageGuide.news(m), "\(page): what a page is for is not news")
      XCTAssertFalse(StageGuide.line(m).small.isEmpty, "\(page): a screen reader still hears it")
    }
    m.note = "Something happened."
    XCTAssertEqual(StageGuide.news(m)?.small, "Something happened.")
  }
}
