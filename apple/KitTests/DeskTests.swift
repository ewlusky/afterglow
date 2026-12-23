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

  func testOneRecordAtATimeIsTold() throws {
    var m = try stage()
    m.picture.next = GlowStage.Next(closing: 0, asked: 1, was: .recording)
    XCTAssertEqual(StageGuide.line(m).big, "Glass Harp loops at the end of its bar")
    XCTAssertEqual(StageGuide.line(m).small, "Press Record again for Night Keys.")
    m.picture.next = GlowStage.Next(closing: 0, asked: 1, was: .recording, closed: true)
    XCTAssertEqual(StageGuide.line(m).big, "Glass Harp’s loop is done")
    m.picture.next = GlowStage.Next(closing: 0, asked: 1, was: .armed)
    XCTAssertEqual(StageGuide.line(m).big, "Glass Harp is called off")
  }

  /// Whatever the state, there is something to read, and it has room: about 60 letters fit beside the tabs of the smallest
  /// iPad on its side.
  func testEveryPageAndPanelHasItsLine() throws {
    let panels: [StagePanel?] = [nil, .sounds, .layouts(.left), .layouts(.right), .song, .instruments]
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
    m.loading = 2
    XCTAssertEqual(StageGuide.state(2, m, chords: false, arp: false), "On its way")
    XCTAssertEqual(StageGuide.line(m).small, "Low Tide is on its way.")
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
    for i in d.slots.indices { d.slots[i] = Dials.Card(kind: Dials.first[i], x: 0.25 * Double(i), y: 0.75, z: 0.625, stays: i == 2) }
    (d.key, d.scale, d.volume, d.tone, d.space, d.tempo, d.click) = (9, 3, 0.75, 0.25, 0.875, 132, 2)
    return d
  }

  func testTheEngineHoldsWhatIsPutOnIt() throws {
    let engine = try XCTUnwrap(GlowEngine()), d = turned()
    d.put(on: engine)
    _ = render(engine)
    XCTAssertEqual(Dials(reading: engine), d)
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

  /// The four effects a new stage starts with can all be heard at once.
  func testTheFirstEffectsDoNotTakeTurns() throws {
    let engine = try XCTUnwrap(GlowEngine())
    let families = Set(Dials.first.map { Effects.family($0, engine) })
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
}
