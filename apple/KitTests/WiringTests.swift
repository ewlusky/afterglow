// ATELIER's tests – the wiring table's rules (Atelier/Wiring.swift) held to the owner's own sentences (the notes on the
// wiring, 1 January 2027), and to what the engine can carry. The modules are the real ones, read from modules/*/module.json.
// These are the tests of parked/wiring-table/rules.test.js, one for one and in their order: the sentence above each is
// that test's name.
// SPDX-License-Identifier: MIT – Copyright (c) 2027 Evan (ewlusky).

import Foundation
import XCTest
@testable import Atelier

final class WiringTests: XCTestCase {
  // What can stand on the table: the four seats of the stage, and every module. A module gives what its ports send out
  // besides its sound (Chops its hits and its kick, Larynx its mouth), and its family says where an effect usually stands.
  private static let instruments = [
    Wiring.Def(kind: .instrument, type: "pad-left", name: "Lightpad"),
    Wiring.Def(kind: .instrument, type: "keys", name: "LUMI Keys"),
    Wiring.Def(kind: .instrument, type: "pad-right", name: "Lightpad 2"),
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
    guard let d = WiringTests.defs[type] else {
      XCTFail("no module is called " + type)
      return Wiring.Def(kind: .sound, type: type, name: type)
    }
    return d
  }

  // A song as Atelier keeps one, cut down to what the table shows.
  private static let song = Wiring.Song(
    players: [
      Wiring.Song.Player(instrument: "pad-left", sounds: ["chops"], effects: ["compressor", "room-reverb"]),
      Wiring.Song.Player(instrument: "keys", sounds: ["prism"], effects: ["chorus", "model-delay"]),
      Wiring.Song.Player(instrument: "pad-right", sounds: ["knell", "tine"], effects: []),
      Wiring.Song.Player(instrument: "screen", sounds: ["larynx"], effects: [])
    ],
    everything: ["eq"],
    moves: [Wiring.Song.Move(from: .player(2), to: .effect(player: 1, 1))]
  )

  /// A table with the four instruments and eleven modules on it, each by its id.
  private struct Made {
    var s = Wiring()
    var pad = "", keys = "", pad2 = "", screen = ""
    var prism = "", knell = "", tine = "", chops = "", larynx = "", modelDelay = "", chorus = "", filter = "", eq = "", compressor = "", roomReverb = ""
  }
  private func table() -> Made {
    var t = Made()
    let all: [(String, WritableKeyPath<Made, String>)] = [
      ("pad-left", \.pad), ("keys", \.keys), ("pad-right", \.pad2), ("screen", \.screen),
      ("prism", \.prism), ("knell", \.knell), ("tine", \.tine), ("chops", \.chops), ("larynx", \.larynx), ("model-delay", \.modelDelay),
      ("chorus", \.chorus), ("filter", \.filter), ("eq", \.eq), ("compressor", \.compressor), ("room-reverb", \.roomReverb)
    ]
    for (type, at) in all { t[keyPath: at] = t.s.add(def(type)) }
    return t
  }
  private func song(_ t: Made) -> Wiring.Song { t.s.toSong(seats: WiringTests.seats) }
  private func players(_ t: Made) -> [Wiring.Song.Player] { song(t).players }
  private func player(_ instrument: String, _ sounds: [String], _ effects: [String]) -> Wiring.Song.Player { Wiring.Song.Player(instrument: instrument, sounds: sounds, effects: effects) }
  private func fiber(_ t: Made, _ id: String?) -> Wiring.Fiber? { t.s.fibers().first { $0.id == id } }
  private func waits(_ t: Made) -> [Wiring.Fiber] { t.s.fibers().filter { $0.kind == .waits } }

  // "If you connect an instrument/synth to a midi interface, or vice versa? That interface now plays that synth."
  func testAnInstrumentLinkedToASoundPlaysIt() {
    var t = table()
    XCTAssertEqual(t.s.connect(t.pad, t.prism).yes?.does, .plays)
    XCTAssertEqual(t.s.connect(t.knell, t.keys).yes?.does, .plays)   // vice versa
    XCTAssertEqual(players(t)[0].sounds, ["prism"])
    XCTAssertEqual(players(t)[1].sounds, ["knell"])
  }

  // "We don't even need separate ports, it's all by context and anything that doesn't work doesn't connect."
  func testWhatDoesNotWorkDoesNotConnect() {
    var t = table()
    for (a, b) in [(t.pad, Wiring.out), (t.prism, Wiring.out), (t.pad, t.pad), (t.chorus, t.chorus)] {
      let v = t.s.connect(a, b)
      XCTAssertEqual(v.ok, false)
      XCTAssertGreaterThan(v.no?.why.count ?? 0, 10, "it says why, in a sentence")
    }
    XCTAssertEqual(t.s.links.count, 0, "and nothing was linked")
    // (the same fiber means another thing between other things: that is the context)
    XCTAssertEqual(t.s.verdict(t.pad, t.prism).yes?.does, .plays)
    XCTAssertEqual(t.s.verdict(t.prism, t.chorus).yes?.does, .through)
    XCTAssertEqual(t.s.verdict(t.chorus, Wiring.out).yes?.does, .everything)
    XCTAssertEqual(t.s.verdict(t.chorus, t.filter).yes?.does, .joins)
  }

  // "Same for an interface to an effect, except then you also need at least one cable going to another module or else
  // that effect isn't gonna do much."
  func testAnInstrumentToAnEffectStillNeedsASound() {
    var t = table()
    let first = t.s.connect(t.pad, t.chorus)
    XCTAssertEqual(first.yes?.does, .through)
    XCTAssertTrue(first.yes?.idle == true && first.yes?.say.contains("still needs a sound") == true)
    XCTAssertFalse(t.s.sounding().contains(t.chorus), "alone it does nothing")
    let second = t.s.connect(t.chorus, t.prism)   // the cable that goes on to another module
    XCTAssertEqual(second.yes?.does, .plays)
    XCTAssertEqual(second.yes?.say, "Lightpad plays Prism, through Chorus")
    XCTAssertEqual(players(t)[0], player("pad-left", ["prism"], ["chorus"]))
    XCTAssertTrue(t.s.sounding().contains(t.chorus))
  }

  // instrument, effect and synth make the same song in whatever order they are linked
  func testAnyOrderOfLinkingMakesTheSameSong() {
    let ways: [(inout Made) -> Void] = [
      { t in t.s.connect(t.pad, t.chorus); t.s.connect(t.chorus, t.prism) },
      { t in t.s.connect(t.pad, t.prism); t.s.connect(t.prism, t.chorus) },
      { t in t.s.connect(t.prism, t.chorus); t.s.connect(t.prism, t.pad) },
      { t in t.s.connect(t.chorus, t.prism); t.s.connect(t.chorus, t.pad) },
      { t in t.s.connect(t.pad, t.prism); t.s.connect(t.chorus, t.pad) }
    ]
    for way in ways {
      var t = table()
      way(&t)
      XCTAssertEqual(players(t)[0], player("pad-left", ["prism"], ["chorus"]))
      XCTAssertEqual(waits(t), [], "and no fiber is left that means nothing")
    }
  }

  // a fiber stays between the two things it was pulled between
  func testAFiberStaysBetweenItsTwoThings() {
    var t = table()
    let one = t.s.connect(t.pad, t.chorus).yes?.fiber, two = t.s.connect(t.chorus, t.prism).yes?.fiber
    XCTAssertEqual(fiber(t, one), Wiring.Fiber(id: one ?? "", kind: .through, a: t.pad, b: t.chorus))
    // (light runs out of the instrument's row into the sound it plays)
    XCTAssertEqual(fiber(t, two), Wiring.Fiber(id: two ?? "", kind: .plays, a: t.chorus, b: t.prism, instrument: t.pad, slot: 1))
    XCTAssertEqual(t.s.flow(t.pad).map { [$0.from, $0.to] }, [[t.pad, t.chorus], [t.chorus, t.prism]])
  }

  // "Once you have one effect connected to an object you can also just drag another effect next to it and it will snap on
  // to the left or right side."
  func testAnEffectSetDownBesideAnotherSnapsOn() {
    var t = table()
    t.s.connect(t.pad, t.prism)
    t.s.connect(t.prism, t.chorus)
    let row = t.s.row(of: t.chorus)?.id ?? ""
    XCTAssertTrue(t.s.insert(t.filter, into: row, at: 1))   // set down at its right
    XCTAssertTrue(t.s.insert(t.eq, into: row, at: 0))       // and one at its left
    XCTAssertEqual(players(t)[0].effects, ["eq", "chorus", "filter"])
  }

  // "The order of the effects chain is left to right, so even if you attach an effect to a synth first, and then pop
  // another effect on to the first effect's left side, that new effect will be first in the chain."
  func testTheChainRunsLeftToRight() {
    var t = table()
    t.s.connect(t.prism, t.chorus)
    t.s.insert(t.filter, into: t.s.row(of: t.chorus)?.id ?? "", at: 0)
    t.s.connect(t.pad, t.prism)
    XCTAssertEqual(players(t)[0].effects, ["filter", "chorus"])
  }

  // "If you try to connect a second effect through a fiber to an object that already has a connection, then that effect
  // will just snap on to the one that's already there."
  func testASecondEffectByFiberSnapsOn() {
    var t = table()
    t.s.connect(t.pad, t.prism)
    t.s.connect(t.prism, t.chorus)
    let second = t.s.connect(t.filter, t.prism)
    XCTAssertTrue(second.ok)
    XCTAssertNil(second.yes?.fiber, "no second fiber: it snaps on")
    // ("on whatever side you think it's best": where its kind usually stands, a filter before a chorus)
    XCTAssertEqual(second.yes?.say, "Filter comes to Chorus, first")
    XCTAssertEqual(players(t)[0].effects, ["filter", "chorus"])
    // (the object can be the instrument as well; told a side, the effect stands there)
    t.s.connect(t.pad, t.eq, hint: .right)
    XCTAssertEqual(players(t)[0].effects, ["filter", "chorus", "eq"])
    XCTAssertEqual(t.s.links.count, 2)
  }

  // "We'll also need some way to connect an effect to the global out, so it exists right before audio out."
  func testAnEffectToOutWorksOnEverything() {
    var t = table()
    XCTAssertEqual(t.s.connect(t.eq, Wiring.out).yes?.does, .everything)
    t.s.connect(Wiring.out, t.filter, hint: .left)
    XCTAssertEqual(song(t).everything, ["filter", "eq"])
    // (an effect that is an instrument's already reaches Out: the fiber whips back, and says how to move it)
    t.s.connect(t.pad, t.prism)
    t.s.connect(t.prism, t.chorus)
    let v = t.s.connect(t.chorus, Wiring.out)
    XCTAssertEqual(v.ok, false)
    XCTAssertEqual(v.no?.mood, .already)
    XCTAssertEqual(players(t)[0].effects, ["chorus"])
  }

  // an instrument has two sounds and no third (the engine's two places)
  func testAnInstrumentHasTwoSoundsAndNoThird() {
    var t = table()
    t.s.connect(t.pad, t.prism)
    XCTAssertEqual(t.s.connect(t.pad, t.knell).yes?.slot, 2)
    XCTAssertEqual(t.s.connect(t.pad, t.tine).ok, false)
    // (nor by way of a row that brings a sound along)
    t.s.connect(t.larynx, t.chorus)
    XCTAssertTrue(t.s.connect(t.pad, t.chorus).no?.why.contains("three sounds") == true)
    XCTAssertEqual(players(t)[0].sounds, ["prism", "knell"])
  }

  // an instrument's two sounds share one row of effects, as they do in the engine
  func testTwoSoundsShareOneRow() {
    var t = table()
    t.s.connect(t.pad, t.prism)
    t.s.connect(t.prism, t.chorus)
    t.s.connect(t.pad, t.knell)
    t.s.connect(t.knell, t.filter)   // linked to the second sound: it is the same row
    XCTAssertEqual(players(t)[0], player("pad-left", ["prism", "knell"], ["filter", "chorus"]))
    // a sound that comes with a row of its own: the two rows become one, the instrument's first
    t.s.connect(t.keys, t.larynx)
    t.s.connect(t.larynx, t.eq)
    t.s.connect(t.tine, t.compressor)
    let v = t.s.connect(t.keys, t.tine)
    XCTAssertEqual(v.yes?.does, .plays)
    XCTAssertEqual(players(t)[1], player("keys", ["larynx", "tine"], ["eq", "compressor"]))
    XCTAssertEqual(waits(t), [])
  }

  // a row holds four effects and no fifth (the engine's chains)
  func testARowHoldsFourEffectsAndNoFifth() {
    var t = table()
    t.s.connect(t.pad, t.prism)
    for f in [t.chorus, t.filter, t.eq, t.compressor] { XCTAssertTrue(t.s.connect(f, t.prism).ok) }
    XCTAssertEqual(t.s.connect(t.roomReverb, t.prism).ok, false)
    XCTAssertEqual(t.s.insert(t.roomReverb, into: t.s.row(of: t.chorus)?.id ?? "", at: 0), false)
    XCTAssertEqual(players(t)[0].effects.count, 4)
  }

  // effects that hang on nothing can be put in a row first, and the whole row linked after
  func testLooseEffectsMakeARowFirst() {
    var t = table()
    XCTAssertEqual(t.s.connect(t.chorus, t.filter, hint: .right).yes?.does, .joins)   // Chorus stands right of Filter
    XCTAssertEqual(t.s.row(of: t.chorus)?.effects, [t.filter, t.chorus])
    XCTAssertEqual(t.s.connect(t.prism, t.filter).yes?.idle, true)
    t.s.connect(t.pad, t.prism)
    XCTAssertEqual(players(t)[0].effects, ["filter", "chorus"])
  }

  // of an effect that hangs and one that does not, the loose one comes, whichever the fiber started from
  func testTheLooseEffectComes() {
    var t = table()
    t.s.connect(t.pad, t.prism)
    t.s.connect(t.prism, t.chorus)
    // pulled from the one that hangs; Chorus stands left of Filter. It is Filter that comes
    XCTAssertNotNil(t.s.row(of: t.filter))
    XCTAssertEqual(t.s.verdict(t.chorus, t.filter, hint: .left).yes?.snap?.from, t.s.row(of: t.filter)?.id)
    t.s.connect(t.chorus, t.filter, hint: .left)
    XCTAssertEqual(players(t)[0].effects, ["chorus", "filter"])
    t.s.connect(t.eq, t.chorus, hint: .left)       // pulled from the loose one, which stands left of Chorus
    XCTAssertEqual(players(t)[0].effects, ["eq", "chorus", "filter"])
    // two that both hang in rows are not moved by a fiber
    t.s.connect(t.keys, t.knell)
    t.s.connect(t.knell, t.compressor)
    XCTAssertEqual(t.s.connect(t.compressor, t.chorus).ok, false)
  }

  // an effect lifted out of a row goes alone; the row stays, and keeps the fiber that held it
  func testAnEffectLiftedOutGoesAlone() {
    var t = table()
    t.s.connect(t.pad, t.prism)
    let held = t.s.connect(t.prism, t.chorus).yes?.fiber
    t.s.connect(t.filter, t.prism)
    t.s.connect(t.keys, t.chorus)                           // Keys steer Chorus
    t.s.takeOut(t.chorus)                                   // the very effect the fiber ends on
    XCTAssertEqual(players(t)[0].effects, ["filter"])
    XCTAssertEqual(fiber(t, held), Wiring.Fiber(id: held ?? "", kind: .through, a: t.prism, b: t.filter))
    XCTAssertFalse(t.s.sounding().contains(t.chorus))
    XCTAssertEqual(t.s.links.filter { $0.kind == .steers }.map { $0.b }, [t.chorus], "what moves its knobs goes with it")
    // the last one of a row: the fiber that held it is gone
    t.s.connect(t.eq, Wiring.out)
    t.s.takeOut(t.eq)
    XCTAssertEqual(song(t).everything, [])
    t.s.takeOut(t.filter)
    XCTAssertEqual(players(t)[0], player("pad-left", ["prism"], []))
  }

  // a fiber can be pulled out, and a thing put away, without losing the rest
  func testAFiberPulledOutAndAThingPutAway() {
    var t = table()
    t.s.connect(t.pad, t.prism)
    let held = t.s.connect(t.prism, t.chorus).yes?.fiber
    t.s.connect(t.filter, t.chorus, hint: .right)
    t.s.cut(held ?? "")
    XCTAssertEqual(players(t)[0].effects, [])
    XCTAssertEqual(t.s.row(of: t.chorus)?.effects, [t.chorus, t.filter], "the row stays together")
    t.s.connect(t.pad, t.filter)
    t.s.remove(t.filter)                                    // the effect the fiber ends on is put away
    XCTAssertEqual(players(t)[0].effects, ["chorus"])
    t.s.remove(t.prism)
    XCTAssertEqual(players(t)[0], player("pad-left", [], ["chorus"]))
  }

  // a second fiber between two that are together already: the instrument steers it
  func testASecondFiberSteers() {
    var t = table()
    t.s.connect(t.pad, t.prism)
    t.s.connect(t.prism, t.chorus)
    XCTAssertEqual(t.s.connect(t.pad, t.prism).yes?.does, .steers)
    XCTAssertEqual(t.s.connect(t.pad, t.prism).no?.mood, .already)
    XCTAssertEqual(t.s.connect(t.pad, t.chorus).yes?.does, .steers)    // an effect of its own row
    XCTAssertEqual(t.s.connect(t.keys, t.chorus).yes?.does, .steers)   // and of another's: it is not taken away
    XCTAssertEqual(players(t)[0], player("pad-left", ["prism"], ["chorus"]))
    XCTAssertEqual(song(t).moves, [
      Wiring.Song.Move(from: .player(0), to: .sound(player: 0, "prism")), Wiring.Song.Move(from: .player(0), to: .effect(player: 0, 0)),
      Wiring.Song.Move(from: .player(1), to: .effect(player: 0, 0))
    ])
  }

  // a fiber that can mean two things says so: plays or steers, goes through or moves
  func testAFiberThatCanMeanTwoThings() {
    var t = table()
    let f = t.s.connect(t.pad, t.prism).yes?.fiber ?? ""
    XCTAssertEqual(t.s.other(f)?.does, .steers)
    let g = t.s.alter(f) ?? ""
    XCTAssertEqual(players(t)[0].sounds, [])
    XCTAssertEqual(fiber(t, g)?.kind, .steers)
    XCTAssertEqual(t.s.other(g)?.does, .plays)
    t.s.alter(g)
    XCTAssertEqual(players(t)[0].sounds, ["prism"])
    // (Chops gives its hits; Prism gives nothing of its own, and still has how loud it plays)
    XCTAssertEqual(t.s.connect(t.chops, t.knell).yes?.say, "Chops moves Knell with what it gives")
    XCTAssertEqual(t.s.connect(t.prism, t.knell).yes?.say, "Prism moves Knell with how loud it plays")
    XCTAssertEqual(t.s.connect(t.prism, t.knell).no?.mood, .already)
    XCTAssertEqual(t.s.connect(t.knell, t.prism).yes?.from, t.knell, "the one the fiber came from moves the other")
    let through = t.s.connect(t.chops, t.filter).yes?.fiber ?? ""
    XCTAssertEqual(t.s.other(through)?.does, .gives)
  }

  // two instruments can play one sound, and each keeps its own effects (the engine has a row for each player)
  func testTwoInstrumentsPlayOneSound() {
    var t = table()
    t.s.connect(t.pad, t.prism)
    t.s.connect(t.prism, t.chorus)
    XCTAssertEqual(t.s.connect(t.keys, t.prism).yes?.say, "LUMI Keys plays Prism too. Chorus stays Lightpad's")
    t.s.connect(t.keys, t.filter)
    XCTAssertEqual(Array(players(t).prefix(2)), [player("pad-left", ["prism"], ["chorus"]), player("keys", ["prism"], ["filter"])])
    XCTAssertTrue(t.s.connect(t.prism, t.eq).no?.why.contains("Two instruments play Prism") == true)
    XCTAssertTrue(t.s.inWords().contains("With Lightpad, Prism goes through Chorus."))
    // the first one lets go of the sound: the row that hangs on the sound waits, it is not handed to one who has a row
    t.s.cut(t.s.links[0].id)
    XCTAssertEqual(Array(players(t).prefix(2)), [player("pad-left", [], []), player("keys", ["prism"], ["filter"])])
    XCTAssertEqual(waits(t).count, 1)
  }

  // everything that sounds reaches Out by itself, through the row for everything
  func testWhatSoundsReachesOut() {
    var t = table()
    t.s.connect(t.eq, Wiring.out)
    XCTAssertEqual(t.s.sounding().count, 0, "nothing sounds yet")
    t.s.connect(t.pad, t.prism)
    XCTAssertEqual(t.s.sounding().sorted(), [t.eq, Wiring.out, t.pad, t.prism].sorted())
  }

  // a song opens on the table and the table gives the same song back
  func testASongOpensAndComesBackTheSame() {
    let s = Wiring.fromSong(WiringTests.song, def)
    XCTAssertEqual(s.toSong(seats: WiringTests.seats), WiringTests.song)
    XCTAssertEqual(s.fibers().filter { $0.kind == .waits }, [])
    let words = s.inWords()
    XCTAssertTrue(words.contains("Lightpad 2 plays Knell, and Tine as its second sound."))
    XCTAssertTrue(words.contains("Prism goes through Chorus, then Echo Machine."))
    XCTAssertTrue(words.contains("Everything goes through EQ, just before Out."))
    XCTAssertTrue(words.contains("Lightpad 2 steers Echo Machine."))
  }

  // an old song in which two players have the same sound, each with a chain, opens as it is
  func testAnOldSongWithOneSoundForTwoPlayers() {
    // (Chops gives its hits, and they move the second player's EQ)
    let old = Wiring.Song(
      players: [player("pad-left", ["chops"], ["chorus"]), player("keys", ["chops", "knell"], ["filter", "eq"]), player("pad-right", [], ["compressor"])],
      everything: [],
      moves: [Wiring.Song.Move(from: .sound(player: 0, "chops"), to: .effect(player: 1, 1))]
    )
    let s = Wiring.fromSong(old, def)
    XCTAssertEqual(s.toSong(seats: WiringTests.seats), old)
    XCTAssertEqual(s.order.filter { s.things[$0]?.type == "chops" }.count, 1, "the sound stands there once")
    XCTAssertTrue(s.inWords().contains("Lightpad 2 goes through Compressor, and still needs a sound."))
  }

  // the players of a song come in the order of their seats, whatever came to the table first
  func testThePlayersComeInTheOrderOfTheirSeats() {
    var s = Wiring()
    let screen = s.add(def("screen")), pad = s.add(def("pad-left")), prism = s.add(def("prism")), knell = s.add(def("knell"))
    s.connect(screen, knell)
    s.connect(pad, prism)
    s.connect(screen, prism)   // the screen plays what the pad plays, as its second sound
    XCTAssertEqual(s.toSong(seats: WiringTests.seats), Wiring.Song(players: [player("pad-left", ["prism"], []), player("screen", ["knell", "prism"], [])], everything: [], moves: []))
    XCTAssertEqual(s.connect(screen, prism).yes?.does, .steers)
    XCTAssertEqual(s.toSong(seats: WiringTests.seats).moves, [Wiring.Song.Move(from: .player(1), to: .sound(player: 0, "prism"))])
  }

  // an effect moved along its own row lands where it was set down
  func testAnEffectMovedAlongItsOwnRow() {
    var t = table()
    t.s.connect(t.pad, t.prism)
    for f in [t.chorus, t.filter, t.eq] { t.s.connect(f, t.prism, hint: .right) }
    let row = t.s.row(of: t.chorus)?.id ?? ""
    // (the place is a gap of the row as it stands, the moved effect still in it: 0 is before the first)
    XCTAssertTrue(t.s.insert(t.chorus, into: row, at: 2))   // from the first place into the gap between the other two
    XCTAssertEqual(players(t)[0].effects, ["filter", "chorus", "eq"])
    XCTAssertTrue(t.s.insert(t.chorus, into: row, at: 3))   // behind the last
    XCTAssertEqual(players(t)[0].effects, ["filter", "eq", "chorus"])
    XCTAssertTrue(t.s.insert(t.chorus, into: row, at: 1))   // and back between the two
    XCTAssertEqual(players(t)[0].effects, ["filter", "chorus", "eq"])
    for at in [1, 2] {                                      // set down in the gap before itself or behind itself: nothing moves
      XCTAssertTrue(t.s.insert(t.chorus, into: row, at: at))
      XCTAssertEqual(players(t)[0].effects, ["filter", "chorus", "eq"])
    }
    XCTAssertEqual(waits(t), [])
  }

  // what the table says stays true at its edges: a name is nobody else's, no fiber says a thing twice, a row names what it hangs on
  func testWhatTheTableSaysStaysTrueAtItsEdges() {
    var t = table()
    let second = t.s.add(def("chorus"))
    XCTAssertEqual(t.s.things[second]?.name, "Chorus 2")
    t.s.remove(t.chorus)
    let again = t.s.add(def("chorus"))
    XCTAssertEqual(t.s.things[again]?.name, "Chorus", "a name that was put away is free again")
    // the fiber that plays is told to steer, where one steers already: one fiber that steers is left
    let plays = t.s.connect(t.pad, t.prism).yes?.fiber ?? "", steers = t.s.connect(t.pad, t.prism).yes?.fiber
    XCTAssertNotNil(steers)
    XCTAssertEqual(t.s.alter(plays), steers)
    XCTAssertEqual(t.s.links.filter { $0.kind == .steers }.count, 1)
    // a row that waits on a sound whose player has a row already says what it hangs on
    t.s.connect(t.keys, t.knell)
    t.s.connect(t.knell, t.filter)
    t.s.connect(t.screen, t.knell)
    t.s.connect(t.screen, t.eq)
    t.s.cut(t.s.links.first { $0.a == t.keys && $0.b == t.knell }?.id ?? "")
    XCTAssertEqual(t.s.verdict(t.filter, Wiring.out).no?.why, "Filter hangs on Knell. Pull that fiber out first.")
  }

  // one instrument can be the wheels of another: it steers what the other plays, and pulled back the other way it turns round
  func testOneInstrumentCanBeTheWheelsOfAnother() {
    var t = table()
    let v = t.s.connect(t.pad, t.keys)
    XCTAssertEqual(v.yes?.does, .steers)
    XCTAssertEqual(v.yes?.say, "Lightpad steers what LUMI Keys plays. LUMI Keys plays nothing yet")
    t.s.connect(t.keys, t.prism)
    XCTAssertEqual(t.s.verdict(t.pad, t.keys).no?.mood, .already)
    XCTAssertEqual(Array(players(t).prefix(2)), [player("pad-left", [], []), player("keys", ["prism"], [])], "it plays nothing of the other's")
    XCTAssertEqual(song(t).moves, [Wiring.Song.Move(from: .player(0), to: .player(1))])
    XCTAssertTrue(t.s.inWords().contains("Lightpad steers what LUMI Keys plays."))
    let back = t.s.connect(t.keys, t.pad)   // pulled back the other way
    XCTAssertEqual(back.yes?.say, "LUMI Keys steers what Lightpad plays. Lightpad plays nothing yet")
    XCTAssertEqual(t.s.links.filter { $0.kind == .steers }.map { [$0.a, $0.b] }, [[t.keys, t.pad]], "it turned round")
    XCTAssertEqual(Wiring.fromSong(song(t), def).toSong(seats: WiringTests.seats), song(t), "and a song keeps it")
  }

  // an effect that comes by a fiber stands where its kind usually stands; told a side, it stands there
  func testAnEffectByFiberStandsWhereItsKindUsuallyStands() {
    var t = table()
    t.s.connect(t.pad, t.prism)
    XCTAssertEqual(t.s.connect(t.roomReverb, t.prism).yes?.say, "Prism goes through Room Reverb")
    XCTAssertEqual(t.s.connect(t.compressor, t.prism).yes?.say, "Compressor comes to Room Reverb, first")
    XCTAssertEqual(t.s.connect(t.chorus, t.pad).yes?.say, "Chorus comes to Lightpad's row, before Room Reverb")
    XCTAssertEqual(players(t)[0].effects, ["compressor", "chorus", "room-reverb"])
    XCTAssertEqual(t.s.connect(t.filter, t.prism, hint: .right).yes?.say, "Filter comes to Compressor, then Chorus, then Room Reverb, last")
    XCTAssertEqual(players(t)[0].effects, ["compressor", "chorus", "room-reverb", "filter"])
    // two effects that hang on nothing, and the row for everything, the same way
    XCTAssertEqual(t.s.connect(t.modelDelay, t.eq).yes?.say, "Echo Machine comes after EQ, where its kind usually stands")
    t.s.connect(t.eq, Wiring.out)
    let second = t.s.add(def("compressor")), third = t.s.add(def("eq"))
    t.s.connect(second, Wiring.out)
    t.s.connect(third, t.modelDelay)   // behind the one of its own kind, before the echo
    XCTAssertEqual(t.s.outRow?.effects.map { t.s.things[$0]?.name ?? "" }, ["Compressor 2", "EQ", "EQ 2", "Echo Machine"])
  }

  // what waited on a table comes onto one that is laid of the song again, and the song stays what it says
  func testWhatWaitedComesOntoATableLaidAgain() throws {
    func id(_ s: Wiring, _ type: String, _ nth: Int = 0) -> String? {
      let all = s.order.filter { s.things[$0]?.type == type }
      return all.indices.contains(nth) ? all[nth] : nil
    }
    func waiting(_ s: Wiring) -> [[String]] { s.fibers().filter { $0.kind == .waits }.map { [$0.a, $0.b] } }
    func name(_ s: Wiring, _ id: String?) -> String? { id.flatMap { s.things[$0]?.name } }
    func row(_ s: Wiring, _ id: String?) -> [String]? { id.flatMap { s.row(of: $0) }?.effects }
    /// (a table that makes sense: read back from what it is written as, it is the same)
    func whole(_ s: Wiring) throws -> Bool { try JSONDecoder().decode(Wiring.self, from: JSONEncoder().encode(s)) == s }
    let seats = WiringTests.seats
    // the song's table, and by hand: Weft with a row of two hanging on it, a Bitcrusher alone, Bellows that nobody plays,
    // and a second Chorus
    var old = Wiring.fromSong(WiringTests.song, def)
    let had = old.order.count
    let weft = old.add(def("weft")), phaser = old.add(def("phaser")), flanger = old.add(def("flanger"))
    let crush = old.add(def("bitcrusher")), bellows = old.add(def("bellows")), chorus2 = old.add(def("chorus"))
    old.connect(weft, phaser)
    XCTAssertTrue(old.insert(flanger, into: try XCTUnwrap(old.row(of: phaser)).id, at: 0))
    XCTAssertEqual(old.toSong(seats: seats), WiringTests.song, "what waits is in no song")
    // laid again of the same song: all of it is there as it stood, after what the song has
    var s = Wiring.fromSong(WiringTests.song, def)
    let here = s.carry(from: old, def)
    XCTAssertEqual(s.toSong(seats: seats), WiringTests.song)
    XCTAssertEqual(s.order.dropFirst(had).map { s.things[$0]?.name }, ["Weft", "Phaser", "Flanger", "Bitcrusher", "Bellows", "Chorus 2"])
    XCTAssertEqual(row(s, here[phaser]), [here[flanger], here[phaser]].compactMap { $0 }, "the row as it stood, left to right")
    XCTAssertEqual(row(s, here[crush]), [here[crush]].compactMap { $0 })
    XCTAssertEqual(waiting(s), [[here[weft], here[phaser]].compactMap { $0 }], "and the fiber between the two it was pulled between")
    XCTAssertTrue(try whole(s))
    // every thing of the old table is here, the same one by its word: the song's Chorus is the song's, the other is another
    XCTAssertEqual(here.count, old.order.count)
    for i in old.order { XCTAssertEqual(here[i].flatMap { s.things[$0]?.type }, old.things[i]?.type) }
    XCTAssertEqual(Set(here.values).count, old.order.count, "each is one thing here")
    XCTAssertEqual(id(old, "chorus").flatMap { here[$0] }, id(s, "chorus"))
    XCTAssertEqual(here[chorus2], id(s, "chorus", 1))
    XCTAssertEqual(here[bellows], id(s, "bellows"))
    // (whichever of the two came to the old table first)
    var early = Wiring()
    let first = early.add(def("chorus")), keys = early.add(def("keys")), prism = early.add(def("prism")), second = early.add(def("chorus"))
    early.connect(keys, prism)
    early.connect(second, keys)
    var one = Wiring.fromSong(early.toSong(seats: seats), def)
    let both = one.carry(from: early, def)
    XCTAssertEqual(name(one, both[second]), "Chorus")
    XCTAssertEqual(name(one, both[first]), "Chorus 2")
    XCTAssertEqual(one.toSong(seats: seats).players.first?.effects, ["chorus"])
    // (there the row hung on the keys, here it hangs on their sound: a fiber that said something of the song is the
    // song's to lay, and does not come a second time)
    XCTAssertEqual(one.links.count, 2)
    XCTAssertTrue(try whole(one))
    // carried once more it is all there already: nothing comes twice
    let size = s.order.count, links = s.links.count
    s.carry(from: old, def)
    XCTAssertEqual(s.order.count, size)
    XCTAssertEqual(s.links.count, links)
    // a song that something else changed: the keys play Weft now and have no row, and nothing goes through a row for everything
    var other = WiringTests.song
    other.players[1] = player("keys", ["weft"], [])
    other.everything = []
    other.moves = []
    var n = Wiring.fromSong(other, def)
    let now = n.carry(from: old, def)
    XCTAssertEqual(n.toSong(seats: seats), other, "nothing that waited makes the song another")
    XCTAssertEqual(n.order.filter { n.things[$0]?.type == "weft" }.count, 1, "Weft is the song's now, and stands there once")
    XCTAssertEqual(now[weft], id(n, "weft"))
    // (the fiber from Weft to its row would make that row the keys': it is left out, and the row waits by itself)
    XCTAssertEqual(row(n, now[phaser]), [now[flanger], now[phaser]].compactMap { $0 })
    XCTAssertEqual(waiting(n), [])
    // what the old song had and the new one has not did not wait: it is gone
    for gone in ["prism", "model-delay", "eq"] { XCTAssertNil(id(n, gone), gone) }
    XCTAssertNil(id(old, "chorus").flatMap { now[$0] })
    XCTAssertEqual(name(n, now[chorus2]), "Chorus", "a name that went with the song is free again")
    XCTAssertEqual(n.order.filter { n.things[$0]?.type == "chorus" }.count, 1)
    XCTAssertTrue(try whole(n))
    // a player with a row of its own plays Weft: the fiber to the row that waits is there, and waits
    var third = WiringTests.song
    third.players[3] = player("screen", ["weft"], ["filter"])
    var m = Wiring.fromSong(third, def)
    let then = m.carry(from: old, def)
    XCTAssertEqual(m.toSong(seats: seats), third)
    XCTAssertEqual(waiting(m), [[then[weft], then[phaser]].compactMap { $0 }])
    XCTAssertTrue(try whole(m))
    // effects of the song that stood in one row there stand where the song has them now: only what came is set in rows
    var split = WiringTests.song
    split.players[1] = player("keys", ["prism"], ["model-delay"])
    split.players[3] = player("screen", ["larynx"], ["chorus"])
    split.moves = []
    var apart = Wiring.fromSong(split, def)
    apart.carry(from: old, def)
    XCTAssertEqual(apart.toSong(seats: seats), split)
    XCTAssertTrue(try whole(apart))
    // a word that is nothing now (its module is gone) comes as the thing it was
    var bare = Wiring.fromSong(WiringTests.song, def)
    let kept = bare.carry(from: old) { $0 == "phaser" ? Wiring.Def(kind: .sound, type: $0, name: "Nothing") : self.def($0) }
    XCTAssertEqual(kept[phaser].flatMap { bare.things[$0]?.kind }, .effect)
    XCTAssertEqual(name(bare, kept[phaser]), "Phaser")
    XCTAssertEqual(row(bare, kept[phaser]), [kept[flanger], kept[phaser]].compactMap { $0 })
    XCTAssertTrue(try whole(bare))
  }

  func testWhatTheSongNeverHadWaitsThoughAHandLinkedItSince() throws {
    func id(_ s: Wiring, _ type: String) -> String? { s.order.first { s.things[$0]?.type == type } }
    func waiting(_ s: Wiring) -> [[String]] { s.fibers().filter { $0.kind == .waits }.map { [$0.a, $0.b] } }
    func row(_ s: Wiring, _ id: String?) -> [String]? { id.flatMap { s.row(of: $0) }?.effects }
    func whole(_ s: Wiring) throws -> Bool { try JSONDecoder().decode(Wiring.self, from: JSONEncoder().encode(s)) == s }
    let seats = WiringTests.seats
    // Weft and a row of two came from the list and waited, Weft with a fiber to the row. Then a hand linked the screen
    // to Weft: it plays Weft too, through that row. No song ever had that
    var old = Wiring.fromSong(WiringTests.song, def)
    let weft = old.add(def("weft")), phaser = old.add(def("phaser")), flanger = old.add(def("flanger"))
    old.connect(weft, phaser)
    XCTAssertTrue(old.insert(flanger, into: try XCTUnwrap(old.row(of: phaser)).id, at: 0))
    XCTAssertNotNil(old.connect(try XCTUnwrap(id(old, "screen")), weft).yes)
    XCTAssertEqual(old.toSong(seats: seats).players[3], player("screen", ["larynx", "weft"], ["flanger", "phaser"]))
    // meanwhile something else changed the song: the right pad plays Knell alone. Laid again with nothing said of them,
    // the three are what the other table said the song has, which this song has not: they are gone
    var other = WiringTests.song
    other.players[2] = player("pad-right", ["knell"], [])
    var gone = Wiring.fromSong(other, def)
    gone.carry(from: old, def)
    XCTAssertEqual(gone.toSong(seats: seats), other)
    for type in ["weft", "phaser", "flanger"] { XCTAssertNil(id(gone, type), type) }
    // said to have waited (the song never had them), they wait again: the row as it stood, and the fiber between Weft
    // and the row, which said something only while the screen played Weft
    let said: Set<String> = [weft, phaser, flanger]
    var n = Wiring.fromSong(other, def)
    let here = n.carry(from: old, waited: said, def)
    XCTAssertEqual(n.toSong(seats: seats), other, "the song is what it says")
    for i in said { XCTAssertNotNil(here[i], (old.things[i]?.name ?? i) + " is not there") }
    XCTAssertEqual(row(n, here[phaser]), [here[flanger], here[phaser]].compactMap { $0 })
    XCTAssertEqual(waiting(n), [[here[weft], here[phaser]].compactMap { $0 }])
    for i in said { XCTAssertFalse(n.sounding().contains(here[i] ?? ""), (old.things[i]?.name ?? i) + " waits") }
    XCTAssertEqual(n.links.count, Wiring.fromSong(other, def).links.count + 1, "the fiber from the screen to Weft is the hand's, and is not there")
    XCTAssertEqual(here.count, old.order.count - 1, "all but Tine, which went with the song")
    XCTAssertNil(id(old, "tine").flatMap { here[$0] })
    XCTAssertTrue(try whole(n))
    // (nor is the hand's fiber there where it would say nothing: the screen has two sounds in this song)
    var full = other
    full.players[3] = player("screen", ["larynx", "chops"], [])
    var f = Wiring.fromSong(full, def)
    let there = f.carry(from: old, waited: said, def)
    XCTAssertEqual(f.toSong(seats: seats), full)
    XCTAssertEqual(waiting(f), [[there[weft], there[phaser]].compactMap { $0 }])
    XCTAssertTrue(try whole(f))
    // one of them that the song has now is the song's, once; the others wait, and no fiber makes them the song's
    var played = other
    played.players[3] = player("screen", ["larynx", "weft"], [])
    var m = Wiring.fromSong(played, def)
    let now = m.carry(from: old, waited: said, def)
    XCTAssertEqual(m.toSong(seats: seats), played)
    XCTAssertEqual(m.order.filter { m.things[$0]?.type == "weft" }.count, 1)
    XCTAssertEqual(now[weft], id(m, "weft"))
    XCTAssertTrue(m.sounding().contains(now[weft] ?? ""))
    XCTAssertEqual(row(m, now[phaser]), [now[flanger], now[phaser]].compactMap { $0 })
    XCTAssertEqual(waiting(m), [])
    XCTAssertTrue(try whole(m))
    // only a sound or an effect can have waited: an instrument that is said to have, and is not the song's, does not come
    var few = other
    few.players.removeLast()
    var k = Wiring.fromSong(few, def)
    k.carry(from: old, waited: [try XCTUnwrap(id(old, "screen")), Wiring.out, "nothing"], def)
    XCTAssertEqual(k.toSong(seats: Array(seats.prefix(3))), few)
    XCTAssertNil(id(k, "screen"))
    XCTAssertEqual(k.order.filter { k.things[$0]?.kind == .out }.count, 1)
    XCTAssertTrue(try whole(k))
  }
}
