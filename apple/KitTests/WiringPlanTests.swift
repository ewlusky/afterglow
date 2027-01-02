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
    // (on Glass, which is the last of its points: the light runs back to the pad's corner it came out of)
    let glass = try XCTUnwrap(shape(p, "Glass")).frame
    XCTAssertTrue(new.back)
    XCTAssertTrue(glass.grown(by: 1e-6).holds(new.points.last ?? Point(x: .nan, y: .nan)))
    XCTAssertLessThan(new.head.far(from: new.points.last ?? Point()), 1e-6)
    XCTAssertTrue(p.strands.filter { $0.id != new.id }.allSatisfy { !$0.back && $0.lit == 1 }, "the others lie as they lay")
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
    // one pulled the other way, from a sound to the screen, has its points from the instrument all the same: it was set
    // down at their first, and the light starts there
    drag(&p, from: corner(p, own, 0), to: mid(p, "Screen"), lift: false)
    XCTAssertEqual(p.strands.last?.back, false, "one in a hand has no light")
    guard case .linked? = p.up(1, at: mid(p, "Screen"), time: 12).first else { return XCTFail(p.line.text) }
    let other = try XCTUnwrap(p.strands.first { $0.lit < 1 }), screen = try XCTUnwrap(shape(p, "Screen")).frame
    XCTAssertEqual(other.does, .plays)
    XCTAssertFalse(other.back)
    XCTAssertTrue(screen.grown(by: 1e-6).holds(other.points.first ?? Point(x: .nan, y: .nan)))
    XCTAssertLessThan(other.head.far(from: other.points.first ?? Point()), 1e-6)
    for _ in 0..<6 { p.pass(1.0 / 60) }
    let later = try XCTUnwrap(p.strands.first { $0.id == other.id })
    XCTAssertTrue(later.lit > 0 && later.lit < 1)
    XCTAssertGreaterThan(later.head.far(from: later.points.first ?? Point()), 1, "its head has left that end")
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
  }

  func testAnInstrumentKeepsASoundToPlay() throws {
    // the fiber by which the screen plays Glass is all it has: it stays, for the engine has no player without a sound
    let body = try song()
    var q = plan(body)
    let plays = try XCTUnwrap(q.strands.first { $0.does == .plays && $0.player == 3 })
    func middle(_ id: String) -> Point { q.strands.first { $0.id == id }.map { $0.points[$0.points.count / 2] } ?? Point(x: .nan, y: .nan) }
    tap(&q, middle(plays.id))
    XCTAssertEqual(q.line.text, "Screen plays Glass. Tap the fiber again to pull it out.")
    let before = q.wiring
    tap(&q, middle(plays.id))
    XCTAssertEqual(q.line, WiringPlan.Line(text: "Screen needs a sound to play. Link it another one first.", mood: .no))
    XCTAssertEqual(q.wiring, before)
    XCTAssertFalse(q.changed)
    XCTAssertNil(q.picked, "and one more tap does not pull it out either: it only says what it is")
    XCTAssertEqual(q.strands.filter { $0.does != nil }.count, 5)
    tap(&q, middle(plays.id))
    XCTAssertEqual(q.line.text, "Screen plays Glass. Tap the fiber again to pull it out.")
    // nor can the sound be put away that is all the pad plays; Glass is what two of them play
    let own = "Own \(body.stage.sounds[0])"
    XCTAssertFalse(q.putAway(shape(q, own)?.id ?? ""))
    XCTAssertEqual(q.line, WiringPlan.Line(text: "Left Pad needs a sound to play. Link it another one first.", mood: .no))
    XCTAssertFalse(q.putAway(shape(q, "Glass")?.id ?? ""))
    XCTAssertEqual(q.line, WiringPlan.Line(text: "Keys needs a sound to play. Link it another one first.", mood: .no))
    XCTAssertEqual(q.wiring, before)
    XCTAssertFalse(q.changed)
    var same = body
    XCTAssertEqual(q.write(into: &same), Wiring.Song.Asked())
    XCTAssertEqual(same, body)
    // with a second sound linked, the first one's fiber comes out, and the stage is asked for the one that is left
    q.drop(says(knell), at: Point(x: 820, y: 600))
    guard case .linked? = drag(&q, from: corner(q, "Screen", 2), to: mid(q, "Bell")).first else { return XCTFail(q.line.text) }
    for _ in 0..<90 { q.pass(1.0 / 60) }
    tap(&q, middle(plays.id))
    tap(&q, middle(plays.id))
    XCTAssertEqual(q.line, WiringPlan.Line(text: "The fiber is pulled out."))
    XCTAssertTrue(q.changed)
    var then = body
    XCTAssertEqual(q.write(into: &then), Wiring.Song.Asked(sounds: [3: [knell]]))
    // and now that one is all it has
    let bell = try XCTUnwrap(q.strands.first { $0.does == .plays && $0.player == 3 })
    tap(&q, middle(bell.id))
    tap(&q, middle(bell.id))
    XCTAssertEqual(q.line.mood, .no)
    XCTAssertFalse(q.putAway(shape(q, "Bell")?.id ?? ""))
    XCTAssertEqual(q.line.text, "Screen needs a sound to play. Link it another one first.")
    // Glass is still what the keys play: it stays too
    XCTAssertFalse(q.putAway(shape(q, "Glass")?.id ?? ""))
    XCTAssertEqual(q.line.text, "Keys needs a sound to play. Link it another one first.")
  }

  func testTheTableShowsOnlyWhatTheAppDoes() throws {
    // the rules would let the screen steer the keys' effect, and one sound move another: no cable is made for such a
    // fiber yet, so the page does not take it, and says so while it is still in the hand
    let body = try song(), own = "Own \(body.stage.sounds[0])"
    for (from, k, to) in [("Screen", 2, "Wide"), (own, 0, "Glass"), ("Screen", 3, "Keys")] {
      var p = plan(body)
      let before = p.wiring, does = try XCTUnwrap(p.wiring.verdict(shape(p, from)?.id ?? "", shape(p, to)?.id ?? "").yes?.does, from + " to " + to)
      XCTAssertTrue(does == .steers || does == .gives, "\(from) to \(to): \(does)")
      drag(&p, from: corner(p, from, k), to: mid(p, to), lift: false)
      XCTAssertEqual(p.line, WiringPlan.Line(text: WiringPlan.noSteering, mood: .no), from + " to " + to)
      XCTAssertEqual(p.strands.last?.would, false)
      XCTAssertEqual(p.up(1, at: mid(p, to), time: 11), [], "nothing happened on the table")
      XCTAssertEqual(p.line, WiringPlan.Line(text: WiringPlan.noSteering, mood: .no))
      XCTAssertEqual(p.wiring, before)
      XCTAssertFalse(p.changed)
      // (the fiber goes back into its corner as one that was let go)
      XCTAssertEqual(p.strands.count, 6)
      XCTAssertNil(p.strands.last?.does)
      XCTAssertEqual(p.strands.last?.would, nil)
      XCTAssertEqual(p.strands.last?.done, false)
      for _ in 0..<60 { p.pass(1.0 / 60) }
      XCTAssertEqual(p.strands.count, 5)
      XCTAssertEqual(p.line, WiringPlan.Line(text: WiringPlan.noSteering, mood: .no), "it is said until the hand does something else")
      // the finger has hold of nothing: one that comes down again begins anew
      XCTAssertEqual(p.down(1, at: mid(p, "Out"), time: 20), .thing(shape(p, "Out")?.id ?? ""))
      p.up(1, at: mid(p, "Out"), time: 20.05)
      var same = body
      XCTAssertEqual(p.write(into: &same), Wiring.Song.Asked())
      XCTAssertEqual(same, body)
    }
    XCTAssertLessThan(WiringPlan.noSteering.count, 66, "it is the page's one line")
    // what steers in the song already is a cable: its fiber is there, and is pulled out as any other
    let p = plan(body)
    XCTAssertEqual(p.strands.filter { $0.does == .steers }.count, 1)
  }

  func testAThingCarriedOntoTheListIsPutAway() throws {
    let body = try song()
    var p = plan(body)
    let list = Point(x: -60, y: 400)
    /// A finger takes a thing by its middle and carries it to the list at the page's left.
    func carry(_ name: String, lift: Bool = true) -> [Tabletop.Event] {
      let from = mid(p, name)
      var events: [Tabletop.Event] = [], time = 50.0
      p.down(1, at: from, time: time)
      for k in 1...20 {
        time += 1.0 / 60
        let at = from + (list - from) * (Double(k) / 20)
        events += p.moved(1, at: at, time: time, off: at.x < 0)
        events += p.pass(1.0 / 60)
      }
      if lift { events += p.up(1, at: list, time: time, off: true) }
      return events
    }
    // an effect that waits: over the list the line says what letting go does, back over the page it does not, and let
    // go there it is put away
    p.drop(says(echo), at: Point(x: 300, y: 560))
    XCTAssertNil(p.leaving)
    _ = carry("Tape", lift: false)
    XCTAssertEqual(p.line, WiringPlan.Line(text: "Let go and Tape is put away."))
    XCTAssertEqual(p.leaving?.id, shape(p, "Tape")?.id)
    XCTAssertEqual(p.leaving?.goes, true)
    for _ in 0..<30 { p.pass(1.0 / 60) }
    XCTAssertEqual(p.line, WiringPlan.Line(text: "Let go and Tape is put away."), "for as long as it is held there")
    p.moved(1, at: Point(x: 80, y: 400), time: 51, off: false)
    XCTAssertEqual(p.line, WiringPlan.Line(text: WiringPlan.rest))
    XCTAssertNil(p.leaving)
    p.moved(1, at: list, time: 51.1, off: true)
    XCTAssertEqual(p.line.text, "Let go and Tape is put away.")
    p.up(1, at: list, time: 51.2, off: true)
    XCTAssertNil(shape(p, "Tape"))
    XCTAssertEqual(p.line, WiringPlan.Line(text: "Tape is put away."))
    XCTAssertNil(p.leaving)
    // (the finger is gone from the list: the next one that has its number is over the page)
    p.down(1, at: mid(p, "Keys"), time: 51.5)
    XCTAssertNil(p.leaving)
    XCTAssertEqual(p.line, WiringPlan.Line(text: "Tape is put away."))
    p.up(1, at: mid(p, "Keys"), time: 51.55)
    // let go over the page it only lies where it was let go
    p.drop(says(echo), at: Point(x: 300, y: 560))
    p.down(1, at: mid(p, "Tape"), time: 60)
    p.moved(1, at: list, time: 60.2, off: true)
    p.moved(1, at: Point(x: 200, y: 500), time: 60.4)
    p.up(1, at: Point(x: 200, y: 500), time: 60.5)
    XCTAssertNotNil(shape(p, "Tape"))
    XCTAssertEqual(p.line, WiringPlan.Line(text: WiringPlan.rest))
    // and a touch that is taken away over the list puts nothing away
    p.down(1, at: mid(p, "Tape"), time: 61)
    p.moved(1, at: list, time: 61.2, off: true)
    p.cancel(1)
    XCTAssertNotNil(shape(p, "Tape"))
    XCTAssertEqual(p.line, WiringPlan.Line(text: WiringPlan.rest))
    p.down(1, at: mid(p, "Keys"), time: 61.5)
    XCTAssertNil(p.leaving, "nor is the next finger with the number of the one that was taken away")
    p.cancel(1)
    XCTAssertTrue(p.putAway(shape(p, "Tape")?.id ?? ""))
    // an instrument stays on the table: the line says so, and it is set down at the page's edge
    _ = carry("Keys", lift: false)
    XCTAssertEqual(p.line, WiringPlan.Line(text: "Keys stays on the table.", mood: .no), "it says so before it is let go")
    XCTAssertEqual(p.leaving?.id, shape(p, "Keys")?.id)
    XCTAssertEqual(p.leaving?.goes, false)
    p.up(1, at: list, time: 52, off: true)
    XCTAssertEqual(p.line, WiringPlan.Line(text: "Keys stays on the table.", mood: .no))
    let keys = try XCTUnwrap(shape(p, "Keys")).frame
    XCTAssertEqual(keys.x, 12, accuracy: 1e-6)
    XCTAssertEqual(keys.mid.y, list.y, accuracy: 1e-6)
    XCTAssertFalse(try XCTUnwrap(shape(p, "Keys")).held)
    // so does the sound that is all an instrument plays
    let own = "Own \(body.stage.sounds[0])"
    _ = carry(own, lift: false)
    XCTAssertEqual(p.line, WiringPlan.Line(text: "Left Pad needs a sound to play. Link it another one first.", mood: .no))
    XCTAssertEqual(p.leaving?.goes, false)
    p.up(1, at: list, time: 53, off: true)
    XCTAssertEqual(p.line, WiringPlan.Line(text: "Left Pad needs a sound to play. Link it another one first.", mood: .no))
    XCTAssertEqual(try XCTUnwrap(shape(p, own)).frame.x, 12, accuracy: 1e-6)
    // one that is let go below the page is set down on it
    p.down(1, at: mid(p, "Out"), time: 70)
    p.moved(1, at: Point(x: -40, y: 3000), time: 70.3, off: true)
    p.up(1, at: Point(x: -40, y: 3000), time: 70.4, off: true)
    let out = try XCTUnwrap(shape(p, "Out")).frame
    XCTAssertEqual(out.x, 12, accuracy: 1e-6)
    XCTAssertEqual(out.maxY, page.h - 12, accuracy: 1e-6)
    // and one that is let go above it too
    p.down(1, at: mid(p, "Out"), time: 71)
    p.moved(1, at: Point(x: -40, y: -3000), time: 71.3, off: true)
    p.up(1, at: Point(x: -40, y: -3000), time: 71.4, off: true)
    XCTAssertEqual(try XCTUnwrap(shape(p, "Out")).frame.y, 12, accuracy: 1e-6)
    // an effect among others in a row has to come out of it first: the row is set down at the edge, whole
    p.drop(says(echo), at: Point(x: 300, y: 560))
    drag(&p, from: corner(p, "Tape", 0), to: mid(p, "Wide"))
    for _ in 0..<90 { p.pass(1.0 / 60) }
    let was = p.wiring
    p.down(1, at: mid(p, "Tape"), time: 80)
    p.moved(1, at: list, time: 80.1, off: true)
    XCTAssertEqual(p.line, WiringPlan.Line(text: "Hold Tape still to take it out of its row first.", mood: .no))
    XCTAssertEqual(p.leaving?.goes, false)
    p.up(1, at: list, time: 80.2, off: true)
    XCTAssertEqual(p.line, WiringPlan.Line(text: "Hold Tape still to take it out of its row first.", mood: .no))
    XCTAssertEqual(p.wiring, was)
    XCTAssertEqual(try XCTUnwrap(shape(p, "Tape")).frame.x, 12, accuracy: 1e-6)
    // what is linked goes with its fibers, and the song is written without it
    XCTAssertFalse(p.putAway("no such thing"))
    var now = body
    XCTAssertNotNil(p.write(into: &now))
    XCTAssertEqual(now.chains.inChain(1).compactMap { $0?.sound }, [echo, chorus])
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
    var body = try song()
    let own = "Own \(body.stage.sounds[0])", wide = try XCTUnwrap(body.chains[4]).tag
    XCTAssertTrue(body.cables.put(Cables.One(from: .out(.player(1), module: "atelier.syn.prism", port: "lfo"), to: .effect(wide), module: "atelier.eff.chorus", row: "rate", depth: 0.3)))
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
    // what one module gives moves another's knob (a cable of the song: the page itself makes no such fiber yet)
    XCTAssertEqual(said("Glass", "Wide"), "Glass moves Wide.")
    // an effect for everything
    p.drop(says(comp), at: Point(x: 700, y: 600))
    drag(&p, from: corner(p, "Glue", 0), to: mid(p, "Out"))
    XCTAssertEqual(p.line.mood, .yes, p.line.text)
    XCTAssertEqual(said("Glue", "Out"), "Glue works on everything.")
    XCTAssertEqual(shape(p, "Glue")?.lit, true)
    XCTAssertNil(shape(p, "Glue")?.player, "everybody's")
    // and two that nobody plays yet
    p.drop(says(knell), at: Point(x: 250, y: 600))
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
    p.cancel(1)
    // what is carried off the page and stays is set down at the page's edge as big as it is seen
    p.down(1, at: mid(p, "Screen"), time: 30)
    p.moved(1, at: Point(x: -40, y: 300), time: 30.2, off: true)
    p.up(1, at: Point(x: -40, y: 300), time: 30.3, off: true)
    let screen = try XCTUnwrap(shape(p, "Screen")).frame
    XCTAssertEqual(screen.w, 148 * 1.5, accuracy: 1e-6)
    XCTAssertEqual(screen.x, 12, accuracy: 1e-6)
    XCTAssertEqual(screen.mid.y, 300, accuracy: 1e-6)
    // a thing that is not on the table yet would be drawn as big as those that are (one carried from the list)
    for kind in [Wiring.Kind.instrument, .sound, .effect, .out] {
      let one = try XCTUnwrap(p.shapes.first { $0.kind == kind }).frame
      XCTAssertEqual(p.size(of: kind).w, one.w, accuracy: 1e-6, "\(kind)")
      XCTAssertEqual(p.size(of: kind).h, one.h, accuracy: 1e-6, "\(kind)")
    }
  }

  func testTheFloorGoesWithTheTable() throws {
    // the point the table counts from is where the page says, however the table is seen: what lies on it is as far
    // from that point as it lies on the table, times how big it is seen
    let body = try song(), first = plan(body), places = first.layout.things
    XCTAssertFalse(places.isEmpty)
    for (pan, zoom) in [(Point(x: 0, y: 0), 1.0), (Point(x: 140, y: -60), 0.5), (Point(x: -300, y: 220), 1.75)] {
      var p = WiringPlan(song: body, seats: WiringPlanTests.seats, says: says, surface: page, layout: Tabletop.Layout(things: places, camera: Tabletop.Camera(pan: pan, zoom: zoom)))
      XCTAssertEqual(p.zoom, zoom)
      for s in p.shapes {
        let lies = try XCTUnwrap(places[s.id]), at = s.frame.mid - p.origin
        XCTAssertEqual(at.x, lies.x * zoom, accuracy: 1e-6, s.name)
        XCTAssertEqual(at.y, lies.y * zoom, accuracy: 1e-6, s.name)
      }
      // and two fingers that move the table move it as far
      let was = p.origin, y = page.h - 20
      p.down(1, at: Point(x: 400, y: y), time: 0)
      p.down(2, at: Point(x: 600, y: y), time: 0)
      p.moved(1, at: Point(x: 430, y: y - 50), time: 0.1)
      p.moved(2, at: Point(x: 630, y: y - 50), time: 0.1)
      p.up(1, at: Point(x: 430, y: y - 50), time: 0.2)
      p.up(2, at: Point(x: 630, y: y - 50), time: 0.2)
      XCTAssertEqual(p.origin.x - was.x, 30, accuracy: 1e-6)
      XCTAssertEqual(p.origin.y - was.y, -50, accuracy: 1e-6)
    }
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

  // a name in its shape, for the drawing: whole words only, and as big as there is room for. (The first picture of the
  // page had "Compress" in an effect and "or" under it.)
  func testANameIsSetInWholeWordsAsBigAsThereIsRoomFor() {
    // (made-up letters: each half as wide as the letters are high, and a line a quarter higher than they are)
    var measured: [String] = []
    func set(_ name: String, _ w: Double, _ h: Double, size: Double = 16, least: Double = 8) -> WiringPlan.Name {
      measured = []
      return WiringPlan.name(name, in: Tabletop.Size(w: w, h: h), size: size, least: least) {
        measured.append($0)
        return Tabletop.Size(w: Double($0.count) * size / 2, h: size * 1.25)
      }
    }
    func same(_ got: WiringPlan.Name, _ lines: [String], _ size: Double, _ wide: Double, _ say: String = "", line: UInt = #line) {
      XCTAssertEqual(got.lines, lines, say, line: line)
      XCTAssertEqual(got.size, size, accuracy: 1e-9, say, line: line)
      XCTAssertEqual(got.wide, wide, accuracy: 1e-9, say, line: line)
      XCTAssertEqual(got.high, size * 1.25, accuracy: 1e-9, "each line is as high as letters of that size are: " + say, line: line)
    }
    // there is room: the whole name on one line, as big as it was asked for
    same(set("Keys", 100, 60), ["Keys"], 16, 32)
    same(set("Noise Gate", 80, 60), ["Noise Gate"], 16, 80, "just as wide as the box")
    same(set("Keys", 32, 20), ["Keys"], 16, 32, "and just as high")
    XCTAssertEqual(measured, ["Keys"])
    _ = set("Noise Gate", 80, 60)
    XCTAssertEqual(measured, ["Noise Gate"], "(nothing else is measured then: the page draws many names in every picture)")
    // too long for one line, and every word has room: a word on each line
    same(set("Room Reverb", 60, 60), ["Room", "Reverb"], 16, 48)
    XCTAssertEqual(measured, ["Room Reverb", "Room", "Reverb"])
    same(set("Big Room Reverb", 60, 60), ["Big", "Room", "Reverb"], 16, 48)
    // one long word: smaller, and never in two pieces
    same(set("Compressor", 60, 60), ["Compressor"], 12, 60)
    XCTAssertEqual(measured, ["Compressor"])
    same(set("Keys", 100, 15), ["Keys"], 12, 24, "a box too low for a line makes it smaller too")
    // on one line or a word on each, whichever is bigger; on one line when they are the same
    same(set("Room Reverb", 60, 32), ["Room", "Reverb"], 12.8, 38.4, "two lines, as high as the box")
    same(set("Room Reverb", 60, 20), ["Room Reverb"], 16 * 60 / 88, 60, "a box too low for two lines")
    same(set("ab cd", 30, 30), ["ab cd"], 12, 30)
    // words that are too long on their own lines as well: as small as the longest takes
    same(set("Echo Machine", 40, 60), ["Echo", "Machine"], 16 * 40 / 56, 40)
    same(set("Example Echo", 40, 60), ["Example", "Echo"], 16 * 40 / 56, 40, "whichever of them is the longest")
    // a name that could not be read is not drawn: the table can be seen very small
    same(set("Compressor", 40, 60), ["Compressor"], 8, 40, "the smallest letters there are")
    XCTAssertEqual(set("Compressor", 39, 60), WiringPlan.Name())
    XCTAssertEqual(set("Keys", 100, 9), WiringPlan.Name())
    XCTAssertEqual(set("Room Reverb", 20, 60), WiringPlan.Name())
    same(set("Compressor", 39, 60, least: 7), ["Compressor"], 7.8, 39, "(what is the smallest is the page's to say)")
    // no name, and a box that is none
    XCTAssertEqual(set("", 100, 60), WiringPlan.Name())
    XCTAssertEqual(set("   ", 100, 60), WiringPlan.Name())
    for (w, h) in [(0.0, 60.0), (100, 0), (-5, 60), (100, -5), (.nan, 60), (100, .nan), (.infinity, 60), (100, .infinity)] {
      XCTAssertEqual(set("Keys", w, h), WiringPlan.Name(), "\(w) by \(h)")
    }
    XCTAssertEqual(set("Keys", 100, 60, size: 0), WiringPlan.Name())
    XCTAssertEqual(set("Keys", 100, 60, size: .nan), WiringPlan.Name())
    // (blanks that are too many do not count)
    same(set(" Left  Pad ", 100, 60), ["Left Pad"], 16, 64)
  }

  // an upright iPad: the page beside the list is too narrow for four players side by side. They stand in one line all
  // the same, as they sit, each sound under who plays it, and the page shows all of it, smaller.
  func testAnUprightPageHasThePlayersInOneLineToo() throws {
    let four: [Wiring.Def?] = [
      Wiring.Def(kind: .instrument, type: "pad-left", name: "Left Pad"), Wiring.Def(kind: .instrument, type: "keys", name: "Keys"),
      Wiring.Def(kind: .instrument, type: "pad-right", name: "Right Pad"), Wiring.Def(kind: .instrument, type: "screen", name: "Screen")
    ]
    let body = try song(), upright = Tabletop.Size(w: 568, h: 914), own = "Own \(body.stage.sounds[0])"
    let p = WiringPlan(song: body, seats: four, says: says, surface: upright)
    XCTAssertEqual(p.shapes.map { $0.name }.sorted(), ["Bell", "Glass", "Keys", "Left Pad", "Out", own, "Right Pad", "Screen", "Wide"].sorted())
    let players = ["Left Pad", "Keys", "Right Pad", "Screen"].compactMap { shape(p, $0)?.frame }
    XCTAssertEqual(players.count, 4)
    for (k, f) in players.enumerated() {
      XCTAssertEqual(f.y, players[0].y, accuracy: 1e-6, "in one line")
      if k > 0 { XCTAssertGreaterThan(f.x, players[k - 1].maxX, "side by side as they sit") }
    }
    for (player, sound) in [("Left Pad", own), ("Keys", "Glass"), ("Right Pad", "Bell")] {
      XCTAssertEqual(mid(p, sound).x, mid(p, player).x, accuracy: 1e-6, sound + " is under " + player)
      XCTAssertGreaterThan(mid(p, sound).y, mid(p, player).y)
      XCTAssertEqual(mid(p, sound).y, mid(p, own).y, accuracy: 1e-6, "the sounds in a line of their own")
    }
    XCTAssertEqual(mid(p, "Wide").x, mid(p, "Keys").x, accuracy: 1e-6, "and an effect under the sound it works on")
    // all of it is on the page, nothing over anything, and it is as big as the page takes
    XCTAssertLessThan(p.zoom, 1)
    let room = Tabletop.Rect(x: 0, y: 0, w: upright.w, h: upright.h).grown(by: -20 + 1e-6)
    for s in p.shapes {
      XCTAssertTrue(room.holds(s.frame.corners[0]) && room.holds(s.frame.corners[3]), s.name + " is not all on the page: \(s.frame)")
      for o in p.shapes where o.id != s.id { XCTAssertFalse(s.frame.meets(o.frame), s.name + " lies over " + o.name) }
    }
    let all = p.shapes.map { $0.frame }
    XCTAssertEqual((all.map { $0.maxX }.max() ?? 0) - (all.map { $0.x }.min() ?? 0), upright.w - 40, accuracy: 1e-6)
  }

  func testAThingPutAway() throws {
    let body = try song()
    var p = plan(body)
    // (a fiber that was tapped is let be by it, as by anything else the hand does: whether the thing stays or goes)
    let steers = try XCTUnwrap(p.strands.first { $0.does == .steers }), at = steers.points[steers.points.count / 2]
    tap(&p, at)
    XCTAssertEqual(p.picked, steers.id)
    XCTAssertFalse(p.putAway(shape(p, "Keys")?.id ?? ""), "an instrument stays")
    XCTAssertNil(p.picked)
    XCTAssertFalse(p.putAway(Wiring.out))
    XCTAssertFalse(p.changed)
    let waits = try XCTUnwrap(p.drop(says(echo), at: Point(x: 300, y: 600)))
    tap(&p, at)
    XCTAssertEqual(p.picked, steers.id)
    XCTAssertTrue(p.putAway(waits))
    XCTAssertNil(p.picked)
    XCTAssertTrue(p.changed)
    var same = body
    XCTAssertEqual(p.write(into: &same), Wiring.Song.Asked())
    XCTAssertEqual(same, body, "what only waited was in no song")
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
  func testASoundIsOnTheTableOnce() throws {
    let body = try song()
    var p = plan(body)
    let count = p.shapes.count, glass = try XCTUnwrap(shape(p, "Glass"))
    let steers = try XCTUnwrap(p.strands.first { $0.does == .steers })
    tap(&p, steers.points[steers.points.count / 2])
    XCTAssertEqual(p.picked, steers.id)
    // Glass is there, played by the keys and by the screen: from the list again, it is the one that is there
    XCTAssertEqual(p.drop(says(prism), at: Point(x: 300, y: 560)), glass.id)
    XCTAssertEqual(p.shapes.count, count)
    XCTAssertEqual(shape(p, "Glass")?.frame, glass.frame, "where it was")
    XCTAssertEqual(p.line, WiringPlan.Line(text: "Glass is on the table already."))
    XCTAssertNil(p.picked, "the fiber that was tapped is let be, as by anything else the hand does")
    XCTAssertFalse(p.changed)
    // one that only waits on the table is one thing too
    let bell = try XCTUnwrap(p.drop(says(knell), at: Point(x: 300, y: 560)))
    XCTAssertEqual(p.drop(says(knell), at: Point(x: 500, y: 560)), bell)
    XCTAssertEqual(p.line.text, "Bell is on the table already.")
    XCTAssertEqual(p.shapes.count, count + 1)
    // an effect is another one each time
    let one = try XCTUnwrap(p.drop(says(echo), at: Point(x: 300, y: 650))), two = try XCTUnwrap(p.drop(says(echo), at: Point(x: 500, y: 650)))
    XCTAssertNotEqual(one, two)
    XCTAssertEqual(p.shapes.count, count + 3)
  }

  func testThePageHasAnotherSize() throws {
    let body = try song()
    var p = plan(body)
    let before = p
    func onPage(_ p: WiringPlan, _ size: Tabletop.Size, _ line: UInt = #line) {
      let room = Tabletop.Rect(x: 0, y: 0, w: size.w, h: size.h).grown(by: -20 + 1e-6)
      for s in p.shapes { XCTAssertTrue(room.holds(s.frame.corners[0]) && room.holds(s.frame.corners[3]), s.name + " is not all on the page: \(s.frame)", line: line) }
    }
    /// Two fingers on the empty table: apart or together by so much, and both along by so much.
    func hands(_ p: inout WiringPlan, apart: Double = 0, along: Point = Point()) {
      let y = page.h - 20
      p.down(1, at: Point(x: 400, y: y), time: 0)
      p.down(2, at: Point(x: 600, y: y), time: 0)
      p.moved(1, at: Point(x: 400 - apart, y: y) + along, time: 0.1)
      p.moved(2, at: Point(x: 600 + apart, y: y) + along, time: 0.1)
      p.up(1, at: Point(x: 400 - apart, y: y) + along, time: 0.2)
      p.up(2, at: Point(x: 600 + apart, y: y) + along, time: 0.2)
    }
    // the size it has, and what is no size, change nothing
    p.fit(page)
    XCTAssertEqual(p, before)
    for none in [Tabletop.Size(w: .nan, h: 700), Tabletop.Size(w: 1100, h: .infinity), Tabletop.Size(w: 0, h: 700), Tabletop.Size(w: 1100, h: -5)] {
      p.fit(none)
      XCTAssertEqual(p, before, "\(none)")
    }
    // the iPad is turned: all of the table was seen, and on the narrower page it is again, smaller as it must be
    let upright = Tabletop.Size(w: 520, h: 900)
    p.fit(upright)
    XCTAssertLessThan(p.zoom, 1)
    onPage(p, upright)
    XCTAssertFalse(p.changed, "the song is not another for it")
    XCTAssertEqual(p.line, before.line)
    // (and that is the page now: what is carried off it below is set down at its lower edge)
    var edge = p
    edge.down(1, at: mid(edge, "Out"), time: 70)
    edge.moved(1, at: Point(x: -40, y: 3000), time: 70.3, off: true)
    edge.up(1, at: Point(x: -40, y: 3000), time: 70.4, off: true)
    XCTAssertEqual(try XCTUnwrap(shape(edge, "Out")).frame.maxY, upright.h - 12, accuracy: 1e-6)
    // turned back, it is as big as it is again, and all there
    p.fit(page)
    XCTAssertEqual(p.zoom, 1, accuracy: 1e-9)
    onPage(p, page)
    XCTAssertEqual(p.shapes.map { $0.frame.w }, before.shapes.map { $0.frame.w })
    // a page that is only lower, or only narrower, is another page too
    var low = before, narrow = before
    low.fit(Tabletop.Size(w: page.w, h: 300))
    onPage(low, Tabletop.Size(w: page.w, h: 300))
    narrow.fit(Tabletop.Size(w: 400, h: page.h))
    onPage(narrow, Tabletop.Size(w: 400, h: page.h))
    // all of it seen smaller than it had to be, by the hand: the same size again leaves that alone
    var small = before
    hands(&small, apart: -50)
    XCTAssertEqual(small.zoom, 0.5, accuracy: 1e-9)
    let chosen = small
    small.fit(page)
    XCTAssertEqual(small, chosen)
    // seen nearer, or moved so that something is off the page at one side: a hand chose what is seen, and on a page
    // of another size what lay in its middle lies there again, as big as it was
    let bigger = Tabletop.Size(w: 1300, h: 760), by = Point(x: 100, y: 30)
    for (n, along) in [Point(), Point(x: -300), Point(x: 500), Point(y: -200), Point(y: 400)].enumerated() {
      var near = before
      hands(&near, apart: n == 0 ? 50 : 0, along: along)
      XCTAssertEqual(near.zoom, n == 0 ? 1.5 : 1, accuracy: 1e-9)
      let seen = near.shapes
      XCTAssertNotEqual(seen.map { $0.frame }, before.shapes.map { $0.frame }, "\(n)")
      near.fit(bigger)
      XCTAssertEqual(near.zoom, n == 0 ? 1.5 : 1, accuracy: 1e-9, "\(n)")
      for (was, now) in zip(seen, near.shapes) { XCTAssertLessThan((was.frame.mid + by).far(from: now.frame.mid), 1e-6, "\(n): " + now.name) }
      // (and back)
      near.fit(page)
      for (was, now) in zip(seen, near.shapes) { XCTAssertLessThan(was.frame.mid.far(from: now.frame.mid), 1e-6, "\(n): " + now.name) }
    }
  }

  func testThereIsRoomForAThingThatIsOnlyTapped() throws {
    let body = try song()
    /// A table that is seen far from where its things lie, so that the page is empty.
    func far(zoom: Double = 1) -> WiringPlan {
      WiringPlan(song: body, seats: WiringPlanTests.seats, says: says, surface: page, layout: Tabletop.Layout(things: [:], camera: Tabletop.Camera(pan: Point(x: -9000, y: -9000), zoom: zoom)))
    }
    var p = far()
    let mid = Point(x: page.w / 2, y: page.h / 2)
    XCTAssertTrue(p.shapes.allSatisfy { $0.frame.x > 3000 && $0.frame.y > 3000 })
    // the middle of the page when nothing is there
    XCTAssertEqual(p.free(for: .effect, in: page), mid)
    XCTAssertEqual(p.free(for: .sound, in: page), mid)
    // beside what is there: above it first, with a little room between the two, by the size of what comes
    p.drop(says(echo), at: mid)
    XCTAssertEqual(p.free(for: .effect, in: page), Point(x: mid.x, y: mid.y - 92))
    XCTAssertEqual(p.free(for: .sound, in: page), Point(x: mid.x, y: mid.y - 120))
    // a place that is only a little too near something is not free: then at the left, at the right, and below
    p.drop(says(comp), at: Point(x: mid.x, y: mid.y - 92 - 80))
    XCTAssertEqual(p.free(for: .effect, in: page), Point(x: mid.x - 92, y: mid.y))
    p.drop(says(comp), at: Point(x: mid.x - 92, y: mid.y))
    XCTAssertEqual(p.free(for: .effect, in: page), Point(x: mid.x + 92, y: mid.y))
    p.drop(says(comp), at: Point(x: mid.x + 92, y: mid.y))
    XCTAssertEqual(p.free(for: .effect, in: page), Point(x: mid.x, y: mid.y + 92))
    // seen smaller, things are smaller, and so are the steps
    var small = far(zoom: 0.5)
    small.drop(says(echo), at: mid)
    XCTAssertEqual(small.free(for: .effect, in: page), Point(x: mid.x, y: mid.y - 54))
    // no further than the page goes: on a narrow one above and below only
    var q = far()
    let narrow = Tabletop.Size(w: 100, h: 700)
    q.drop(says(echo), at: Point(x: 50, y: 350))
    XCTAssertEqual(q.free(for: .effect, in: narrow), Point(x: 50, y: 258))
    q.drop(says(echo), at: Point(x: 50, y: 258))
    XCTAssertEqual(q.free(for: .effect, in: narrow), Point(x: 50, y: 442))
    q.drop(says(echo), at: Point(x: 50, y: 442))
    XCTAssertEqual(q.free(for: .effect, in: narrow), Point(x: 50, y: 166))
    // and on a low one at the left and the right only
    var r = far()
    let low = Tabletop.Size(w: 1100, h: 100)
    r.drop(says(echo), at: Point(x: 550, y: 50))
    XCTAssertEqual(r.free(for: .effect, in: low), Point(x: 458, y: 50))
    r.drop(says(echo), at: Point(x: 458, y: 50))
    XCTAssertEqual(r.free(for: .effect, in: low), Point(x: 642, y: 50))
    r.drop(says(echo), at: Point(x: 642, y: 50))
    XCTAssertEqual(r.free(for: .effect, in: low), Point(x: 366, y: 50))
    // where there is no room at all it is the middle: a page that is full, and one that is too small for the thing
    var full = far()
    let little = Tabletop.Size(w: 80, h: 80)
    XCTAssertEqual(full.free(for: .effect, in: little), Point(x: 40, y: 40))
    full.drop(says(echo), at: Point(x: 40, y: 40))
    XCTAssertEqual(full.free(for: .effect, in: little), Point(x: 40, y: 40))
    XCTAssertEqual(full.free(for: .effect, in: Tabletop.Size(w: 50, h: 50)), Point(x: 25, y: 25))
    XCTAssertFalse(full.free(for: .effect, in: Tabletop.Size(w: .nan, h: 50)).real, "a page of no size has no place")
    // on the table as a song opens it: what is put there lies on the page and on nothing, each no nearer the middle
    var t = plan(body), last = 0.0
    for n in 0..<8 {
      let at = t.free(for: .effect, in: page), id = try XCTUnwrap(t.drop(says(echo), at: at))
      let mine = try XCTUnwrap(t.shapes.first { $0.id == id }).frame
      XCTAssertEqual(mine.mid, at, "\(n)")
      XCTAssertTrue(mine.x >= 0 && mine.y >= 0 && mine.maxX <= page.w && mine.maxY <= page.h, "\(n): \(mine)")
      for o in t.shapes where o.id != id { XCTAssertFalse(o.frame.meets(mine), "\(n): on " + o.name) }
      XCTAssertGreaterThanOrEqual(at.far(from: mid), last - 1e-9, "\(n)")
      last = at.far(from: mid)
    }
  }

  // MARK: the song and the stage

  /// The stage does what it was asked, as the app's model does: a song's own picture of who plays what.
  private func stand(_ steps: [Wiring.Song.Asked.Step], in body: inout SongBody) {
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
  }
  /// What each player has in a song, as words.
  private func sounds(_ body: SongBody) -> [[String]] { Wiring.Song(body, seats: WiringPlanTests.seats.map { $0?.type }).players.map { $0.sounds } }

  func testTheStageIsAskedStepByStepForWhoPlaysWhat() throws {
    typealias Step = Wiring.Song.Asked.Step
    let a = "own/3", b = prism, c = knell, d = "own/9"
    /// The steps from what a player has to what it should have, and whether the song has it after them.
    func steps(_ has: [String], _ want: [String], _ line: UInt = #line) throws -> [Step] {
      var body = try song()
      body.stage.seconds = nil
      stand([.first(1, has[0], fromSecond: false)] + (has.count > 1 ? [.second(1, has[1])] : []), in: &body)
      let before = body, steps = Wiring.Song.Asked(sounds: [1: want]).steps(from: body)
      stand(steps, in: &body)
      if (1...2).contains(want.count) { XCTAssertEqual(sounds(body)[1], want, "\(has) to \(want): \(steps)", line: line) }
      XCTAssertEqual(sounds(body)[0], sounds(before)[0], "the others are left alone", line: line)
      XCTAssertEqual(sounds(body)[2], sounds(before)[2], line: line)
      return steps
    }
    // a second sound comes, goes, or is another
    XCTAssertEqual(try steps([a], [a, b]), [.second(1, b)])
    XCTAssertEqual(try steps([a, b], [a]), [.noSecond(1)])
    XCTAssertEqual(try steps([a, b], [a, c]), [.second(1, c)])
    // the first one goes: the second comes up into its place, with what it was turned to
    XCTAssertEqual(try steps([a, b], [b]), [.first(1, b, fromSecond: true), .noSecond(1)])
    XCTAssertEqual(try steps([a, b], [b, c]), [.first(1, b, fromSecond: true), .second(1, c)])
    XCTAssertEqual(try steps([a, b], [b, a]), [.first(1, b, fromSecond: true), .second(1, a)])
    // another first sound, and the second stays, goes or is another too
    XCTAssertEqual(try steps([a], [c]), [.first(1, c, fromSecond: false)])
    XCTAssertEqual(try steps([a, b], [c, b]), [.first(1, c, fromSecond: false)])
    XCTAssertEqual(try steps([a, b], [c]), [.first(1, c, fromSecond: false), .noSecond(1)])
    XCTAssertEqual(try steps([a, b], [c, d]), [.first(1, c, fromSecond: false), .second(1, d)])
    XCTAssertEqual(try steps([a], [c, d]), [.first(1, c, fromSecond: false), .second(1, d)])
    // (a pack's sound in the first place is known by its word, not by the number under it)
    XCTAssertEqual(try steps([b], [b, a]), [.second(1, a)])
    XCTAssertEqual(try steps([b, a], [b]), [.noSecond(1)])
    XCTAssertEqual(try steps([b], [b]), [])
    // what is so already asks nothing
    XCTAssertEqual(try steps([a], [a]), [])
    XCTAssertEqual(try steps([a, b], [a, b]), [])
    // no sound at all is not asked of the stage, nor three
    XCTAssertEqual(try steps([a, b], []), [])
    XCTAssertEqual(try steps([a], [a, b, c]), [])
    // a song with the same sound in both places has one thing on the table: another sound for it empties the second
    var twice = try song()
    stand([.first(1, a, fromSecond: false), .second(1, a)], in: &twice)
    XCTAssertEqual(sounds(twice)[1], [a])
    XCTAssertEqual(Wiring.Song.Asked(sounds: [1: [a, c]]).steps(from: twice), [.second(1, c)], "and a second sound beside it takes that place")
    XCTAssertEqual(Wiring.Song.Asked(sounds: [1: [a]]).steps(from: twice), [.noSecond(1)])
    let one = Wiring.Song.Asked(sounds: [1: [c]]).steps(from: twice)
    XCTAssertEqual(one, [.first(1, c, fromSecond: false), .noSecond(1)])
    stand(one, in: &twice)
    XCTAssertEqual(sounds(twice)[1], [c])
    // several players: one after the other, by their numbers; a player the song does not have is left out
    let body = try song()
    XCTAssertEqual(Wiring.Song.Asked(sounds: [3: [knell], 0: ["own/\(body.stage.sounds[0])", prism], 9: [a], -1: [a]]).steps(from: body), [.second(0, prism), .first(3, knell, fromSecond: false)])
  }

  func testTheTableIsLaidAgainWhenTheSongIsAnother() throws {
    let body = try song()
    var p = plan(body)
    XCTAssertTrue(p.shows(body))
    // things are moved, the table is seen nearer, and something waits on it: it still shows the song
    drag(&p, from: mid(p, "Glass"), to: Point(x: 700, y: 520))
    let y = page.h - 20
    p.down(1, at: Point(x: 400, y: y), time: 0)
    p.down(2, at: Point(x: 600, y: y), time: 0)
    p.moved(1, at: Point(x: 380, y: y), time: 0.1)
    p.moved(2, at: Point(x: 620, y: y), time: 0.1)
    p.up(1, at: Point(x: 380, y: y), time: 0.2)
    p.up(2, at: Point(x: 620, y: y), time: 0.2)
    for _ in 0..<120 { p.pass(1.0 / 60) }
    XCTAssertEqual(p.zoom, 1.2, accuracy: 1e-9)
    let waits = try XCTUnwrap(p.drop(says(echo), at: Point(x: 300, y: 300)))
    let tag = try XCTUnwrap(p.wiring.things[waits].flatMap { Wiring.effect(of: $0.type).tag })
    XCTAssertTrue(p.shows(body), "what waits is in no song")
    XCTAssertTrue(p.follows(body))
    // a fiber of the table that the song has not: it does not show the song until it is written and the stage has done it
    drag(&p, from: corner(p, "Left Pad", 3), to: mid(p, "Glass"))
    for _ in 0..<120 { p.pass(1.0 / 60) }
    XCTAssertFalse(p.shows(body))
    // (but it is still the song the table was laid from: what the hand did since is the table's alone, and may be
    // written into it. Not into one that something else changed meanwhile: the screen's sound, which the hand never
    // touched, would be taken back)
    XCTAssertTrue(p.follows(body))
    var elsewhere = body
    elsewhere.stage.packs[3] = knell
    XCTAssertFalse(p.follows(elsewhere))
    let relaid = p.again(song: elsewhere, says: says)
    XCTAssertEqual(relaid.line, WiringPlan.Line(text: WiringPlan.notKept, mood: .no), "the table laid from that one says what became of the hand's change")
    XCTAssertEqual(shape(relaid, "Tape")?.lit, false, "and what waited waits on it still")
    // (so does what a hand had linked of the things that waited: Tape stood in the keys' row, which no song ever had)
    var hand = plan(body)
    XCTAssertNotNil(hand.drop(says(echo), at: Point(x: 300, y: 300)))
    drag(&hand, from: corner(hand, "Tape", 0), to: mid(hand, "Keys"))
    for _ in 0..<120 { hand.pass(1.0 / 60) }
    XCTAssertTrue(hand.changed)
    XCTAssertEqual(shape(hand, "Tape")?.player, 1)
    XCTAssertTrue(hand.shapes.allSatisfy { $0.lit })
    let undone = hand.again(song: elsewhere, says: says)
    XCTAssertEqual(undone.line, WiringPlan.Line(text: WiringPlan.notKept, mood: .no))
    XCTAssertEqual(undone.shapes.filter { !$0.lit }.map { $0.name }, ["Tape"])
    XCTAssertEqual(self.tag(undone, "Tape"), self.tag(hand, "Tape"), "the very one")
    // (and a song that came to say by another way what the hand made of the table has it: Tape is the keys', where
    // it lay)
    func fibers(_ plan: WiringPlan) -> [String] {
      plan.wiring.links.map { l in [l.a, l.b].compactMap { plan.wiring.things[$0]?.name }.sorted().joined(separator: " + ") + " \(l.kind)" }.sorted()
    }
    var met = body, writes = hand
    XCTAssertNotNil(writes.write(into: &met))
    XCTAssertTrue(hand.shows(met) && !hand.follows(met))
    let laid = hand.again(song: met, says: says)
    XCTAssertTrue(laid.shows(met) && laid.follows(met))
    XCTAssertEqual(fibers(laid), fibers(plan(met)))
    XCTAssertEqual(shape(laid, "Tape")?.player, 1)
    XCTAssertTrue(laid.shapes.allSatisfy { $0.lit })
    XCTAssertLessThan(try XCTUnwrap(lies(laid, "Tape")).far(from: try XCTUnwrap(lies(hand, "Tape"))), 1e-9)
    XCTAssertTrue(undone.shows(elsewhere) && undone.follows(elsewhere) && !undone.changed)
    XCTAssertTrue(relaid.follows(elsewhere) && relaid.shows(elsewhere) && !relaid.follows(body))
    XCTAssertFalse(relaid.changed)
    // (what the table does not show is none of its business: a player nobody sits at)
    var unseen = body
    unseen.stage.packs[2] = prism
    XCTAssertTrue(p.follows(unseen))
    var written = body
    let asked = try XCTUnwrap(p.write(into: &written))
    XCTAssertFalse(p.shows(written), "the pad does not play Glass yet")
    XCTAssertFalse(p.follows(written), "nor is a song whose stage has not done it the one that was written")
    stand(asked.steps(from: written), in: &written)
    XCTAssertTrue(p.shows(written))
    XCTAssertTrue(p.follows(written))
    XCTAssertFalse(p.shows(body))
    XCTAssertFalse(p.follows(body))
    // the song is changed elsewhere: an effect for the pad, and the keys' effect gone with its cable
    var other = written
    other.chains.put(comp, at: 0)
    other.chains.clear(4)
    other.cables.stay(with: other.chains)
    XCTAssertEqual(other.cables.all, [])
    XCTAssertFalse(p.shows(other))
    // (and each of the three alone is seen: an effect more, one less, a cable less)
    var more = written, less = written, cut = written
    more.chains.put(comp, at: 0)
    less.chains.clear(4)
    less.cables.stay(with: less.chains)
    cut.cables.pull(0)
    XCTAssertFalse(p.shows(more))
    XCTAssertFalse(p.shows(less))
    XCTAssertFalse(p.shows(cut))
    XCTAssertTrue(![other, more, less, cut].contains { p.follows($0) })
    // (and a cable more: the screen's press turns a knob of Wide too, which no fiber of the table says)
    var wired = written
    let wide = try XCTUnwrap(written.chains[4]).tag
    XCTAssertTrue(wired.cables.put(Cables.One(from: .player(3, .press), to: .effect(wide), module: "atelier.eff.chorus", row: "depth", depth: 0.4)))
    XCTAssertFalse(p.shows(wired))
    XCTAssertFalse(p.follows(wired))
    XCTAssertEqual(p.again(song: wired, says: says).strands.filter { $0.does == .steers }.count, 2)
    var sound = written
    sound.stage.packs[1] = knell
    XCTAssertFalse(p.shows(sound))
    XCTAssertFalse(p.follows(sound))
    // laid again it is that song: what is still there lies where it lay, seen as it was, and what waited waits still
    let before = p.shapes
    let q = p.again(song: other, says: says)
    XCTAssertTrue(q.shows(other))
    XCTAssertTrue(q.follows(other) && !q.follows(written))
    XCTAssertEqual(q.shapes.map { $0.name }.sorted(), ["Glass", "Glue", "Keys", "Left Pad", "Out", "Own \(body.stage.sounds[0])", "Screen", "Tape"].sorted())
    XCTAssertEqual(q.shapes.filter { !$0.lit }.map { $0.name }, ["Tape"])
    XCTAssertEqual(q.line, WiringPlan.Line(text: WiringPlan.rest), "nothing of the table was lost: there is nothing to say")
    XCTAssertFalse(q.changed)
    XCTAssertNil(q.picked)
    XCTAssertTrue(q.strands.allSatisfy { $0.does != nil && $0.lit == 1 && $0.pulse == 0 }, "at rest, with no fiber on its way")
    // (its fibers hang as they do on a table that is opened with everything where it lies)
    var keeps = other
    keeps.wiring = q.kept
    let opened = WiringPlan(song: keeps, seats: WiringPlanTests.seats, says: says, surface: page, layout: q.layout)
    XCTAssertEqual(opened.shapes, q.shapes)
    for (a, b) in zip(opened.strands, q.strands) {
      XCTAssertEqual(a.points.count, b.points.count)
      for (x, y) in zip(a.points, b.points) { XCTAssertLessThan(x.far(from: y), 1e-6, "a fiber of the table laid again is not at rest") }
    }
    // (something is new, so all of the table is seen: no nearer than it was, and with the new thing on the page)
    XCTAssertLessThanOrEqual(q.zoom, 1.2 + 1e-9)
    let room = Tabletop.Rect(x: 0, y: 0, w: page.w, h: page.h).grown(by: -20 + 1e-6)
    for s in q.shapes { XCTAssertTrue(room.holds(s.frame.corners[0]) && room.holds(s.frame.corners[3]), s.name + " is not all on the page: \(s.frame)") }
    // (where things lie on the table itself, whatever the page sees of it: the same as before for those that were there)
    func lies(_ plan: WiringPlan, _ name: String) -> Point? { plan.wiring.things.first { $0.value.name == name }.flatMap { plan.layout.things[$0.key] } }
    for s in before where s.name != "Wide" {
      let was = try XCTUnwrap(lies(p, s.name)), now = try XCTUnwrap(lies(q, s.name))
      XCTAssertLessThan(was.far(from: now), 1e-6, s.name + " lies elsewhere")
    }
    // a song that only lost something: the table is seen exactly as it was
    var lost = written
    lost.chains.clear(4)
    lost.cables.stay(with: lost.chains)
    let r = p.again(song: lost, says: says)
    XCTAssertTrue(r.shows(lost))
    XCTAssertEqual(r.zoom, p.zoom)
    for s in r.shapes {
      let was = try XCTUnwrap(before.first { $0.name == s.name })
      XCTAssertLessThan(was.frame.mid.far(from: s.frame.mid), 1e-6, s.name + " is seen elsewhere")
      XCTAssertEqual(was.frame.w, s.frame.w, accuracy: 1e-6)
    }
    // the same song laid again is the same table to look at
    let same = p.again(song: written, says: says)
    XCTAssertEqual(same.shapes.map { $0.name }.sorted(), before.map { $0.name }.sorted())
    for s in same.shapes {
      let was = try XCTUnwrap(before.first { $0.name == s.name })
      XCTAssertLessThan(was.frame.mid.far(from: s.frame.mid), 1e-6, s.name)
    }
    // an effect from the list on the new table gets a tag that none had on the old one: the one that waits has its own
    var t = q
    let new = try XCTUnwrap(t.drop(says(echo), at: Point(x: 300, y: 300)))
    let now = try XCTUnwrap(t.wiring.things[new].flatMap { Wiring.effect(of: $0.type).tag })
    XCTAssertGreaterThan(now, tag)
    XCTAssertFalse(other.chains.of.values.contains { $0.tag == now })
    // (nor one that was given on the old table, though the new song has no effect at all)
    var bare = r
    let next = try XCTUnwrap(bare.drop(says(echo), at: Point(x: 300, y: 300)))
    XCTAssertGreaterThan(try XCTUnwrap(bare.wiring.things[next].flatMap { Wiring.effect(of: $0.type).tag }), tag)
    // (nor one that an effect of the old song had, though nothing was dropped there and that effect is gone: its
    // knobs may be kept by that tag still)
    var first = plan(body).again(song: lost, says: says)
    let third = try XCTUnwrap(first.drop(says(echo), at: Point(x: 300, y: 300)))
    XCTAssertGreaterThan(try XCTUnwrap(first.wiring.things[third].flatMap { Wiring.effect(of: $0.type).tag }), wide)
    // (nor one that was given on the old table to an effect that was put away there again)
    var gave = plan(body)
    let away = try XCTUnwrap(gave.drop(says(echo), at: Point(x: 300, y: 300)))
    let given = try XCTUnwrap(gave.wiring.things[away].flatMap { Wiring.effect(of: $0.type).tag })
    XCTAssertGreaterThan(given, wide)
    XCTAssertTrue(gave.putAway(away))
    var after = gave.again(song: lost, says: says)
    let fourth = try XCTUnwrap(after.drop(says(echo), at: Point(x: 300, y: 300)))
    XCTAssertGreaterThan(try XCTUnwrap(after.wiring.things[fourth].flatMap { Wiring.effect(of: $0.type).tag }), given)
    // (nor one that an effect had in the row of a player nobody sits at: that row is not on the table, and the song
    // that comes has lost it)
    var hidden = body
    hidden.chains.put(echo, at: 2 * EffectChains.long)
    let high = try XCTUnwrap(hidden.chains[2 * EffectChains.long]).tag
    XCTAssertGreaterThan(high, wide)
    var unsat = plan(hidden)
    XCTAssertNil(shape(unsat, "Tape"))
    unsat = unsat.again(song: lost, says: says)
    let fifth = try XCTUnwrap(unsat.drop(says(echo), at: Point(x: 300, y: 300)))
    XCTAssertGreaterThan(try XCTUnwrap(unsat.wiring.things[fifth].flatMap { Wiring.effect(of: $0.type).tag }), high)
    // fingers that were on the old table have hold of nothing on the new one
    var held = p
    held.down(1, at: mid(held, "Keys"), time: 90)
    var fresh = held.again(song: other, says: says)
    XCTAssertTrue(fresh.shapes.allSatisfy { !$0.held })
    XCTAssertEqual(fresh.up(1, at: Point(x: 10, y: 10), time: 91), [])
  }

  /// A song whose table the hands were on, and the page as they left it: the table is seen from further off and Glass
  /// lies elsewhere; Glue stands in a row for the pad, hung on the pad itself; Tape and Bell wait, with a fiber
  /// between them. The song has all that a song says of it, and the table as it was left (`kept`).
  private func left() throws -> (plan: WiringPlan, song: SongBody) {
    let body = try song()
    var p = plan(body)
    let y = page.h - 20
    p.down(1, at: Point(x: 400, y: y), time: 0)
    p.down(2, at: Point(x: 600, y: y), time: 0)
    p.moved(1, at: Point(x: 420, y: y), time: 0.1)
    p.moved(2, at: Point(x: 580, y: y), time: 0.1)
    p.up(1, at: Point(x: 420, y: y), time: 0.2)
    p.up(2, at: Point(x: 580, y: y), time: 0.2)
    for _ in 0..<60 { p.pass(1.0 / 60) }
    XCTAssertEqual(p.zoom, 0.8, accuracy: 1e-9)
    drag(&p, from: mid(p, "Glass"), to: Point(x: 700, y: 520))
    for _ in 0..<240 { p.pass(1.0 / 60) }
    for def in [says(comp), says(echo), says(knell)] { XCTAssertNotNil(p.drop(def, at: p.free(for: def.kind, in: page)), def.name) }
    XCTAssertFalse(p.changed, "what is only dropped waits: it is in no song")
    drag(&p, from: corner(p, "Glue", 0), to: mid(p, "Left Pad"))
    drag(&p, from: corner(p, "Bell", 0), to: mid(p, "Tape"))
    for _ in 0..<240 { p.pass(1.0 / 60) }
    XCTAssertTrue(p.changed && p.idle)
    var written = body
    let asked = try XCTUnwrap(p.write(into: &written))
    stand(asked.steps(from: written), in: &written)
    XCTAssertTrue(p.shows(written) && !p.shows(body))
    written.wiring = p.kept
    return (p, written)
  }
  /// Where a thing lies on the table itself, by its name.
  private func lies(_ plan: WiringPlan, _ name: String) -> Point? { plan.wiring.things.first { $0.value.name == name }.flatMap { plan.layout.things[$0.key] } }
  /// The tag of an effect on the table, by its name.
  private func tag(_ plan: WiringPlan, _ name: String) -> Int? { plan.wiring.things.values.first { $0.name == name }.flatMap { Wiring.effect(of: $0.type).tag } }
  /// All of the table is on the page, with a little room round it.
  private func allSeen(_ plan: WiringPlan, _ what: String = "") {
    let room = Tabletop.Rect(x: 0, y: 0, w: page.w, h: page.h).grown(by: -20 + 1e-6)
    for s in plan.shapes { XCTAssertTrue(room.holds(s.frame.corners[0]) && room.holds(s.frame.corners[3]), what + s.name + " is not all on the page: \(s.frame)") }
  }

  func testASongOpensWithItsTableAsTheHandsLeftIt() throws {
    let (p, saved) = try left()
    let kept = try XCTUnwrap(saved.wiring)
    XCTAssertEqual(kept.table, p.wiring)
    XCTAssertEqual(kept.lies, p.layout.things)
    XCTAssertEqual(Set(kept.lies.keys), Set(p.wiring.order), "every thing has its place")
    XCTAssertEqual(p.shapes.filter { !$0.lit }.map { $0.name }.sorted(), ["Bell", "Tape"])
    // written and read, the song opens with that table: every thing with the id it had, every fiber between the two
    // it was pulled between, and what waited
    let back = try JSONDecoder().decode(SongBody.self, from: JSONEncoder().encode(saved))
    XCTAssertEqual(back, saved)
    let o = plan(back)
    XCTAssertEqual(o.wiring, p.wiring)
    XCTAssertEqual(o.shapes.filter { !$0.lit }.map { $0.name }.sorted(), ["Bell", "Tape"])
    XCTAssertEqual(o.strands.filter { $0.does == .waits }.count, 1)
    func hangs(_ plan: WiringPlan, _ a: String, _ b: String) -> Bool {
      guard let x = shape(plan, a)?.id, let y = shape(plan, b)?.id else { return false }
      return plan.wiring.links.contains { $0.kind == .joins && Set([$0.a, $0.b]) == Set([x, y]) }
    }
    let own = "Own \(back.stage.sounds[0])"
    XCTAssertTrue(hangs(o, "Left Pad", "Glue") && !hangs(o, own, "Glue"), "the pad's row hangs on the pad, where the hand hung it")
    // (a song that kept no table has that row on the pad's sound, and nothing that waits)
    var bare = back
    bare.wiring = nil
    let song = plan(bare)
    XCTAssertTrue(hangs(song, own, "Glue") && !hangs(song, "Left Pad", "Glue"))
    XCTAssertEqual(song.shapes.map { $0.name }.sorted(), o.shapes.map { $0.name }.filter { $0 != "Tape" && $0 != "Bell" }.sorted())
    XCTAssertNotEqual(lies(song, "Glass"), lies(p, "Glass"))
    // each thing lies where it lay, and all of the table is seen, as big as the page takes: how it was seen is not kept
    for (id, at) in p.layout.things { XCTAssertLessThan(try XCTUnwrap(o.layout.things[id]).far(from: at), 1e-9, p.wiring.things[id]?.name ?? id) }
    XCTAssertGreaterThan(o.zoom, 0.8 + 1e-6)
    XCTAssertLessThanOrEqual(o.zoom, 1)
    allSeen(o)
    // (also what lies off the page as a table is first seen: Bell far out at the right, lower than the page is high)
    let bell = try XCTUnwrap(shape(p, "Bell")).id, out = Point(x: 1700, y: 1000)
    var far = saved
    far.wiring = Wiring.Kept(table: kept.table, lies: kept.lies.merging([bell: out]) { $1 })
    let wide = plan(far)
    XCTAssertEqual(wide.wiring, p.wiring)
    XCTAssertLessThan(try XCTUnwrap(wide.layout.things[bell]).far(from: out), 1e-9)
    XCTAssertLessThan(wide.zoom, 0.8)
    allSeen(wide, "Bell far out: ")
    // it is the song's table, at rest, with nothing to write and nothing to say
    XCTAssertTrue(o.shows(back) && o.follows(back))
    XCTAssertFalse(o.changed)
    XCTAssertTrue(o.idle && o.still)
    XCTAssertNil(o.picked)
    XCTAssertEqual(o.line, WiringPlan.Line(text: WiringPlan.rest))
    XCTAssertTrue(o.strands.allSatisfy { $0.does != nil && $0.lit == 1 && $0.pulse == 0 }, "at rest, with no fiber on its way")
    // what it keeps now is what it was opened with: a song that is only opened is not another
    XCTAssertEqual(o.kept.table, kept.table)
    XCTAssertEqual(Set(o.kept.lies.keys), Set(kept.lies.keys))
    for (id, at) in kept.lies { XCTAssertLessThan(try XCTUnwrap(o.kept.lies[id]).far(from: at), 1e-9) }
    // an effect from the list gets a tag that no effect on the table has: the one that waits has the highest of them,
    // which no effect of the song has
    let tags = [try XCTUnwrap(tag(o, "Wide")), try XCTUnwrap(tag(o, "Glue")), try XCTUnwrap(tag(o, "Tape"))]
    XCTAssertEqual(Set(tags).count, 3)
    XCTAssertEqual(tags.max(), tags[2])
    XCTAssertFalse(back.chains.of.values.contains { $0.tag == tags[2] })
    var more = o
    for n in 0..<3 {
      let new = try XCTUnwrap(more.drop(says(echo), at: more.free(for: .effect, in: page)))
      XCTAssertEqual(more.wiring.things[new].flatMap { Wiring.effect(of: $0.type).tag }, tags[2] + 1 + n)
    }
    XCTAssertEqual(Set(more.wiring.things.values.filter { $0.kind == .effect }.map { $0.type }).count, 6, "each effect has a word of its own")
  }

  func testWhereThingsLieIsToldWhenNothingMoves() throws {
    // what a song keeps of where things lie is where they stay: a thing in a hand, or one that slides on after it was
    // let go, is not there yet
    let body = try song()
    var p = plan(body)
    XCTAssertTrue(p.still)
    let from = mid(p, "Glass"), to = from + Point(x: 160, y: 60)
    drag(&p, from: from, to: to, lift: false)
    XCTAssertFalse(p.still, "a finger has it")
    p.up(1, at: to, time: 11)
    XCTAssertTrue(p.idle)
    XCTAssertFalse(p.still, "it slides on")
    var n = 0
    while !p.still, n < 600 {
      p.pass(1.0 / 60)
      n += 1
    }
    XCTAssertTrue(n > 0 && n < 600, "it comes to rest: \(n)")
    let kept = p.kept
    for _ in 0..<60 { p.pass(1.0 / 60) }
    XCTAssertEqual(p.kept, kept, "and stays where it is")
    XCTAssertNotEqual(lies(p, "Glass"), lies(plan(body), "Glass"))
    // (a finger on the empty table: nothing moves, but the hands are not off)
    p.down(1, at: Point(x: 900, y: 650), time: 20)
    XCTAssertFalse(p.still)
    p.up(1, at: Point(x: 900, y: 650), time: 20.05)
    XCTAssertTrue(p.still)
  }

  func testASongThatWasChangedSinceOpensAsItIsWithWhatWaited() throws {
    let (p, saved) = try left()
    func same(_ o: WiringPlan, _ names: [String], _ what: String) throws {
      for name in names { XCTAssertLessThan(try XCTUnwrap(lies(o, name), what + name).far(from: try XCTUnwrap(lies(p, name), what + name)), 1e-9, what + name + " lies elsewhere") }
    }
    let all = p.shapes.map { $0.name }.sorted(), own = "Own \(saved.stage.sounds[0])"
    // the screen plays Bell now (another page gave it that sound, or a build that knows no table): the table is the
    // song's. Bell stands there once, where it lay while it waited, and is the screen's; Tape waits still, but by
    // itself: the fiber between the two would make it the screen's row, and the song says no such thing
    var bell = saved
    bell.stage.packs[3] = knell
    let o = plan(bell)
    XCTAssertTrue(o.shows(bell) && o.follows(bell))
    XCTAssertFalse(o.changed)
    XCTAssertEqual(o.line, WiringPlan.Line(text: WiringPlan.rest))
    XCTAssertEqual(o.shapes.map { $0.name }.sorted(), all)
    XCTAssertEqual(shape(o, "Bell")?.player, 3)
    XCTAssertEqual(o.shapes.filter { !$0.lit }.map { $0.name }, ["Tape"])
    XCTAssertTrue(o.strands.allSatisfy { $0.does != nil && $0.does != .waits && $0.lit == 1 && $0.pulse == 0 })
    XCTAssertEqual(o.strands.count, p.strands.count - 1)
    try same(o, all, "the screen plays Bell: ")
    allSeen(o, "the screen plays Bell: ")
    XCTAssertTrue(o.still)
    // (what the song says is laid as a song is: the pad's row hangs on the pad's sound)
    let glue = try XCTUnwrap(shape(o, "Glue")).id, sound = try XCTUnwrap(shape(o, own)).id
    XCTAssertTrue(o.wiring.links.contains { $0.kind == .joins && Set([$0.a, $0.b]) == Set([glue, sound]) })
    // Glue was taken out of the pad's row on another page: it did not wait, so it is gone. What waited is all there,
    // with its fiber
    var lost = saved
    let place = try XCTUnwrap(lost.chains.of.first { $0.value.sound == comp }?.key)
    lost.chains.clear(place)
    lost.cables.stay(with: lost.chains)
    let q = plan(lost)
    XCTAssertTrue(q.shows(lost))
    XCTAssertEqual(q.shapes.map { $0.name }.sorted(), all.filter { $0 != "Glue" })
    XCTAssertEqual(q.shapes.filter { !$0.lit }.map { $0.name }.sorted(), ["Bell", "Tape"])
    XCTAssertEqual(q.strands.filter { $0.does == .waits }.count, 1)
    try same(q, all.filter { $0 != "Glue" }, "without Glue: ")
    allSeen(q, "without Glue: ")
    // (an effect from the list gets a tag that neither the one that waits has nor the one that is gone had)
    var more = q
    let new = try XCTUnwrap(more.drop(says(echo), at: more.free(for: .effect, in: page)))
    XCTAssertGreaterThan(try XCTUnwrap(more.wiring.things[new].flatMap { Wiring.effect(of: $0.type).tag }), max(try XCTUnwrap(tag(p, "Tape")), try XCTUnwrap(tag(p, "Glue"))))
    // somebody sits at the third player now. The table that was kept has no instrument for it, so it is not this
    // song's table as it stands, though it says nothing against the song: the song is laid, with the third player and
    // the Bell it plays, which is the one that waited
    var four = WiringPlanTests.seats
    four[2] = Wiring.Def(kind: .instrument, type: "pad-right", name: "Right Pad")
    let w = WiringPlan(song: saved, seats: four, says: says, surface: page)
    XCTAssertTrue(w.shows(saved))
    XCTAssertEqual(w.shapes.map { $0.name }.sorted(), (all + ["Right Pad"]).sorted())
    XCTAssertEqual(shape(w, "Bell")?.player, 2)
    XCTAssertEqual(w.shapes.filter { !$0.lit }.map { $0.name }, ["Tape"])
    XCTAssertNotNil(lies(w, "Right Pad"))
    allSeen(w, "four players: ")
    // and nobody sits at the keys: they are not on the table, nor is their row; what waited is
    var two = WiringPlanTests.seats
    two[1] = nil
    let v = WiringPlan(song: saved, seats: two, says: says, surface: page)
    XCTAssertTrue(v.shows(saved))
    XCTAssertEqual(v.shapes.map { $0.name }.sorted(), all.filter { $0 != "Keys" && $0 != "Wide" })
    XCTAssertEqual(v.shapes.filter { !$0.lit }.map { $0.name }.sorted(), ["Bell", "Tape"])
    XCTAssertEqual(v.strands.filter { $0.does == .waits }.count, 1)
    // a table that was kept with another song altogether: nothing of what that song said comes, only what waited
    let engine = try XCTUnwrap(GlowEngine())
    var kept = GlowStage(engine: engine, keep: nil).kept
    kept.packs = ["", "", "", ""]
    kept.sounds = [3, 9, 12, 20]
    kept.seconds = nil
    var plain = SongBody(stage: kept, dials: Dials(reading: engine), book: ChordBook())
    plain.wiring = saved.wiring
    let u = plan(plain)
    XCTAssertTrue(u.shows(plain))
    XCTAssertEqual(u.shapes.map { $0.name }.sorted(), ["Bell", "Keys", "Left Pad", "Out", "Own 20", "Own 3", "Own 9", "Screen", "Tape"])
    XCTAssertEqual(u.shapes.filter { !$0.lit }.map { $0.name }.sorted(), ["Bell", "Tape"])
    try same(u, ["Bell", "Keys", "Left Pad", "Out", "Screen", "Tape"], "another song: ")
  }

  /// A table is kept with each thing's name, its family and what its module gives as they were then. A module that
  /// was renamed since, taken off this iPad or given another family is what the app says it is now.
  func testAThingIsWhatTheAppSaysItIsNowWhateverTheKeptTableCalledIt() throws {
    let (p, saved) = try left()
    func opened(_ seats: [Wiring.Def?] = WiringPlanTests.seats, _ now: @escaping (Wiring.Def) -> Wiring.Def) -> WiringPlan {
      WiringPlan(song: saved, seats: seats, says: { now(self.says($0)) }, surface: page)
    }
    func thing(_ plan: WiringPlan, _ name: String) -> Wiring.Thing? { plan.wiring.things.values.first { $0.name == name } }
    /// The song's table, laid as a song is with what waited: all there under these names, each where it lay.
    func laid(_ o: WiringPlan, _ names: [String: String], _ what: String) throws {
      XCTAssertNotEqual(o.wiring, p.wiring, what + "it is the table as it was kept")
      XCTAssertTrue(o.shows(saved) && o.follows(saved), what + "it is not the song's")
      XCTAssertFalse(o.changed, what)
      XCTAssertEqual(o.shapes.map { $0.name }.sorted(), p.shapes.map { names[$0.name] ?? $0.name }.sorted(), what)
      XCTAssertEqual(o.shapes.filter { !$0.lit }.map { $0.name }.sorted(), ["Bell", "Tape"].map { names[$0] ?? $0 }.sorted(), what + "what waited")
      XCTAssertEqual(o.strands.filter { $0.does == .waits }.count, 1, what + "the fiber between the two that waited")
      for s in p.shapes {
        let name = names[s.name] ?? s.name
        XCTAssertLessThan(try XCTUnwrap(lies(o, name), what + name).far(from: try XCTUnwrap(lies(p, s.name))), 1e-9, what + name + " lies elsewhere")
      }
      allSeen(o, what)
    }
    // (with nothing said otherwise it is the table as it was left)
    XCTAssertEqual(opened { $0 }.wiring, p.wiring)
    // the sound Glass is called Crystal now
    let renamed = opened { $0.type == self.prism ? Wiring.Def(kind: $0.kind, type: $0.type, name: "Crystal", gives: $0.gives, family: $0.family) : $0 }
    try laid(renamed, ["Glass": "Crystal"], "a sound with another name: ")
    XCTAssertNil(thing(renamed, "Glass"))
    // a name that only begins as the kept one does is another name
    let shorter = opened { $0.type == self.prism ? Wiring.Def(kind: $0.kind, type: $0.type, name: "Glas", gives: $0.gives, family: $0.family) : $0 }
    try laid(shorter, ["Glass": "Glas"], "a shorter name: ")
    // the effect that waits stands elsewhere in a row now, and the sound that waits gives something
    let moved = opened { Wiring.module(of: $0.type) == "atelier.eff.model-delay" ? Wiring.Def(kind: $0.kind, type: $0.type, name: $0.name, gives: $0.gives, family: "space") : $0 }
    try laid(moved, [:], "another family: ")
    XCTAssertEqual(thing(moved, "Tape")?.family, "space")
    XCTAssertEqual(thing(p, "Tape")?.family, "echo")
    let gives = opened { $0.type == self.knell ? Wiring.Def(kind: $0.kind, type: $0.type, name: $0.name, gives: ["hits"], family: $0.family) : $0 }
    try laid(gives, [:], "a sound that gives something now: ")
    XCTAssertEqual(thing(gives, "Bell")?.gives, ["hits"])
    XCTAssertEqual(thing(p, "Bell")?.gives, [])
    // and a seat that is called otherwise
    var seats = WiringPlanTests.seats
    seats[1] = Wiring.Def(kind: .instrument, type: "keys", name: "Piano")
    let piano = opened(seats) { $0 }
    try laid(piano, ["Keys": "Piano"], "a seat with another name: ")
    XCTAssertNil(thing(piano, "Keys"))

    // the second of a name keeps its number, also when the first is put away: the app still calls its word so
    var twice = p
    let second = try XCTUnwrap(twice.drop(says(echo), at: twice.free(for: .effect, in: page)))
    XCTAssertEqual(twice.wiring.things[second]?.name, "Tape 2")
    XCTAssertTrue(twice.putAway(try XCTUnwrap(thing(twice, "Tape")).id))
    for _ in 0..<240 { twice.pass(1.0 / 60) }
    XCTAssertNil(thing(twice, "Tape"))
    var numbered = saved
    numbered.wiring = twice.kept
    let o = plan(numbered)
    XCTAssertEqual(o.wiring, twice.wiring, "the table as it was left")
    XCTAssertNotNil(thing(o, "Tape 2"))
    // (called Echo now, it is Echo: the only one of that name on the table)
    let echoes = WiringPlan(song: numbered, seats: WiringPlanTests.seats, says: { word in
      let d = self.says(word)
      return Wiring.module(of: word) == "atelier.eff.model-delay" ? Wiring.Def(kind: d.kind, type: d.type, name: "Echo", gives: d.gives, family: d.family) : d
    }, surface: page)
    XCTAssertNotEqual(echoes.wiring, twice.wiring)
    XCTAssertNil(thing(echoes, "Tape 2"))
    XCTAssertEqual(echoes.shapes.filter { !$0.lit }.map { $0.name }.sorted(), ["Bell", "Echo"])
    XCTAssertLessThan(try XCTUnwrap(lies(echoes, "Echo")).far(from: try XCTUnwrap(lies(twice, "Tape 2"))), 1e-9)
    // a name with a number that no second of a name gets is not the app's name with a number: it is another name
    var odd = plan(try song())
    let one = try XCTUnwrap(odd.drop(Wiring.Def(kind: .effect, type: echo, name: "Tape 1", family: "echo"), at: odd.free(for: .effect, in: page)))
    XCTAssertEqual(odd.wiring.things[one]?.name, "Tape 1")
    for _ in 0..<240 { odd.pass(1.0 / 60) }
    var first = try song()
    first.wiring = odd.kept
    let q = plan(first)
    XCTAssertNotEqual(q.wiring, odd.wiring)
    XCTAssertNil(thing(q, "Tape 1"))
    XCTAssertEqual(q.shapes.filter { !$0.lit }.map { $0.name }, ["Tape"])
    XCTAssertLessThan(try XCTUnwrap(lies(q, "Tape")).far(from: try XCTUnwrap(lies(odd, "Tape 1"))), 1e-9)
  }

  func testWhatSteeredAnEffectGoesWithItOutOfTheSong() throws {
    // the keys go through Tape, then Wide, and the pad's press turns a knob of Wide (a cable)
    let body = try song()
    var p = plan(body)
    p.drop(says(echo), at: Point(x: 300, y: 560))
    drag(&p, from: corner(p, "Tape", 0), to: mid(p, "Wide"))
    for _ in 0..<90 { p.pass(1.0 / 60) }
    XCTAssertTrue(p.idle)
    var song = body
    XCTAssertNotNil(p.write(into: &song))
    XCTAssertEqual(song.chains.inChain(1).compactMap { $0?.sound }, [echo, chorus])
    XCTAssertEqual(song.cables, body.cables)
    XCTAssertEqual(p.strands.filter { $0.does == .steers }.count, 1)
    XCTAssertTrue(p.shows(song))
    /// Wide is held still until it comes out of its row, and carried to a place.
    func carry(_ p: inout WiringPlan, to: Point, lift: Bool = true) {
      let at = mid(p, "Wide")
      p.down(1, at: at, time: 40)
      XCTAssertFalse(p.idle, "a finger is on the page")
      for _ in 0..<30 { p.pass(1.0 / 60) }
      for k in 1...20 {
        p.moved(1, at: at + (to - at) * (Double(k) / 20), time: 40.5 + Double(k) / 60)
        p.pass(1.0 / 60)
      }
      if lift { p.up(1, at: to, time: 41) }
    }
    // carried to the other side of Tape in one go, it is the same effect in another place: its cable stays, and so
    // does the fiber
    var q = p
    let tape = try XCTUnwrap(shape(q, "Tape")).frame
    carry(&q, to: Point(x: tape.x - 30, y: tape.mid.y), lift: false)
    XCTAssertTrue(q.changed)
    XCTAssertFalse(q.idle, "on its way it is in no row: the song is not written yet")
    guard case .snapped? = q.up(1, at: Point(x: tape.x - 30, y: tape.mid.y), time: 41).last else { return XCTFail(q.line.text) }
    XCTAssertTrue(q.idle)
    var moved = song
    XCTAssertEqual(q.write(into: &moved), Wiring.Song.Asked())
    XCTAssertEqual(moved.chains.inChain(1).compactMap { $0 }, song.chains.inChain(1).compactMap { $0 }.reversed(), "the same two, the other way round")
    XCTAssertEqual(moved.cables, song.cables)
    XCTAssertEqual(q.strands.filter { $0.does == .steers }.count, 1)
    XCTAssertEqual(q.line, WiringPlan.Line(text: "Wide stands first in its row.", mood: .yes))
    XCTAssertTrue(q.shows(moved))
    // set down on the empty table it is in no row, and so not in the song: its cable goes with it, and the fiber that
    // stood for the cable is pulled out of the table, which says so
    carry(&p, to: Point(x: 820, y: 620))
    XCTAssertTrue(p.idle)
    XCTAssertTrue(p.changed)
    XCTAssertEqual(p.strands.filter { $0.does == .steers }.count, 1, "until the song is written")
    let steers = try XCTUnwrap(p.strands.first { $0.does == .steers })
    tap(&p, steers.points[steers.points.count / 2])
    XCTAssertEqual(p.picked, steers.id)
    var out = song
    XCTAssertEqual(p.write(into: &out), Wiring.Song.Asked())
    XCTAssertEqual(out.chains.inChain(1).compactMap { $0?.sound }, [echo])
    XCTAssertEqual(out.cables.all, [])
    XCTAssertEqual(p.strands.filter { $0.does == .steers }.count, 0)
    XCTAssertEqual(p.strands.filter { $0.does == nil }.count, 1, "it whips back into its corner")
    XCTAssertEqual(p.line, WiringPlan.Line(text: "Left Pad steers Wide no more: its cable went with it."))
    XCTAssertNil(p.picked, "it was tapped, and is gone")
    XCTAssertFalse(p.changed)
    XCTAssertTrue(p.shows(out))
    XCTAssertNotNil(shape(p, "Wide"), "Wide itself waits on the table")
    // written once more, nothing more happens
    var twice = out
    XCTAssertEqual(p.write(into: &twice), Wiring.Song.Asked())
    XCTAssertEqual(twice, out)
    XCTAssertEqual(p.line.text, "Left Pad steers Wide no more: its cable went with it.")
    // a touch that is taken away leaves the page idle too
    p.down(2, at: mid(p, "Out"), time: 50)
    XCTAssertFalse(p.idle)
    p.cancel(2)
    XCTAssertTrue(p.idle)
  }

  func testOnlyTheCablesWhoseFibersWentArePulledOut() throws {
    // the keys go through Wide, then Tape. The pad's press turns a knob of Wide, the screen's one of Tape, and the
    // keys' own one of Tape too: three cables, three fibers
    var body = try song()
    body.chains.put(echo, at: 5)
    let tape = try XCTUnwrap(body.chains[5]).tag
    XCTAssertTrue(body.cables.put(Cables.One(from: .player(3, .press), to: .effect(tape), module: "atelier.eff.model-delay", row: "time", depth: 0.3)))
    XCTAssertTrue(body.cables.put(Cables.One(from: .player(1, .press), to: .effect(tape), module: "atelier.eff.model-delay", row: "mix", depth: 0.2)))
    let p = plan(body)
    XCTAssertTrue(p.shows(body))
    func fiber(_ p: WiringPlan, _ a: String, _ b: String) -> WiringPlan.Strand? {
      guard let f = p.wiring.fibers().first(where: { $0.kind != .joins && Set([p.wiring.things[$0.a]?.name, p.wiring.things[$0.b]?.name]) == Set([a, b]) }) else { return nil }
      return p.strands.first { $0.id == f.id }
    }
    XCTAssertEqual(p.strands.filter { $0.does == .steers }.count, 3)
    // the first two fibers are pulled out before the song is written: it loses their two cables, and keeps the third
    var q = p
    for (a, b) in [("Left Pad", "Wide"), ("Screen", "Tape")] {
      let s = try XCTUnwrap(fiber(q, a, b)), at = s.points[s.points.count / 2]
      tap(&q, at)
      XCTAssertEqual(q.picked, s.id, a + " to " + b)
      tap(&q, at)
      XCTAssertNil(fiber(q, a, b))
    }
    var cut = body
    XCTAssertEqual(q.write(into: &cut), Wiring.Song.Asked())
    XCTAssertEqual(cut.cables.all, [body.cables.all[2]])
    XCTAssertEqual(cut.chains, body.chains)
    XCTAssertTrue(q.shows(cut))
    XCTAssertNotNil(fiber(q, "Keys", "Tape"))
    // Wide is held still until it comes out of the row, and set down on the empty table: it is in no song, its cable
    // goes with it, and of the three fibers only the one that stood for that cable
    var r = p
    let at = mid(r, "Wide"), to = Point(x: 820, y: 620)
    r.down(1, at: at, time: 40)
    for _ in 0..<30 { r.pass(1.0 / 60) }
    for k in 1...20 {
      r.moved(1, at: at + (to - at) * (Double(k) / 20), time: 40.5 + Double(k) / 60)
      r.pass(1.0 / 60)
    }
    r.up(1, at: to, time: 41)
    var out = body
    XCTAssertEqual(r.write(into: &out), Wiring.Song.Asked())
    XCTAssertEqual(out.chains.inChain(1).compactMap { $0?.sound }, [echo])
    XCTAssertEqual(out.cables.all, Array(body.cables.all[1...]))
    XCTAssertNil(fiber(r, "Left Pad", "Wide"))
    XCTAssertNotNil(fiber(r, "Screen", "Tape"))
    XCTAssertNotNil(fiber(r, "Keys", "Tape"))
    XCTAssertEqual(r.line, WiringPlan.Line(text: "Left Pad steers Wide no more: its cable went with it."))
    XCTAssertTrue(r.shows(out))
  }

  /// Numbers that look like chance and are the same on every run.
  private struct Chance {
    var state: UInt64
    mutating func next(_ below: Int) -> Int {
      state = state &* 6364136223846793005 &+ 1442695040888963407
      return Int((state >> 33) % UInt64(max(1, below)))
    }
    mutating func unit() -> Double { Double(next(10_000)) / 10_000 }
  }

  func testManyHandsLeaveNothingTheAppCannotDo() throws {
    // hands that know nothing pull fibers, carry things about and off the page, tap, hold, drop and put away. Whatever
    // they do: every instrument has one or two sounds to play, no row is longer than four, no new fiber steers, the
    // table is written into the song and the stage has steps for it, after which the table shows the song, the song
    // opens as a table that shows it, and laid again it does too. (The song is written when the hands are off.)
    let start = try song(), list = [echo, comp, chorus, knell, prism, "own/7"]
    for seed in 0..<16 {
      var chance = Chance(state: UInt64(seed) &* 0x9E3779B97F4A7C15 &+ 12345), body = start, p = plan(start), time = 100.0
      let moves = p.strands.filter { $0.does == .steers || $0.does == .gives }.count
      func spot(_ c: inout Chance) -> Point { Point(x: 30 + c.unit() * (page.w - 60), y: 30 + c.unit() * (page.h - 60)) }
      func rest(_ p: inout WiringPlan, _ seconds: Double) { for _ in 0..<Int(seconds * 60) { p.pass(1.0 / 60) } }
      /// (what waits on a table, by its words)
      func waits(_ plan: WiringPlan) -> [String] { plan.shapes.filter { !$0.lit }.compactMap { plan.wiring.things[$0.id]?.type }.sorted() }
      for step in 0..<40 {
        let shapes = p.shapes, what = "seed \(seed), step \(step)", before = p
        guard let from = shapes.isEmpty ? nil : shapes[chance.next(shapes.count)], let to = shapes.isEmpty ? nil : shapes[chance.next(shapes.count)] else { return XCTFail(what) }
        time += 1
        switch chance.next(12) {
        case 0...4:
          // a fiber from a corner to another thing, or to nowhere
          let at = chance.next(6) == 0 ? spot(&chance) : to.frame.mid
          p.down(1, at: from.frame.corners[chance.next(4)], time: time)
          for k in 1...8 {
            p.moved(1, at: from.frame.mid + (at - from.frame.mid) * (Double(k) / 8), time: time + Double(k) / 60)
            p.pass(1.0 / 60)
          }
          p.up(1, at: at, time: time + 0.2)
        case 5, 6:
          // a thing is carried somewhere: onto the page, beside another, or off to the list
          let off = chance.next(5) == 0, at = off ? Point(x: -40, y: 300) : chance.next(2) == 0 ? spot(&chance) : Point(x: to.frame.maxX + from.frame.w / 2 + 3, y: to.frame.mid.y)
          p.down(1, at: from.frame.mid, time: time)
          if chance.next(3) == 0 { rest(&p, 0.5) }
          for k in 1...8 {
            let q = from.frame.mid + (at - from.frame.mid) * (Double(k) / 8)
            p.moved(1, at: q, time: time + 0.5 + Double(k) / 60, off: q.x < 0)
            p.pass(1.0 / 60)
          }
          p.up(1, at: at, time: time + 0.8, off: at.x < 0)
        case 7, 8:
          if shapes.count < 16 { p.drop(says(list[chance.next(list.count)]), at: spot(&chance)) }
        case 9, 10:
          // a fiber is tapped, once or twice
          let fibers = p.strands.filter { $0.does != nil }
          if !fibers.isEmpty {
            let f = fibers[chance.next(fibers.count)], at = f.points[f.points.count / 2]
            for n in 0..<(1 + chance.next(2)) {
              p.down(1, at: at, time: time + Double(n))
              p.up(1, at: at, time: time + Double(n) + 0.05)
            }
          }
        default:
          p.putAway(from.id)
        }
        rest(&p, 0.5)
        // what is on the table
        let d = p.wiring.read()
        for id in p.wiring.order where p.wiring.things[id]?.kind == .instrument {
          let n = d.plays.filter { $0.instrument == id }.count
          XCTAssertTrue(n >= 1 && n <= 2, what + ": \(p.wiring.things[id]?.name ?? "") plays \(n) sounds")
        }
        XCTAssertTrue(p.wiring.rows.allSatisfy { $0.effects.count <= 4 }, what)
        XCTAssertLessThanOrEqual(p.strands.filter { $0.does == .steers || $0.does == .gives }.count, moves, what + ": a fiber steers that no cable is behind")
        XCTAssertFalse(p.line.text.isEmpty, what)
        XCTAssertTrue(p.shapes.allSatisfy { $0.frame.x.isFinite && $0.frame.y.isFinite && !$0.held }, what)
        XCTAssertTrue(p.strands.allSatisfy { s in s.points.allSatisfy { $0.x.isFinite && $0.y.isFinite } }, what)
        // laid again of the song as it still is (something else changed it, say): whatever the hands did since the
        // song last had the table, it is that song's, and all that the song never had waits on it
        let undone = p.again(song: body, says: says), had = before.wiring.sounding()
        XCTAssertTrue(undone.shows(body) && undone.follows(body) && !undone.changed, what + ": laid again of the song as it was, it is another")
        XCTAssertEqual(waits(undone), p.wiring.order.filter { !had.contains($0) }.compactMap { p.wiring.things[$0]?.type }.sorted(), what + ": what the song never had")
        XCTAssertEqual(undone.line.text, p.changed ? WiringPlan.notKept : WiringPlan.rest, what)
        // the song and the stage
        let was = p.changed
        var next = body
        guard let asked = p.write(into: &next) else { return XCTFail(what + ": the table fits no song") }
        XCTAssertFalse(p.changed)
        if !was {
          XCTAssertEqual(asked, Wiring.Song.Asked(), what + ": the stage is asked though nothing was changed")
          XCTAssertEqual(next, body, what + ": the song is another though nothing was changed")
        }
        XCTAssertFalse(asked.sounds.values.contains { $0.isEmpty }, what + ": a player is asked to play nothing")
        stand(asked.steps(from: next), in: &next)
        XCTAssertTrue(p.shows(next), what + ": the table does not show the song it was written into")
        if step % 8 == 7 {
          XCTAssertTrue(plan(next).shows(next), what + ": the song does not open as a table that shows it")
          // with its table it opens as the hands left it, and what waited comes with a song that was changed since
          // and on to a table that is laid again: always as the song says
          var keeps = next, bare = next
          keeps.wiring = p.kept
          XCTAssertEqual(plan(keeps).wiring, p.wiring, what + ": the song does not open with its table as it was left")
          bare.chains = EffectChains()
          bare.cables = Cables()
          for (song, which) in [(next, "the same song"), (bare, "a song without its effects")] {
            var kept = song
            kept.wiring = p.kept
            for (table, how) in [(p.again(song: song, says: says), "laid again"), (plan(kept), "opened")] {
              XCTAssertTrue(table.shows(song) && table.follows(song) && !table.changed, what + ", " + which + " " + how + ": it is another")
              XCTAssertEqual(waits(table), waits(p), what + ", " + which + " " + how + ": what waited")
              XCTAssertEqual(Set(table.wiring.things.values.map { $0.type }).count, table.wiring.order.count, what + ", " + which + " " + how + ": two things of one word")
            }
          }
        }
        XCTAssertEqual(sounds(next), Wiring.Song(next, seats: WiringPlanTests.seats.map { $0?.type }).players.indices.map { i in p.wiring.toSong(seats: WiringPlanTests.seats.compactMap { $0?.type }).players[i].sounds }, what)
        body = next
      }
    }
  }
}
