// ATELIER's tests – a saved song on the wiring table and back (Atelier/WiringSong.swift): what a song has opens as a table
// that says so, what the table changes is written into the song, and all else stays as it was. The sounds and effects
// are made up; only their ids have the shape of a module's.
// SPDX-License-Identifier: MIT – Copyright (c) 2027 Evan (ewlusky).

import Foundation
import XCTest
import GlowKit
@testable import Atelier

final class WiringSongTests: XCTestCase {
  private static let seats: [Wiring.Def?] = [
    Wiring.Def(kind: .instrument, type: "pad-left", name: "Lightpad"), Wiring.Def(kind: .instrument, type: "keys", name: "LUMI Keys"),
    Wiring.Def(kind: .instrument, type: "pad-right", name: "Lightpad 2"), Wiring.Def(kind: .instrument, type: "screen", name: "Screen")
  ]
  private static let types = seats.map { $0?.type }
  private let prism = "/module/atelier.syn.prism/Glass", knell = "/module/atelier.syn.knell/Bell", chops = "/module/atelier.drum.chops/Break"
  private let chorus = "/module/atelier.eff.chorus/Wide", echo = "/module/atelier.eff.model-delay/Tape", room = "/module/atelier.eff.room-reverb/Small"
  private let comp = "/module/atelier.eff.compressor/Glue", eq = "/module/atelier.eff.eq/Air"
  private static let families = ["chorus": "motion", "model-delay": "echo", "room-reverb": "space", "compressor": "dynamics", "eq": "tone"]

  /// What a word is: a sound by its last name ("Own 3" for one of the engine's own), an effect with its module's family.
  private func says(_ word: String) -> Wiring.Def {
    let id = Wiring.effect(of: word).sound, module = Wiring.module(of: word) ?? ""
    let name = id.hasPrefix("own/") ? "Own " + id.dropFirst(4) : String(id.split(separator: "/").last ?? "")
    let short = String(module.split(separator: ".").last ?? "")
    return Wiring.Def(kind: module.contains(".eff.") ? .effect : .sound, type: word, name: name, gives: short == "chops" ? ["Drum hits", "Kick"] : [], family: WiringSongTests.families[short])
  }

  /// A song: four players, two of them with the same sound, one with a second sound; three rows, one with a gap and an
  /// effect that is passed by; and five cables, of which three are on the table as two fibers.
  private func song() throws -> SongBody {
    let engine = try XCTUnwrap(GlowEngine()), stage = GlowStage(engine: engine, keep: nil)
    var kept = stage.kept
    kept.packs = ["", prism, chops, prism]
    kept.seconds = [nil, GlowStage.Second(sound: -1, pack: knell, level: 0.5, pan: -0.2), nil, nil]
    var chains = EffectChains()
    chains.put(comp, at: 0)
    chains.put(room, at: 2)
    chains.pass(2, true)
    chains.put(chorus, at: 4)
    chains.put(echo, at: 5)
    chains.put(eq, at: 16)
    let tape = try XCTUnwrap(chains[5]).tag
    var cables = Cables()
    for one in [
      Cables.One(from: .player(2, .press), to: .effect(tape), module: "atelier.eff.model-delay", row: "time", depth: 0.4),
      Cables.One(from: .steer(2, .across), to: .effect(tape), module: "atelier.eff.model-delay", row: "feedback", depth: -0.3),
      Cables.One(from: .out(.player(2), module: "atelier.drum.chops", port: "kick"), to: .player(1), module: "atelier.syn.prism", row: "bright", depth: 0.5),
      // (not on the table: a wave, and a cable that waits for a module that is not there now)
      Cables.One(from: .wave(.sine, 4), to: .player(1), module: "atelier.syn.prism", row: "bright", depth: 0.2),
      Cables.One(from: .player(0, .loud), to: .player(0), module: "atelier.syn.other", row: "x", depth: 0.2)
    ] { XCTAssertTrue(cables.put(one)) }
    return SongBody(stage: kept, dials: Dials(reading: engine), book: ChordBook(), chains: chains, cables: cables)
  }
  private func table(_ body: SongBody, seats: [Wiring.Def?] = WiringSongTests.seats) -> Wiring { Wiring(song: body, seats: seats, says: says) }
  private func thing(_ w: Wiring, _ type: String) -> String { w.order.first { w.things[$0]?.type == type } ?? "" }
  private func key(_ body: SongBody, _ place: Int) -> String { body.chains[place]?.key ?? "" }

  func testASavedSongOpensOnTheTable() throws {
    let body = try song(), w = table(body), own = "Own \(body.stage.sounds[0])"
    XCTAssertEqual(w.inWords(), [
      "Lightpad plays " + own + ".",
      "LUMI Keys plays Glass, and Bell as its second sound.",
      "Lightpad 2 plays Break.",
      "Screen plays Glass.",
      own + " goes through Glue, then Small.",
      "With LUMI Keys, Glass and Bell go through Wide, then Tape.",
      "Everything goes through Air, just before Out.",
      "Lightpad 2 steers Tape.",
      "Break moves Glass with what it gives."
    ])
    XCTAssertEqual(w.order.filter { w.things[$0]?.type == prism }.count, 1, "two players with one sound play the same copy: it stands there once")
    XCTAssertEqual(w.fibers().filter { $0.kind == .waits }, [])
    // the song of the table is the song that was read, and each fiber that moves knobs knows its cables
    XCTAssertEqual(w.toSong(seats: WiringSongTests.types.compactMap { $0 }), Wiring.Song(body, seats: WiringSongTests.types))
    let bundles = Wiring.Song.bundles(body, seats: WiringSongTests.types)
    XCTAssertEqual(bundles.map { $0.move }, [Wiring.Song.Move(from: .player(2), to: .effect(player: 1, 1)), Wiring.Song.Move(from: .sound(player: 2, chops), to: .sound(player: 1, prism))])
    XCTAssertEqual(bundles.map { $0.cables }, [[0, 1], [2]])
  }

  func testWrittenBackUnchangedItIsTheSameSong() throws {
    let body = try song()
    var again = body
    XCTAssertEqual(table(body).write(into: &again, seats: WiringSongTests.seats), Wiring.Song.Asked())
    XCTAssertEqual(again, body, "the gap in a row, the effect that is passed by, and the cables the table does not show")
  }

  func testWhatTheTableChangesIsWritten() throws {
    let body = try song()
    var w = table(body)
    // an effect goes from one player's row to another's; a new one comes before everything; a fiber that steers is pulled
    // out; and an instrument gets a second sound
    let small = thing(w, key(body, 2))
    w.takeOut(small)
    XCTAssertEqual(w.connect(small, thing(w, "keys")).yes?.say, "Small comes to LUMI Keys's row, last")
    let new = body.chains.fresh(comp)
    XCTAssertEqual(w.connect(w.add(says(new)), Wiring.out).yes?.does, .everything)
    w.cut(try XCTUnwrap(w.links.first { $0.kind == .steers }).id)
    XCTAssertEqual(w.connect(thing(w, "pad-left"), thing(w, chops)).yes?.slot, 2)

    var now = body
    let asked = try XCTUnwrap(w.write(into: &now, seats: WiringSongTests.seats))
    XCTAssertEqual(asked.sounds, [0: ["own/\(body.stage.sounds[0])", chops]], "who plays what is the stage's to change")
    XCTAssertEqual(now.stage, body.stage)
    XCTAssertEqual(now.chains.inChain(0).map { $0?.key }, [key(body, 0), nil, nil, nil])
    XCTAssertEqual(now.chains.inChain(1).map { $0?.key }, [key(body, 4), key(body, 5), key(body, 2), nil], "moved, it is the same one")
    XCTAssertEqual(now.chains[6]?.off, true, "and still passed by")
    XCTAssertEqual(now.chains.inChain(EffectChains.everything).map { $0?.key }, [new, key(body, 16), nil, nil], "a compressor comes before an EQ")
    XCTAssertEqual(now.cables.all, Array(body.cables.all[2...]), "the two cables of the fiber that was pulled out are gone")
    XCTAssertEqual(now.dials, body.dials)

    // written once more, nothing moves; and the song opens as the table that wrote it
    var twice = now
    XCTAssertEqual(w.write(into: &twice, seats: WiringSongTests.seats), asked)
    XCTAssertEqual(twice, now)
    let opened = table(now).toSong(seats: WiringSongTests.types.compactMap { $0 }), mine = w.toSong(seats: WiringSongTests.types.compactMap { $0 })
    XCTAssertEqual(opened.everything, mine.everything)
    XCTAssertEqual(opened.players.map { $0.effects }, mine.players.map { $0.effects })
    XCTAssertEqual(opened.moves, mine.moves)
  }

  func testAPlayerNobodySitsAtIsLeftAlone() throws {
    let body = try song()
    var seats = WiringSongTests.seats
    seats[1] = nil
    var w = table(body, seats: seats)
    XCTAssertEqual(w.inWords().filter { $0.contains("LUMI") || $0.contains("Wide") || $0.contains("steers") || $0.contains("moves") }, [], "neither it, nor its row, nor the cables into them")
    var now = body
    XCTAssertEqual(w.write(into: &now, seats: seats), Wiring.Song.Asked())
    XCTAssertEqual(now, body)
    // what is changed round it does not reach it
    w.remove(thing(w, chops))
    XCTAssertEqual(w.write(into: &now, seats: seats)?.sounds, [2: []], "a player without a sound: the song keeps what it had")
    XCTAssertEqual(now, body, "the cable from its Break into the Glass of the player who is not here stays")
  }

  func testAnInstrumentPutAwayKeepsItsPlayerInTheSong() throws {
    let body = try song()
    var w = table(body)
    w.remove(thing(w, "keys"))
    var now = body
    XCTAssertEqual(w.write(into: &now, seats: WiringSongTests.seats), Wiring.Song.Asked())
    XCTAssertEqual(now, body, "its sounds, its row and the cables into its row are the song's still")
    // its row waits on the table; linked to another instrument, the effects are that one's, and the same ones
    XCTAssertEqual(w.connect(thing(w, key(body, 5)), thing(w, "pad-right")).yes?.say, "Lightpad 2 goes through Wide, then Tape")
    XCTAssertNotNil(w.write(into: &now, seats: WiringSongTests.seats))
    XCTAssertEqual(now.chains.inChain(1).compactMap { $0 }, [])
    XCTAssertEqual(now.chains.inChain(2).map { $0?.key }, [key(body, 4), key(body, 5), nil, nil])
    XCTAssertEqual(now.cables.all, body.cables.all, "Lightpad 2 still steers Tape: the fiber is there")
  }

  func testAnInstrumentThatSteersAnotherKeepsTheCablesIntoItsSounds() throws {
    var body = try song()
    XCTAssertTrue(body.cables.put(Cables.One(from: .steer(0, .up), to: .player(2), module: "atelier.drum.chops", row: "pitch", depth: 0.6)))
    var w = table(body)
    // the fiber from the Lightpad to Break is pulled out, and one goes to the instrument that plays Break instead
    w.cut(try XCTUnwrap(w.links.first { $0.kind == .steers && $0.a == thing(w, "pad-left") }).id)
    XCTAssertEqual(w.connect(thing(w, "pad-left"), thing(w, "pad-right")).yes?.say, "Lightpad steers what Lightpad 2 plays")
    var now = body
    XCTAssertNotNil(w.write(into: &now, seats: WiringSongTests.seats))
    XCTAssertEqual(now, body, "the cable into Break is part of that fiber now")
    w.cut(try XCTUnwrap(w.links.last).id)
    XCTAssertNotNil(w.write(into: &now, seats: WiringSongTests.seats))
    XCTAssertEqual(now.cables.all, Array(body.cables.all.dropLast()))
  }

  func testATableThatDoesNotFitIsNotWritten() throws {
    let body = try song()
    var now = body, seats = WiringSongTests.seats
    let w = table(body)
    seats[3] = nil
    XCTAssertNil(w.write(into: &now, seats: seats), "the Screen is on the table and nobody sits there")
    XCTAssertEqual(now, body)
  }

  func testChainsStandAsTheTableHasThem() throws {
    var chains = EffectChains()
    chains.put("a", at: 0)
    chains.put("b", at: 1)
    chains.put("c", at: 4)
    chains.pass(1, true)
    let a = try XCTUnwrap(chains[0]), b = try XCTUnwrap(chains[1]), c = try XCTUnwrap(chains[4])
    let was = chains
    // b goes to the other chain, in front; a new one comes with a tag of its own, and one by its sound alone
    let brought = chains.fresh("d")
    XCTAssertEqual(brought, "fx/\(c.tag + 1)/d")
    XCTAssertTrue(chains.stand([0: [a.key, brought], 1: [b.key, c.key, "e"]]))
    XCTAssertEqual(chains.inChain(0).map { $0?.key }, [a.key, brought, nil, nil])
    XCTAssertEqual(chains.inChain(1).map { $0?.key }, [b.key, c.key, "fx/\(c.tag + 2)/e", nil])
    XCTAssertEqual(chains[4]?.off, true)
    XCTAssertEqual(Set(chains.of.values.map { $0.tag }).count, 5)
    // a chain that is not named stays, unless what stood in it is named elsewhere; an empty list empties a chain
    XCTAssertTrue(chains.stand([EffectChains.everything: [a.key], 1: []]))
    XCTAssertEqual(chains.inChain(0).map { $0?.key }, [nil, brought, nil, nil])
    XCTAssertEqual(chains.inChain(1).compactMap { $0 }, [])
    XCTAssertEqual(chains.inChain(EffectChains.everything).first??.tag, a.tag)
    // what cannot be: five in a chain, a chain that is none, one tag twice
    var same = was
    XCTAssertFalse(same.stand([0: ["1", "2", "3", "4", "5"]]))
    XCTAssertFalse(same.stand([9: ["x"]]))
    XCTAssertFalse(same.stand([0: [a.key], 1: [a.key]]))
    XCTAssertFalse(same.stand([0: ["fx/77/x", "fx/77/y"]]))
    XCTAssertEqual(same, was)
    // a tag that is brought and is somebody's who stays gets another
    XCTAssertTrue(same.stand([1: ["fx/\(a.tag)/z"]]))
    XCTAssertEqual(same[4]?.key, "fx/\(c.tag + 1)/z")
  }

  func testASongKeepsItsTableAsTheHandsLeftIt() throws {
    typealias Point = Tabletop.Point
    let body = try song()
    XCTAssertNil(body.wiring)
    let plain = try XCTUnwrap(JSONSerialization.jsonObject(with: JSONEncoder().encode(body)) as? [String: Any])
    XCTAssertNil(plain["wiring"], "a song whose table nobody saw is the song it was")
    // the table with an effect that waits on it, and where each thing lies
    var w = table(body)
    let waits = w.add(says("fx/9/" + echo))
    var lies: [String: Point] = [:]
    for (k, id) in w.order.enumerated() { lies[id] = Point(x: Double(k) * 37.5 + 0.1, y: 100 - Double(k) / 3) }
    var song = body
    song.wiring = Wiring.Kept(table: w, lies: lies)
    let read = try JSONDecoder().decode(SongBody.self, from: JSONEncoder().encode(song))
    XCTAssertEqual(read, song, "it comes back as it went: the table with what waits, and each place to its last digit")
    XCTAssertEqual(read.wiring?.table.things[waits]?.name, "Tape 2")
    XCTAssertEqual(read.wiring?.lies.count, w.order.count)
    // (all else of the song is as it was)
    var without = read
    without.wiring = nil
    XCTAssertEqual(without, body)
    // (a song that is made with its table has it: that is how the desk hands the open song out)
    XCTAssertEqual(SongBody(stage: body.stage, dials: body.dials, book: body.book, turned: body.turned, jams: body.jams, chains: body.chains, cables: body.cables, steers: body.steers, wiring: song.wiring), song)
    // a place that is none, and the place of a thing that is not on the table, are not kept: a song can always be written
    let some = Wiring.Kept(table: w, lies: [waits: Point(x: .nan, y: 3), "nothing9": Point(x: 1, y: 2), Wiring.out: Point(x: 5, y: .infinity), thing(w, prism): Point(x: 1, y: 2)])
    XCTAssertEqual(some.lies, [thing(w, prism): Point(x: 1, y: 2)])
    var odd = body
    odd.wiring = some
    XCTAssertEqual(try JSONDecoder().decode(SongBody.self, from: JSONEncoder().encode(odd)), odd)
    // a song from before there was this opens with none, and so does one in which it makes no sense: the song is the song
    var o = try XCTUnwrap(JSONSerialization.jsonObject(with: JSONEncoder().encode(song)) as? [String: Any])
    let kept = try XCTUnwrap(o["wiring"] as? [String: Any]), t = try XCTUnwrap(kept["table"] as? [String: Any])
    // (a fiber that ends on nothing: a table that the rules themselves do not read)
    var torn = t
    torn["links"] = [["id": "link1", "a": "nothing", "b": Wiring.out, "kind": "joins"]]
    for bad: Any in ["x", 7, [String: Any](), ["table": "x", "lies": [String: Any]()], ["lies": kept["lies"]], ["table": torn, "lies": kept["lies"]]] {
      o["wiring"] = bad
      XCTAssertEqual(try JSONDecoder().decode(SongBody.self, from: JSONSerialization.data(withJSONObject: o)), body, "\(bad)")
    }
    // (places that were written for things the table has not are left out as it is read)
    o["wiring"] = ["table": t, "lies": ["nothing9": ["x": 1, "y": 2], waits: ["x": 3, "y": 4]]]
    XCTAssertEqual(try JSONDecoder().decode(SongBody.self, from: JSONSerialization.data(withJSONObject: o)).wiring, Wiring.Kept(table: w, lies: [waits: Point(x: 3, y: 4)]))
    o.removeValue(forKey: "wiring")
    XCTAssertEqual(try JSONDecoder().decode(SongBody.self, from: JSONSerialization.data(withJSONObject: o)), body)
  }

  func testTheTableOfTheOpenSongIsKeptForTheNextStart() throws {
    let name = "wiring-tests-\(getpid())", store = try XCTUnwrap(UserDefaults(suiteName: name))
    defer { store.removePersistentDomain(forName: name) }
    XCTAssertNil(Wiring.Kept.kept(in: store))
    var table = Wiring()
    let tape = table.add(Wiring.Def(kind: .effect, type: "fx/9/" + echo, name: "Tape"))
    let kept = Wiring.Kept(table: table, lies: [tape: Tabletop.Point(x: 310.5, y: -42.25), Wiring.out: Tabletop.Point(x: 900, y: 350)])
    Wiring.Kept.keep(kept, in: store)
    XCTAssertEqual(Wiring.Kept.kept(in: store), kept)
    // a song with none (a new one, or one from before there was a table): none is kept
    Wiring.Kept.keep(nil, in: store)
    XCTAssertNil(Wiring.Kept.kept(in: store))
    Wiring.Kept.keep(kept, in: store)
    store.set(Data("{\"table\":7,\"lies\":{}}".utf8), forKey: "desk.wiring.v1")
    XCTAssertNil(Wiring.Kept.kept(in: store), "what makes no sense is left")
  }
}
