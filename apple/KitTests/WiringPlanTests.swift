// ATELIER's tests – the wiring page with nothing of a screen in it (Atelier/WiringPlan.swift): a saved song is there to
// draw, a hand links and pulls out through the page's own calls, the line says what the rules said, and what the hand
// changed goes back into the song. The sounds and effects are made up; only their ids have the shape of a module's.
// SPDX-License-Identifier: MIT – Copyright (c) 2027 Evan (ewlusky).

import Foundation
import XCTest
import GlowKit
@testable import Atelier

final class WiringPlanTests: XCTestCase {
  private typealias Point = Tabletop.Point

  private static let seats: [Wiring.Def?] = [
    Wiring.Def(kind: .instrument, type: "pad-left", name: "Left Pad"), Wiring.Def(kind: .instrument, type: "keys", name: "Keys"),
    nil, Wiring.Def(kind: .instrument, type: "screen", name: "Screen")
  ]
  private let prism = "/module/atelier.syn.prism/Glass", knell = "/module/atelier.syn.knell/Bell"
  private let chorus = "/module/atelier.eff.chorus/Wide", echo = "/module/atelier.eff.model-delay/Tape", comp = "/module/atelier.eff.compressor/Glue"
  private static let families = ["chorus": "motion", "model-delay": "echo", "compressor": "dynamics"]

  /// What a word is: a sound by its last name ("Own 3" for one of the engine's own), an effect with its module's family.
  private func says(_ word: String) -> Wiring.Def {
    let id = Wiring.effect(of: word).sound, module = Wiring.module(of: word) ?? ""
    let name = id.hasPrefix("own/") ? "Own " + id.dropFirst(4) : String(id.split(separator: "/").last ?? "")
    let short = String(module.split(separator: ".").last ?? "")
    return Wiring.Def(kind: module.contains(".eff.") ? .effect : .sound, type: word, name: name, family: WiringPlanTests.families[short])
  }

  /// A song: the pad plays one of the engine's own sounds, the keys Glass through Wide, the screen Glass too; nobody
  /// sits at the third player, which has Bell. And one cable: the pad's press turns a knob of Wide.
  private func song() throws -> SongBody {
    let engine = try XCTUnwrap(GlowEngine()), stage = GlowStage(engine: engine, keep: nil)
    var kept = stage.kept
    kept.packs = ["", prism, knell, prism]
    var chains = EffectChains()
    chains.put(chorus, at: 4)
    let wide = try XCTUnwrap(chains[4]).tag
    var cables = Cables()
    XCTAssertTrue(cables.put(Cables.One(from: .player(0, .press), to: .effect(wide), module: "atelier.eff.chorus", row: "depth", depth: 0.4)))
    return SongBody(stage: kept, dials: Dials(reading: engine), book: ChordBook(), chains: chains, cables: cables)
  }
  private let page = Tabletop.Size(w: 1100, h: 700)
  private func plan(_ body: SongBody) -> WiringPlan { WiringPlan(song: body, seats: WiringPlanTests.seats, says: says, surface: page) }
  private func shape(_ p: WiringPlan, _ name: String) -> WiringPlan.Shape? { p.shapes.first { $0.name == name } }
  private func mid(_ p: WiringPlan, _ name: String) -> Point { shape(p, name)?.frame.mid ?? Point(x: .nan, y: .nan) }
  private func corner(_ p: WiringPlan, _ name: String, _ k: Int) -> Point { shape(p, name)?.frame.corners[k] ?? Point(x: .nan, y: .nan) }

  /// A finger goes from one place of the page to another in a third of a second and up, with a picture's time after each
  /// touch.
  @discardableResult
  private func drag(_ p: inout WiringPlan, from: Point, to: Point, lift: Bool = true) -> [Tabletop.Event] {
    var events: [Tabletop.Event] = [], time = 10.0
    p.down(1, at: from, time: time)
    for k in 1...20 {
      time += 1.0 / 60
      events += p.moved(1, at: from + (to - from) * (Double(k) / 20), time: time)
      events += p.pass(1.0 / 60)
    }
    if lift { events += p.up(1, at: to, time: time) }
    return events
  }
  @discardableResult
  private func tap(_ p: inout WiringPlan, _ at: Point) -> [Tabletop.Event] {
    p.down(1, at: at, time: 20)
    return p.up(1, at: at, time: 20.05)
  }

  func testASavedSongIsThereToDraw() throws {
    let body = try song(), p = plan(body), own = "Own \(body.stage.sounds[0])"
    XCTAssertEqual(p.shapes.map { $0.name }.sorted(), ["Glass", "Keys", "Left Pad", "Out", own, "Screen", "Wide"].sorted(), "nobody sits at the third player: it is not on the table")
    XCTAssertEqual(p.line, WiringPlan.Line(text: WiringPlan.rest))
    XCTAssertFalse(p.changed)
    // each thing has its player's colour: an instrument its own, a sound the first who plays it, an effect its row's
    XCTAssertEqual(shape(p, "Left Pad")?.player, 0)
    XCTAssertEqual(shape(p, own)?.player, 0)
    XCTAssertEqual(shape(p, "Keys")?.player, 1)
    XCTAssertEqual(shape(p, "Glass")?.player, 1)
    XCTAssertEqual(shape(p, "Wide")?.player, 1)
    XCTAssertEqual(shape(p, "Screen")?.player, 3)
    XCTAssertNil(shape(p, "Out")?.player)
    XCTAssertTrue(p.shapes.allSatisfy { $0.lit || $0.name == "Out" }, "all of it is heard")
    XCTAssertTrue(p.shapes.allSatisfy { !$0.held })
    // the instruments along the top as they sit, each sound under who plays it
    XCTAssertTrue(mid(p, "Left Pad").x < mid(p, "Keys").x && mid(p, "Keys").x < mid(p, "Screen").x)
    XCTAssertEqual(Set(["Left Pad", "Keys", "Screen"].map { mid(p, $0).y }).count, 1)
    XCTAssertTrue(mid(p, own).y > mid(p, "Left Pad").y && mid(p, "Glass").y > mid(p, "Keys").y)
    XCTAssertEqual(mid(p, own).x, mid(p, "Left Pad").x, accuracy: 1e-9)
    // on the page: nothing over anything, and all of it where it is seen
    for s in p.shapes {
      XCTAssertTrue(s.frame.x >= 0 && s.frame.y >= 0 && s.frame.maxX <= page.w && s.frame.maxY <= page.h, s.name + " is off the page: \(s.frame)")
      for o in p.shapes where o.id != s.id { XCTAssertFalse(s.frame.meets(o.frame), s.name + " lies over " + o.name) }
    }
    // a fiber for every link, lit and at rest, in its player's colour, its ends on its two things
    XCTAssertEqual(p.strands.count, p.wiring.links.count)
    XCTAssertEqual(p.strands.compactMap { $0.does }.map { $0.rawValue }.sorted(), ["plays", "plays", "plays", "steers", "through"])
    for s in p.strands {
      XCTAssertEqual(s.lit, 1)
      XCTAssertEqual(s.pulse, 0)
      XCTAssertFalse(s.picked)
      XCTAssertNotNil(s.player)
      guard let f = p.wiring.fibers().first(where: { $0.id == s.id }), let a = p.shapes.first(where: { $0.id == f.a }), let b = p.shapes.first(where: { $0.id == f.b }) else { return XCTFail(s.id) }
      XCTAssertTrue(a.frame.grown(by: 1e-6).holds(s.points.first ?? Point(x: .nan, y: .nan)) && b.frame.grown(by: 1e-6).holds(s.points.last ?? Point(x: .nan, y: .nan)))
    }
    XCTAssertEqual(p.gaps, [])
    // and written back as it is, the song is the same
    var again = body, q = p
    XCTAssertEqual(q.write(into: &again), Wiring.Song.Asked())
    XCTAssertEqual(again, body)
  }

  func testAFiberPulledOnThePageLinksAndTheLineSaysSo() throws {
    let body = try song(), own = "Own \(body.stage.sounds[0])"
    var p = plan(body)
    // while it is in the hand the line says what the rules would make of it, in their words
    let say = try XCTUnwrap(p.wiring.verdict(shape(p, "Left Pad")?.id ?? "", shape(p, "Glass")?.id ?? "").yes?.say)
    XCTAssertTrue(say.hasPrefix("Left Pad plays Glass"), say)
    drag(&p, from: corner(p, "Left Pad", 3), to: mid(p, "Glass"), lift: false)
    XCTAssertEqual(p.line, WiringPlan.Line(text: say + ".", mood: .yes))
    XCTAssertEqual(p.strands.last?.would, true)
    XCTAssertNil(p.strands.last?.does)
    XCTAssertEqual(p.strands.last?.player, 0, "it has the colour of where it comes from")
    XCTAssertFalse(p.changed, "nothing is linked while it is only held there")
    let events = p.up(1, at: mid(p, "Glass"), time: 11)
    guard case .linked? = events.first else { return XCTFail("\(events)") }
    XCTAssertEqual(p.line, WiringPlan.Line(text: say + ".", mood: .yes))
    XCTAssertTrue(p.changed)
    // the new fiber fills with light from where it was set down
    let new = try XCTUnwrap(p.strands.first { $0.lit < 1 })
    XCTAssertEqual(new.does, .plays)
    XCTAssertEqual(new.player, 0)
    // (and pulses once as the light arrives)
    var pulses: [Double] = []
    for _ in 0..<120 {
      p.pass(1.0 / 60)
      if let s = p.strands.first(where: { $0.id == new.id }), s.lit == 1 { pulses.append(s.pulse) }
    }
    XCTAssertGreaterThan(pulses.first ?? 0, 0.5)
    XCTAssertEqual(pulses, pulses.sorted(by: >), "it fades and does not come again")
    XCTAssertTrue(p.strands.allSatisfy { $0.lit == 1 && $0.pulse == 0 })
    // and the song is asked for it: who plays what is the stage's to change, the rest of the song is as it was
    var now = body
    XCTAssertEqual(p.write(into: &now), Wiring.Song.Asked(sounds: [0: ["own/\(body.stage.sounds[0])", prism]]))
    XCTAssertEqual(now, body)
    XCTAssertFalse(p.changed)
    XCTAssertEqual(shape(p, own)?.player, 0)
  }

  func testWhatTheRulesRefuseIsSaidAndChangesNothing() throws {
    let body = try song()
    var p = plan(body)
    drag(&p, from: corner(p, "Glass", 1), to: mid(p, "Out"), lift: false)
    XCTAssertEqual(p.line, WiringPlan.Line(text: "Glass already reaches Out.", mood: .no))
    XCTAssertEqual(p.strands.last?.would, false)
    let events = p.up(1, at: mid(p, "Out"), time: 11)
    guard case .refused? = events.first else { return XCTFail("\(events)") }
    XCTAssertEqual(p.line, WiringPlan.Line(text: "Glass already reaches Out.", mood: .no))
    XCTAssertFalse(p.changed)
    XCTAssertEqual(p.strands.last?.would, nil, "on its way back it is over nothing")
    XCTAssertEqual(p.strands.last?.done, false)
    // (over nothing the line says where to go with it, and let go there it is back to what to do)
    drag(&p, from: corner(p, "Keys", 0), to: Point(x: 2000, y: 2000), lift: false)
    XCTAssertEqual(p.line, WiringPlan.Line(text: "Set it on another thing."))
    XCTAssertEqual(p.up(1, at: Point(x: 2000, y: 2000), time: 11), [.letGo(from: shape(p, "Keys")?.id ?? "")])
    XCTAssertEqual(p.line, WiringPlan.Line(text: WiringPlan.rest))
    var now = body
    XCTAssertEqual(p.write(into: &now), Wiring.Song.Asked())
    XCTAssertEqual(now, body)
  }

  func testAFiberTappedTwiceIsPulledOut() throws {
    let body = try song()
    var p = plan(body)
    let steers = try XCTUnwrap(p.strands.first { $0.does == .steers })
    let at = steers.points[steers.points.count / 2]
    // one tap says what it is
    XCTAssertEqual(tap(&p, at), [.tapped(.fiber(steers.id))])
    XCTAssertEqual(p.line, WiringPlan.Line(text: "Left Pad steers Wide. Tap the fiber again to pull it out."))
    XCTAssertEqual(p.strands.first { $0.id == steers.id }?.picked, true)
    XCTAssertFalse(p.changed)
    // a tap elsewhere lets it be
    tap(&p, Point(x: 5, y: page.h - 5))
    XCTAssertEqual(p.picked, nil)
    XCTAssertEqual(p.line, WiringPlan.Line(text: WiringPlan.rest))
    XCTAssertEqual(p.strands.count, 5)
    // and so does anything else the hand does: only the very next touch pulls it out
    tap(&p, at)
    XCTAssertEqual(p.picked, steers.id)
    XCTAssertEqual(p.down(1, at: mid(p, "Screen"), time: 30), .thing(shape(p, "Screen")?.id ?? ""))
    XCTAssertEqual(p.picked, nil, "as soon as the finger is down on something else")
    XCTAssertEqual(p.line, WiringPlan.Line(text: WiringPlan.rest))
    p.up(1, at: mid(p, "Screen"), time: 30.05)
    tap(&p, at)
    XCTAssertEqual(p.picked, steers.id, "one tap after that only says what it is")
    XCTAssertEqual(p.strands.filter { $0.does != nil }.count, 5)
    XCTAssertFalse(p.changed)
    tap(&p, Point(x: 5, y: page.h - 5))
    // two taps pull it out: it whips back into its corner, and the song loses the cable
    tap(&p, at)
    tap(&p, at)
    XCTAssertEqual(p.line, WiringPlan.Line(text: "The fiber is pulled out."))
    XCTAssertTrue(p.changed)
    XCTAssertNil(p.picked)
    XCTAssertEqual(p.strands.filter { $0.does != nil }.count, 4)
    XCTAssertEqual(p.strands.filter { $0.does == nil }.count, 1, "on its way back")
    for _ in 0..<60 { p.pass(1.0 / 60) }
    XCTAssertEqual(p.strands.count, 4)
    var now = body
    XCTAssertEqual(p.write(into: &now), Wiring.Song.Asked())
    XCTAssertEqual(now.cables.all, [])
    XCTAssertEqual(now.chains, body.chains)
    // the fiber by which the screen plays Glass: pulled out, the screen plays nothing, and the stage is asked so
    var q = plan(body)
    let plays = try XCTUnwrap(q.strands.first { $0.does == .plays && $0.player == 3 })
    let mid = plays.points[plays.points.count / 2]
    tap(&q, mid)
    XCTAssertEqual(q.line.text, "Screen plays Glass. Tap the fiber again to pull it out.")
    tap(&q, mid)
    var then = body
    XCTAssertEqual(q.write(into: &then), Wiring.Song.Asked(sounds: [3: []]))
  }

  func testAnEffectFromTheListGoesIntoTheSongWithATagOfItsOwn() throws {
    let body = try song()
    var p = plan(body)
    XCTAssertNil(p.drop(WiringPlanTests.seats[0]!, at: Point(x: 300, y: 500)), "an instrument is not in the list")
    // two of the same effect are dropped: each gets a tag that no effect of the song and none on the table has
    let at = Point(x: 300, y: 560)
    let one = try XCTUnwrap(p.drop(says(echo), at: at)), two = try XCTUnwrap(p.drop(says(echo), at: Point(x: 520, y: 560)))
    let tags = [one, two].compactMap { p.wiring.things[$0].flatMap { Wiring.effect(of: $0.type).tag } }
    XCTAssertEqual(tags.count, 2)
    XCTAssertEqual(Set(tags + body.chains.inChain(1).compactMap { $0?.tag }).count, 3)
    XCTAssertEqual(shape(p, "Tape")?.frame.mid, at, "it stands where it was dropped")
    XCTAssertEqual(p.line.text, "Tape 2 is on the table. Pull a fiber from one of its corners.")
    XCTAssertNil(shape(p, "Tape")?.player, "nobody's yet")
    XCTAssertEqual(shape(p, "Tape")?.lit, false)
    // unlinked, nothing of it is in the song
    var same = body
    XCTAssertEqual(p.write(into: &same), Wiring.Song.Asked())
    XCTAssertEqual(same, body)
    // a fiber from it to the keys' effect: it comes to that row at the side it stands on, and no fiber stays
    XCTAssertLessThan(mid(p, "Tape").x, mid(p, "Wide").x)
    let events = drag(&p, from: corner(p, "Tape", 0), to: mid(p, "Wide"))
    guard case .linked(_, _, let yes, let fiber)? = events.first else { return XCTFail("\(events)") }
    XCTAssertNil(fiber)
    XCTAssertEqual(yes.does, .joins)
    XCTAssertEqual(p.line, WiringPlan.Line(text: "Tape stands left of Wide, so it comes before it.", mood: .yes))
    XCTAssertTrue(p.changed)
    XCTAssertEqual(p.strands.last?.done, true, "the fiber goes back, and says that it was not refused")
    for _ in 0..<90 { p.pass(1.0 / 60) }
    XCTAssertEqual(shape(p, "Tape")?.player, 1)
    XCTAssertEqual(shape(p, "Tape")?.lit, true)
    var now = body
    XCTAssertEqual(p.write(into: &now), Wiring.Song.Asked())
    let row = now.chains.inChain(1).compactMap { $0 }
    XCTAssertEqual(row.map { $0.sound }, [echo, chorus])
    XCTAssertEqual(row.first?.key, p.wiring.things[one]?.type, "with the tag it had on the table")
    XCTAssertEqual(row.last, body.chains.inChain(1)[0], "and the one that was there is the same one, with its knobs")
    XCTAssertEqual(now.cables, body.cables)
    // the song opens again as the table that wrote it
    let again = plan(now)
    XCTAssertEqual(again.shapes.filter { $0.kind == .effect }.map { $0.name }.sorted(), ["Tape", "Wide"], "what waited on the table is in no song")
    XCTAssertEqual(again.wiring.things.values.first { $0.name == "Tape" }?.type, p.wiring.things[one]?.type)
    // set down by hand at the left of the row, the other one is first in the chain
    let tape2 = try XCTUnwrap(shape(p, "Tape 2")), first = try XCTUnwrap(shape(p, "Tape"))
    XCTAssertFalse(p.changed)
    let snapped = drag(&p, from: tape2.frame.mid, to: Point(x: first.frame.x - tape2.frame.w / 2 - 4, y: first.frame.mid.y))
    guard case .snapped? = snapped.last else { return XCTFail("\(snapped)") }
    XCTAssertEqual(p.line, WiringPlan.Line(text: "Tape 2 stands first in its row.", mood: .yes))
    XCTAssertTrue(p.changed)
    var last = now
    XCTAssertEqual(p.write(into: &last), Wiring.Song.Asked())
    XCTAssertEqual(last.chains.inChain(1).compactMap { $0?.sound }, [echo, echo, chorus])
    XCTAssertEqual(last.chains.inChain(1)[0]?.key, p.wiring.things[two]?.type)
    XCTAssertEqual(Array(last.chains.inChain(1)[1...2]), Array(now.chains.inChain(1)[0...1]), "the two that were there are the same ones")
    // and one set down between two stands after the one at its left
    for _ in 0..<90 { p.pass(1.0 / 60) }
    p.drop(says(comp), at: Point(x: 820, y: 600))
    let glue = try XCTUnwrap(shape(p, "Glue")), left = try XCTUnwrap(shape(p, "Tape")), right = try XCTUnwrap(shape(p, "Wide"))
    XCTAssertLessThan(left.frame.mid.x, right.frame.mid.x)
    let between = drag(&p, from: glue.frame.mid, to: Point(x: (left.frame.maxX + right.frame.x) / 2, y: left.frame.mid.y))
    guard case .snapped? = between.last else { return XCTFail("\(between)") }
    XCTAssertEqual(p.line, WiringPlan.Line(text: "Glue stands after Tape in its row.", mood: .yes))
    XCTAssertNotNil(p.write(into: &last))
    XCTAssertEqual(last.chains.inChain(1).compactMap { $0?.sound }, [echo, echo, comp, chorus])
  }

  func testTheLineSaysWhatToDoAgainWhenTheHandIsGone() throws {
    let body = try song()
    var p = plan(body)
    // a tap on a corner pulls no fiber
    XCTAssertEqual(tap(&p, corner(p, "Keys", 2)), [.tapped(.corner(thing: shape(p, "Keys")?.id ?? "", corner: 2))])
    XCTAssertEqual(p.line, WiringPlan.Line(text: WiringPlan.rest))
    for _ in 0..<60 { p.pass(1.0 / 60) }
    XCTAssertEqual(p.strands.count, 5)
    // as soon as a finger is on a corner the line says where to go with it
    p.down(1, at: corner(p, "Keys", 2), time: 5)
    XCTAssertEqual(p.line, WiringPlan.Line(text: "Set it on another thing."))
    p.up(1, at: corner(p, "Keys", 2), time: 5.05)
    XCTAssertEqual(p.line, WiringPlan.Line(text: WiringPlan.rest))
    // a fiber held over a thing it may link to, and the touch is taken away (a call comes in): nothing is linked, and
    // the line does not go on saying that it is
    drag(&p, from: corner(p, "Left Pad", 3), to: mid(p, "Glass"), lift: false)
    XCTAssertEqual(p.line.mood, .yes)
    p.cancel(1)
    XCTAssertEqual(p.line, WiringPlan.Line(text: WiringPlan.rest))
    XCTAssertFalse(p.changed)
    XCTAssertEqual(p.strands.last?.would, nil, "it is in no hand")
    XCTAssertEqual(p.strands.last?.done, false)
    for _ in 0..<60 { p.pass(1.0 / 60) }
    XCTAssertEqual(p.strands.count, 5)
    XCTAssertEqual(p.line, WiringPlan.Line(text: WiringPlan.rest))
    // what was said of a link stays until the hand does something else
    drag(&p, from: corner(p, "Left Pad", 3), to: mid(p, "Glass"))
    let said = p.line
    XCTAssertEqual(said.mood, .yes)
    for _ in 0..<120 { p.pass(1.0 / 60) }
    XCTAssertEqual(p.line, said)
  }

  func testEveryFiberSaysWhatItDoes() throws {
    let body = try song(), own = "Own \(body.stage.sounds[0])"
    var p = plan(body)
    func said(_ a: String, _ b: String, _ file: StaticString = #filePath, _ line: UInt = #line) -> String {
      guard let ia = shape(p, a)?.id, let ib = shape(p, b)?.id, let f = p.wiring.fibers().first(where: { ($0.a == ia && $0.b == ib) || ($0.a == ib && $0.b == ia) }) else {
        XCTFail("no fiber between \(a) and \(b)", file: file, line: line)
        return ""
      }
      return p.words(of: f.id) ?? ""
    }
    XCTAssertNil(p.words(of: "no such fiber"))
    XCTAssertEqual(said("Left Pad", own), "Left Pad plays \(own).")
    XCTAssertEqual(said("Keys", "Wide"), "Keys goes through Wide.", "the row is the player's, whatever it plays")
    XCTAssertEqual(said("Left Pad", "Wide"), "Left Pad steers Wide.")
    // one sound moves another
    drag(&p, from: corner(p, own, 0), to: mid(p, "Glass"))
    XCTAssertEqual(p.line.mood, .yes, p.line.text)
    XCTAssertEqual(said(own, "Glass"), "\(own) moves Glass.")
    // an effect for everything
    p.drop(says(comp), at: Point(x: 700, y: 600))
    drag(&p, from: corner(p, "Glue", 0), to: mid(p, "Out"))
    XCTAssertEqual(p.line.mood, .yes, p.line.text)
    XCTAssertEqual(said("Glue", "Out"), "Glue works on everything.")
    XCTAssertEqual(shape(p, "Glue")?.lit, true)
    XCTAssertNil(shape(p, "Glue")?.player, "everybody's")
    // and two that nobody plays yet
    p.drop(says(knell), at: Point(x: 250, y: 600))
    drag(&p, from: corner(p, "Bell", 1), to: mid(p, "Glass"))
    XCTAssertEqual(p.line.mood, .yes, p.line.text)
    XCTAssertEqual(said("Bell", "Glass"), "Bell moves Glass.")
    let gives = p.wiring.fibers().first { $0.a == shape(p, "Bell")?.id && $0.b == shape(p, "Glass")?.id }
    XCTAssertEqual(p.strands.first { $0.id == gives?.id }?.player, 1, "a fiber from what is nobody's has the colour of where it goes")
    XCTAssertNil(shape(p, "Bell")?.player)
    p.drop(says(echo), at: Point(x: 450, y: 600))
    drag(&p, from: corner(p, "Bell", 0), to: mid(p, "Tape"))
    XCTAssertEqual(p.line.mood, .yes, p.line.text)
    XCTAssertEqual(said("Bell", "Tape"), "Bell and Tape wait: nobody plays them yet.")
    XCTAssertEqual(shape(p, "Bell")?.lit, false)
    XCTAssertEqual(shape(p, "Tape")?.lit, false)
    XCTAssertNil(shape(p, "Tape")?.player)
    // every fiber there is says something, and in one line of the page
    for f in p.wiring.fibers() {
      let words = try XCTUnwrap(p.words(of: f.id))
      XCTAssertTrue(words.hasSuffix(".") && words.count > 8, words)
    }
  }

  func testAnEffectHeldStillComesOutOfItsRow() throws {
    let body = try song()
    var p = plan(body)
    p.drop(says(echo), at: Point(x: 300, y: 560))
    drag(&p, from: corner(p, "Tape", 0), to: mid(p, "Wide"))
    for _ in 0..<90 { p.pass(1.0 / 60) }
    var now = body
    XCTAssertNotNil(p.write(into: &now))
    XCTAssertFalse(p.changed)
    XCTAssertEqual(now.chains.inChain(1).compactMap { $0?.sound }, [echo, chorus])
    // held still for a third of a second, Tape comes out of the row, and the page says what to do with it
    let at = mid(p, "Tape")
    p.down(1, at: at, time: 40)
    XCTAssertEqual(shape(p, "Tape")?.held, true)
    XCTAssertEqual(shape(p, "Wide")?.held, true, "the row is one thing until then")
    XCTAssertEqual(shape(p, "Glass")?.held, false)
    var events: [Tabletop.Event] = []
    for _ in 0..<30 { events += p.pass(1.0 / 60) }
    guard case .lifted? = events.first, events.count == 1 else { return XCTFail("\(events)") }
    XCTAssertEqual(p.line, WiringPlan.Line(text: "Tape is out of its row. Set it down where it should stand."))
    XCTAssertTrue(p.changed)
    XCTAssertEqual(shape(p, "Wide")?.held, false)
    XCTAssertEqual(shape(p, "Tape")?.lit, false, "nothing goes through it now")
    // the row is open where it stood, and carried to the other side of Wide it opens there: the page has the place
    // to draw
    XCTAssertEqual(p.gaps.count, 1)
    XCTAssertEqual(p.gaps.first?.holds(at), true)
    let wide = try XCTUnwrap(shape(p, "Wide")).frame, to = Point(x: wide.maxX + 30, y: wide.mid.y)
    var time = 40.5
    for k in 1...20 {
      time += 1.0 / 60
      p.moved(1, at: at + (to - at) * (Double(k) / 20), time: time)
      p.pass(1.0 / 60)
    }
    XCTAssertEqual(p.gaps.count, 1)
    let gap = try XCTUnwrap(p.gaps.first)
    let stands = try XCTUnwrap(shape(p, "Wide")).frame
    XCTAssertTrue(gap.x >= stands.maxX && gap.x - stands.maxX < 20 && !gap.meets(stands), "at the right of Wide: \(gap) beside \(stands)")
    XCTAssertEqual(gap.mid.y, stands.mid.y, accuracy: 1)
    XCTAssertEqual(gap.w, stands.w, accuracy: 1e-9)
    guard case .snapped? = p.up(1, at: to, time: time).last else { return XCTFail() }
    XCTAssertEqual(p.line, WiringPlan.Line(text: "Tape stands last in its row.", mood: .yes))
    XCTAssertEqual(p.gaps, [])
    var then = now
    XCTAssertNotNil(p.write(into: &then))
    XCTAssertEqual(then.chains.inChain(1).compactMap { $0?.sound }, [chorus, echo])
    XCTAssertEqual(then.chains.inChain(1).compactMap { $0 }, now.chains.inChain(1).compactMap { $0 }.reversed(), "the same two, the other way round")
  }

  func testAnEffectNeverComesWithATagThatWasAnothers() throws {
    var body = try song()
    // (the third player, where nobody sits, has an effect too: it is not on the table, and its tag is taken all the same)
    body.chains.put(comp, at: 8)
    let tags = Set(body.chains.inChain(1).compactMap { $0?.tag } + body.chains.inChain(2).compactMap { $0?.tag })
    XCTAssertEqual(tags.count, 2)
    var p = plan(body)
    func tag(_ id: String?) -> Int? { id.flatMap { p.wiring.things[$0] }.flatMap { Wiring.effect(of: $0.type).tag } }
    let one = tag(p.drop(says(echo), at: Point(x: 300, y: 560)))
    XCTAssertEqual(one.map { tags.contains($0) }, false)
    // put away and dropped again, it is another one: it does not come with the knobs the first was left with
    XCTAssertTrue(p.putAway(shape(p, "Tape")?.id ?? ""))
    let two = tag(p.drop(says(echo), at: Point(x: 300, y: 560)))
    XCTAssertEqual(two.map { tags.contains($0) || $0 == one }, false)
    // and so with one of the song's own: Wide is put away, the song is written, and Wide comes from the list again
    let was = tag(shape(p, "Wide")?.id)
    XCTAssertNotNil(was)
    XCTAssertTrue(p.putAway(shape(p, "Wide")?.id ?? ""))
    XCTAssertTrue(p.putAway(shape(p, "Tape")?.id ?? ""))
    var now = body
    XCTAssertNotNil(p.write(into: &now))
    XCTAssertEqual(now.chains.inChain(1).compactMap { $0 }, [])
    XCTAssertEqual(now.chains.inChain(2), body.chains.inChain(2), "what is not on the table is left alone")
    let three = tag(p.drop(says(chorus), at: Point(x: 300, y: 560)))
    XCTAssertEqual(three.map { tags.contains($0) || $0 == one || $0 == two }, false)
  }

  func testThePageDrawsInItsOwnPointsHoweverTheTableIsSeen() throws {
    let body = try song()
    var p = plan(body)
    XCTAssertEqual(p.zoom, 1)
    let before = p.shapes
    // two fingers on the empty table go apart: everything is half as big again, about the point between them
    let y = page.h - 20
    XCTAssertEqual(p.down(1, at: Point(x: 400, y: y), time: 0), .table)
    XCTAssertEqual(p.down(2, at: Point(x: 600, y: y), time: 0), .table)
    p.moved(1, at: Point(x: 350, y: y), time: 0.1)
    p.moved(2, at: Point(x: 650, y: y), time: 0.1)
    p.up(1, at: Point(x: 350, y: y), time: 0.2)
    p.up(2, at: Point(x: 650, y: y), time: 0.2)
    XCTAssertEqual(p.zoom, 1.5, accuracy: 1e-9)
    XCTAssertEqual(p.line, WiringPlan.Line(text: WiringPlan.rest))
    XCTAssertFalse(p.changed)
    let grip = Point(x: 500, y: y)
    for (was, now) in zip(before, p.shapes) {
      XCTAssertEqual(now.id, was.id)
      XCTAssertEqual(now.frame.w, was.frame.w * 1.5, accuracy: 1e-6)
      XCTAssertEqual(now.frame.h, was.frame.h * 1.5, accuracy: 1e-6)
      XCTAssertEqual(now.frame.mid.x - grip.x, (was.frame.mid.x - grip.x) * 1.5, accuracy: 1e-6)
      XCTAssertEqual(now.frame.mid.y - grip.y, (was.frame.mid.y - grip.y) * 1.5, accuracy: 1e-6)
    }
    // the fibers end on their things as the page has them
    for s in p.strands {
      guard let f = p.wiring.fibers().first(where: { $0.id == s.id }), let a = p.shapes.first(where: { $0.id == f.a }), let b = p.shapes.first(where: { $0.id == f.b }) else { return XCTFail(s.id) }
      XCTAssertTrue(a.frame.grown(by: 1e-6).holds(s.points.first ?? Point(x: .nan, y: .nan)) && b.frame.grown(by: 1e-6).holds(s.points.last ?? Point(x: .nan, y: .nan)), s.id)
      XCTAssertEqual(s.head.far(from: s.points.last ?? Point()), 0, accuracy: 1e-6, "a fiber at rest has its light at its end")
    }
    // a fiber in a hand goes from the corner as it is drawn to the finger
    let from = corner(p, "Left Pad", 3), off = Point(x: 40, y: page.h - 40)
    drag(&p, from: from, to: off, lift: false)
    let held = try XCTUnwrap(p.strands.last)
    XCTAssertNil(held.does)
    XCTAssertLessThan((held.points.first ?? Point()).far(from: from), 1e-6)
    XCTAssertLessThan((held.points.last ?? Point()).far(from: off), 1e-6)
    p.up(1, at: off, time: 11)
    for _ in 0..<60 { p.pass(1.0 / 60) }
    // and a hand that goes by what it sees still finds them: a fiber from where the pad's corner is drawn to where
    // Glass is drawn
    let events = drag(&p, from: corner(p, "Left Pad", 3), to: mid(p, "Glass"))
    guard case .linked? = events.first else { return XCTFail("\(events)") }
    for _ in 0..<6 { p.pass(1.0 / 60) }
    let new = try XCTUnwrap(p.strands.first { $0.lit < 1 })
    XCTAssertGreaterThan(new.lit, 0)
    let pad = try XCTUnwrap(shape(p, "Left Pad")).frame, glass = try XCTUnwrap(shape(p, "Glass")).frame
    XCTAssertTrue(pad.grown(by: 1e-6).holds(new.points.first ?? Point()) && glass.grown(by: 1e-6).holds(new.points.last ?? Point()))
    // (its light's head is on it, between its two ends as the page draws them)
    let least = zip(new.points, new.points.dropFirst()).map { a, b -> Double in
      let d = b - a, l = d.x * d.x + d.y * d.y, u = l > 0 ? max(0, min(1, ((new.head.x - a.x) * d.x + (new.head.y - a.y) * d.y) / l)) : 0
      return new.head.far(from: a + d * u)
    }.min() ?? .infinity
    XCTAssertLessThan(least, 1e-6)
    // where a dropped thing stands is the page's point too
    let id = try XCTUnwrap(p.drop(says(echo), at: Point(x: 420, y: 330)))
    XCTAssertEqual(p.shapes.first { $0.id == id }?.frame.mid, Point(x: 420, y: 330))
    // and carried to the side of a row, the place it would take is the page's as well
    let wide = try XCTUnwrap(shape(p, "Wide")).frame
    drag(&p, from: Point(x: 420, y: 330), to: Point(x: wide.maxX + wide.w / 2, y: wide.mid.y), lift: false)
    XCTAssertEqual(p.gaps.count, 1)
    let gap = try XCTUnwrap(p.gaps.first), stands = try XCTUnwrap(shape(p, "Wide")).frame
    XCTAssertEqual(gap.w, 76 * 1.5, accuracy: 1e-6)
    XCTAssertEqual(gap.h, stands.h, accuracy: 1e-6)
    XCTAssertTrue(gap.x >= stands.maxX && gap.x - stands.maxX < 20 * 1.5, "\(gap) beside \(stands)")
    XCTAssertEqual(gap.mid.y, stands.mid.y, accuracy: 1)
  }

  func testAllOfTheTableIsSeenWhenThePageOpens() throws {
    let body = try song()
    func seen(_ p: WiringPlan, in size: Tabletop.Size, _ what: String, _ line: UInt = #line) {
      let room = Tabletop.Rect(x: 0, y: 0, w: size.w, h: size.h).grown(by: -20 + 1e-6)
      for s in p.shapes {
        XCTAssertTrue(room.holds(s.frame.corners[0]) && room.holds(s.frame.corners[3]), what + ": " + s.name + " is not all on the page: \(s.frame)", line: line)
        for o in p.shapes where o.id != s.id { XCTAssertFalse(s.frame.meets(o.frame), what + ": " + s.name + " lies over " + o.name, line: line) }
      }
      for s in p.strands {
        guard let f = p.wiring.fibers().first(where: { $0.id == s.id }), let a = p.shapes.first(where: { $0.id == f.a }), let b = p.shapes.first(where: { $0.id == f.b }) else { return XCTFail(s.id, line: line) }
        XCTAssertTrue(a.frame.grown(by: 1e-6).holds(s.points.first ?? Point(x: .nan, y: .nan)) && b.frame.grown(by: 1e-6).holds(s.points.last ?? Point(x: .nan, y: .nan)), what, line: line)
      }
    }
    // a page with room for it: the table is as it is, nothing is moved or made small
    let wide = plan(body)
    XCTAssertEqual(wide.layout.camera, Tabletop.Camera())
    seen(wide, in: page, "wide")
    // a narrow page, an upright one and a very small one: the table is made as small as it takes, and no smaller
    for size in [Tabletop.Size(w: 820, h: 600), Tabletop.Size(w: 544, h: 800), Tabletop.Size(w: 380, h: 300)] {
      let p = WiringPlan(song: body, seats: WiringPlanTests.seats, says: says, surface: size)
      XCTAssertLessThanOrEqual(p.zoom, 1)
      seen(p, in: size, "\(size)")
      let all = p.shapes.map { $0.frame }, w = (all.map { $0.maxX }.max() ?? 0) - (all.map { $0.x }.min() ?? 0), h = (all.map { $0.maxY }.max() ?? 0) - (all.map { $0.y }.min() ?? 0)
      XCTAssertTrue(p.zoom == 1 || abs(w - (size.w - 40)) < 1e-6 || abs(h - (size.h - 40)) < 1e-6, "\(size): it is as big as the page takes (\(w) by \(h) at \(p.zoom))")
    }
    XCTAssertLessThan(WiringPlan(song: body, seats: WiringPlanTests.seats, says: says, surface: Tabletop.Size(w: 380, h: 300)).zoom, 0.8)
    // (on a very wide page things are put over all of it: Out stands at its right)
    let broad = WiringPlan(song: body, seats: WiringPlanTests.seats, says: says, surface: Tabletop.Size(w: 1700, h: 700))
    XCTAssertGreaterThan(broad.shapes.first { $0.name == "Out" }?.frame.mid.x ?? 0, 1500)
    XCTAssertEqual(broad.zoom, 1)
    // the table is pushed far away and made big, and a thing is carried off: one call has all of it on the page again
    var p = plan(body)
    drag(&p, from: mid(p, "Glass"), to: mid(p, "Glass") + Point(x: 300, y: 330))
    p.down(1, at: Point(x: 30, y: page.h - 30), time: 0)
    p.moved(1, at: Point(x: 2400, y: -900), time: 0.5)
    p.up(1, at: Point(x: 2400, y: -900), time: 0.6)
    p.down(1, at: Point(x: 400, y: 650), time: 1)
    p.down(2, at: Point(x: 500, y: 650), time: 1)
    p.moved(2, at: Point(x: 700, y: 650), time: 1.2)
    p.up(1, at: Point(x: 400, y: 650), time: 1.3)
    p.up(2, at: Point(x: 700, y: 650), time: 1.3)
    for _ in 0..<120 { p.pass(1.0 / 60) }
    XCTAssertGreaterThan(p.zoom, 1.5)
    XCTAssertFalse(p.shapes.contains { Tabletop.Rect(x: 0, y: 0, w: page.w, h: page.h).meets($0.frame) }, "nothing of it is on the page")
    p.seeAll(in: page)
    seen(p, in: page, "called back")
    XCTAssertLessThanOrEqual(p.zoom, 1)
    XCTAssertFalse(p.changed, "how the table is seen is nothing of the song's")
    // what is all there is left as it is, and a page of no size changes nothing
    let lay = p.layout
    p.seeAll(in: page)
    XCTAssertEqual(p.layout, lay)
    for size in [Tabletop.Size(w: 0, h: 0), Tabletop.Size(w: .nan, h: 500), Tabletop.Size(w: 500, h: .infinity), Tabletop.Size(w: 30, h: 30)] {
      p.seeAll(in: size)
      XCTAssertEqual(p.layout, lay)
    }
    for room in [Double.nan, .infinity, -.infinity, 400] {
      p.seeAll(in: page, room: room)
      XCTAssertEqual(p.layout, lay, "\(room)")
    }
    // made big where there would be room for it bigger still: it comes back as big as it is, and no bigger
    var near = plan(body)
    near.down(1, at: Point(x: 500, y: 650), time: 0)
    near.down(2, at: Point(x: 600, y: 650), time: 0)
    near.moved(2, at: Point(x: 700, y: 650), time: 0.2)
    near.up(1, at: Point(x: 500, y: 650), time: 0.3)
    near.up(2, at: Point(x: 700, y: 650), time: 0.3)
    XCTAssertEqual(near.zoom, 2, accuracy: 1e-9)
    near.seeAll(in: Tabletop.Size(w: 1700, h: 1100))
    XCTAssertEqual(near.zoom, 1, accuracy: 1e-9)
    seen(near, in: Tabletop.Size(w: 1700, h: 1100), "made big")
    // made small so that all of it is on the page: it is left as small as the player made it
    var far = plan(body)
    far.down(1, at: Point(x: 450, y: 650), time: 0)
    far.down(2, at: Point(x: 650, y: 650), time: 0)
    far.moved(2, at: Point(x: 550, y: 650), time: 0.2)
    far.up(1, at: Point(x: 450, y: 650), time: 0.3)
    far.up(2, at: Point(x: 550, y: 650), time: 0.3)
    XCTAssertEqual(far.zoom, 0.5, accuracy: 1e-9)
    seen(far, in: page, "made small")
    let small = far.layout
    far.seeAll(in: page)
    XCTAssertEqual(far.layout, small)
    // a table that is too big for the page even at its smallest is seen from its top left
    var big = plan(body)
    big.drop(says(echo), at: Point(x: 30000, y: 20000))
    big.seeAll(in: page)
    XCTAssertEqual(big.zoom, 0.28, accuracy: 1e-9)
    let frames = big.shapes.map { $0.frame }
    XCTAssertEqual(frames.map { $0.x }.min() ?? 0, 20, accuracy: 1e-6)
    XCTAssertEqual(frames.map { $0.y }.min() ?? 0, 20, accuracy: 1e-6)
  }

  func testAThingPutAway() throws {
    let body = try song()
    var p = plan(body)
    XCTAssertFalse(p.putAway(shape(p, "Keys")?.id ?? ""), "an instrument stays")
    XCTAssertFalse(p.putAway(Wiring.out))
    XCTAssertFalse(p.changed)
    XCTAssertTrue(p.putAway(shape(p, "Wide")?.id ?? ""))
    XCTAssertEqual(p.line.text, "Wide is put away.")
    XCTAssertTrue(p.changed)
    XCTAssertNil(shape(p, "Wide"))
    XCTAssertEqual(p.strands.filter { $0.does != nil }.count, 3, "its two fibers went with it")
    var now = body
    XCTAssertEqual(p.write(into: &now), Wiring.Song.Asked())
    XCTAssertEqual(now.chains.inChain(1).compactMap { $0 }, [])
    XCTAssertEqual(now.cables.all, [], "and the cable into it")
    XCTAssertEqual(now.stage, body.stage)
  }

  func testThePageOpensAsItWasLeft() throws {
    let body = try song()
    var p = plan(body)
    let glass = try XCTUnwrap(shape(p, "Glass"))
    drag(&p, from: glass.frame.mid, to: glass.frame.mid + Point(x: 40, y: 260))
    for _ in 0..<180 { p.pass(1.0 / 60) }
    let lay = p.layout, moved = try XCTUnwrap(shape(p, "Glass")).frame
    XCTAssertGreaterThan(moved.mid.far(from: glass.frame.mid), 200)
    let again = WiringPlan(song: body, seats: WiringPlanTests.seats, says: says, surface: page, layout: lay)
    XCTAssertEqual(again.shapes.map { $0.frame }, p.shapes.map { $0.frame })
    XCTAssertEqual(again.zoom, p.zoom)
  }
}
