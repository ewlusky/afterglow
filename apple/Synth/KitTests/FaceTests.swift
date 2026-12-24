// SynthKit's tests - the synth's face, without a device: every size it can have, every touch, on the real synth.
// SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).

import XCTest
import SynthCore
@testable import SynthKit

final class FaceTests: XCTestCase {
  // MARK: what a person sees

  private static let allOn: [(String, Float)] = [("drive.mix", 80), ("drive.amount", 18), ("drive.kind", 1), ("eq.low", 5), ("eq.mid", -12.5), ("eq.high", 3), ("phaser.mix", 50),
                                                 ("chorus.mix", 40), ("delay.mix", 30), ("reverb.mix", 25), ("comp.mix", 100), ("comp.threshold", -32)]

  /// The screen in the ways it can stand: at rest, with each kind of mover chosen, with each sheet and each card open.
  private func everyWay(_ screen: FaceScreen, sound: Int, _ look: (FacePerson, String) -> Void) {
    func shown(_ name: String, _ set: (FaceScene) -> Void) {
      let p = FacePerson(screen, sound: sound)
      set(p.scene)
      look(p, "\(name) in \(FaceSound.all[sound].name)")
    }
    shown("at rest") { _ in }
    for key in ["press", "lfo1", "env2", "amp", "macro1"] { shown(key) { $0.choose(FaceMover.all[FaceMover.place(key)]) } }
    for note in [1, 7, 17] {
      shown("an LFO in time, note \(note)") {
        $0.choose(FaceMover.all[FaceMover.place("lfo2")])
        $0.edit.once { [s = $0] in s.edit.set(FaceTable.at("lfo2.note"), Float(note)) }
        if note == 7 { $0.tap(.fader(FaceTable.at("lfo2.note"), own: true)) }
      }
    }
    for s in [FaceSheet.waves, .filter, .note, .effects, .one("env2"), .one("lfo2"), .one("delay"), .one("eq")] { shown(s.title) { $0.open(s) } }
    for e in FaceTable.effects {
      shown("the \(e)") {
        $0.edit.begin()
        for (key, v) in FaceTests.allOn { $0.edit.set(FaceTable.at(key), v) }
        $0.edit.end()
        $0.bring(e)
      }
    }
    shown("a mover before the drive") {
      $0.bring("drive")
      $0.edit.once { [s = $0] in s.edit.setDepth(FaceMover.all[FaceMover.place("press")], FaceTable.targets["drive.amount"]!, 12) }
      $0.choose(FaceMover.all[FaceMover.place("press")])
    }
    // (waves of the person's own: wanted, there, with the longest name, listened to, held over)
    let shape = [FaceTable.at("osc1.shape"), FaceTable.at("osc2.shape")], ours = Float(FaceTable.ownPlace)
    for (way, name) in [("wanted", nil), ("there", "Cello"), ("there with a long name", "A name as long as ever a name may be, no")] as [(String, String?)] {
      let set = { (s: FaceScene) in
        s.edit.once {
          for i in shape { s.edit.set(i, ours) }
          s.edit.set(FaceTable.at("osc2.level"), -6)
          if let n = name { for o in 0...1 { s.edit.set(SynthWave(name: n, MadeWave.four.table), of: o) } }
        }
      }
      shown("one's own wave \(way)", set)
      shown("one's own wave \(way), in the sheet") { set($0); $0.open(FaceSheet.waves) }
      shown("one's own wave \(way), under a mover") { set($0); $0.choose(FaceMover.all[FaceMover.place("press")]) }
      shown("one's own wave \(way), listening") { set($0); $0.listens(0, to: name ?? "A sound"); $0.listens(1, to: name ?? "A sound") }
      shown("one's own wave \(way), held over") { [set] s in
        set(s)
        if let b = s.layout.things.first(where: { $0.shown && $0.item == .file(0) })?.box { XCTAssertEqual(s.hover((b.midX, b.midY)), 0) }
      }
    }
    for name in ["Cello", "A name as long as ever a name may be, no"] {
      for note in [nil, 277.2] {
        shown("a wave that was found") { $0.took(.success(.init(wave: SynthWave(name: name, MadeWave.four.table), table: MadeWave.four.table, note: note)), for: 0, from: name) }
      }
      for why in [SynthWave.Unfit.noFile, .silent, .noNote, .noMemory] { shown("a wave that is none") { $0.took(.failure(why), for: 0, from: name) } }
    }
    shown("the tempo") {
      $0.edit.keep(tempo: 288.5)
      $0.open(FaceCard.tempo)
    }
    shown("the tempo stays") {
      $0.tap(.button(.beat))
      $0.tap(.button(.steady))
    }
    shown("the sounds") { $0.open(FaceCard.sounds) }
    shown("a name") {
      $0.wrote("A name as long as ever a name may be, no")
      $0.open(FaceCard.naming)
    }
    // (with sounds of the person's own, whatever they are called, and one of them changed)
    let p = FacePerson(screen, sound: sound)
    for n in ["Bass", "A name as long as ever a name may be, no", "夜の雨が降る街角でひとり待っている", "Été", "5", "6", "7", "8"] {
      var kept = FaceSound.all[sound].patch
      kept.name = n
      XCTAssertNoThrow(try p.bench.shelf.keep(kept))
    }
    p.scene.load(p.scene.sounds.firstIndex { $0.name.hasPrefix("A name") }!)
    p.scene.edit.once { p.scene.edit.set(FaceTable.at("filter1.drive"), 30) }
    look(p, "one's own at rest")
    p.scene.open(FaceCard.sounds)
    look(p, "one's own sounds")
    shown("a number") { $0.open(FaceCard.exact(FaceTable.at("filter1.resonance"))) }
    shown("a choice") {
      $0.open(FaceSheet.effects)
      $0.open(FaceCard.choices(FaceTable.at("delay.note")))
    }
    shown("by whom") {
      $0.choose(FaceMover.all[FaceMover.place("press")])
      if let place = $0.listed.first { $0.open(FaceCard.by(place)) }
    }
  }

  func testEveryThingHasRoomForAFinger() {
    for (name, screen) in FacePerson.screens {
      everyWay(screen, sound: 0) { p, way in
        let layout = p.scene.layout, whole = FaceBox(0, 0, screen.w, screen.h)
        let things = layout.things.filter { FaceScene.answers($0.item) }
        XCTAssertGreaterThan(things.count, 10, "\(name), \(way)")
        for t in things {
          XCTAssertGreaterThanOrEqual(min(t.box.w, t.box.h), 28, "\(name), \(way): \(t.item) is too small, \(t.box)")
          // (what a person taps all the time)
          switch t.item {
          case .tab, .mover, .button, .offer: XCTAssertGreaterThanOrEqual(min(t.box.w, t.box.h), 40, "\(name), \(way): \(t.item), \(t.box)")
          default: break
          }
          if t.rolls.isEmpty { XCTAssertTrue(whole.holds(t.box.x, t.box.y) && t.box.right < whole.w + 0.01 && t.box.bottom < whole.h + 0.01, "\(name), \(way): \(t.item) is not on the screen, \(t.box)") }
        }
        // (nobody lies on anybody else)
        let seen = things.filter(\.shown).map { (item: $0.item, card: $0.card, box: $0.box.cut($0.clip).inset(0.5, 0.5)) }.filter { $0.box.w > 0 && $0.box.h > 0 }
        for (i, a) in seen.enumerated() {
          for b in seen[(i + 1)...] where a.card == b.card && !a.box.apart(from: b.box) {
            XCTFail("\(name), \(way): \(a.item) \(a.box) and \(b.item) \(b.box) lie on each other")
          }
        }
      }
    }
  }

  func testEveryWordCanBeRead() {
    for (name, screen) in FacePerson.screens {
      for sound in FaceSound.all.indices where sound < 3 || name == "ipad" {
        everyWay(screen, sound: sound) { p, way in
          var grounds: [LightShape] = [], words: [FaceText] = []
          for layer in FaceLayer.allCases {
            let pen = p.drawn(layer)
            // (a card covers what lies under it)
            words = layer == .card ? pen.texts : words + pen.texts
            self.apart(words, "\(name), \(way)")
            grounds += pen.list.shapes.filter { $0.kind == LightShape.rectangle && $0.colour.w == 1 }
            for t in pen.texts { self.judge(t, on: grounds, "\(name), \(way): “\(t.string)”") }
          }
        }
      }
    }
  }
  /// No word is written over another.
  private func apart(_ texts: [FaceText], _ at: String) {
    let inks = texts.map { t -> FaceBox in
      let lines = t.symbol ? [""] : FaceFont.wrapped(t.string, t.size, t.weight, in: t.box.w)
      let w = t.symbol ? t.size : lines.map { FaceFont.width($0, t.size, t.weight) }.max() ?? 0
      let h = Double(lines.count - 1) * FaceFont.line(t.size) + 0.7 * t.size
      let x = t.side == .left ? t.box.x : t.side == .right ? t.box.right - w : t.box.midX - w / 2
      return FaceBox(x, t.box.midY - h / 2, w, h).cut(t.clip)
    }
    for (i, a) in inks.enumerated() where a.w > 1 && a.h > 1 {
      for (j, b) in inks.enumerated().dropFirst(i + 1) where b.w > 1 && b.h > 1 {
        let both = a.cut(b)
        if both.w > 1, both.h > 1 { XCTFail("\(at): “\(texts[i].string)” and “\(texts[j].string)” are written over each other") }
      }
    }
  }
  private func judge(_ t: FaceText, on grounds: [LightShape], _ at: String) {
    let lines = t.string.split(separator: "\n").map(String.init)
    let wide = lines.map { FaceFont.width($0, t.size, t.weight) }.max() ?? 0
    if !t.symbol {
      XCTAssertGreaterThanOrEqual(t.size, 13, at)
      if t.lines == 1 { XCTAssertLessThanOrEqual(wide, t.box.w + 0.5, "\(at) is cut off") }
      let needs = lines.reduce(0) { $0 + FaceFont.wrapped($1, t.size, t.weight, in: t.box.w).count }
      XCTAssertLessThanOrEqual(needs, t.lines, "\(at) is cut off")
      XCTAssertLessThanOrEqual(Double(t.lines) * FaceFont.line(t.size), t.box.h + 1, "\(at) is cut off below")
    }
    // (what is faint cannot be used now; what is scrolled away is not seen)
    let x = t.side == .left ? t.box.x + wide / 2 : t.side == .right ? t.box.right - wide / 2 : t.box.midX, y = t.box.midY
    guard t.alpha == 1, t.clip.holds(x, y) else { return }
    let under = grounds.last { abs(Double($0.centre.x) - x) <= Double($0.extent.x) && abs(Double($0.centre.y) - y) <= Double($0.extent.y) }
    let ground = under.map { RGB(r: Double($0.colour.x), g: Double($0.colour.y), b: Double($0.colour.z)) } ?? Ink.table
    let c = t.colour.contrast(ground)
    if c < 4.5 { XCTFail("\(at) stands out by \(c) only") }
  }

  func testEverySettingCanBeReached() {
    for (name, screen) in FacePerson.screens {
      var met: Set<Int> = []
      for s in [FaceSheet.waves, .filter, .note, .effects, .one("env2"), .one("lfo1"), .one("lfo2")] {
        let p = FacePerson(screen)
        p.scene.open(s)
        // (all of a sheet, scrolled to its end too)
        for _ in 0..<40 {
          for t in p.scene.layout.things where t.shown {
            switch t.item {
            case .fader(let i, _), .opens(let i), .wave(let i), .pick(let i, _): if t.box.cut(t.clip).h > 20 { met.insert(i) }
            default: break
            }
          }
          guard let room = p.scene.layout.rooms[.sheet], room.most > 0 else { break }
          p.down(1, room.box.x + 2, room.box.bottom - 5)
          p.move(1, room.box.x + 2, room.box.bottom - 25)
          p.move(1, room.box.x + 2, room.box.bottom - 105)
          p.wait(0.2)
          p.up(1)
        }
      }
      for m in FaceMover.all { if let i = m.macro { met.insert(i) } }
      // (where an effect stands is set by its tile)
      for t in FacePerson(screen).scene.layout.things { if case .link(let e) = t.item { met.insert(FaceTable.at(e + ".place")) } }
      XCTAssertEqual(Set(FaceTable.params.indices).subtracting(met).map { FaceTable.params[$0].key }, [], name)
    }
    for i in FaceTable.params.indices { XCTAssertFalse(FaceWords.help(i).isEmpty, FaceTable.params[i].key) }
  }

  func testItIsAllSaidAloudToo() {
    for (name, screen) in [("ipad", FacePerson.iPad), ("phone", FacePerson.phone), ("flat", FacePerson.flat)] {
      everyWay(screen, sound: 1) { p, way in
        for t in p.scene.layout.things where FaceScene.answers(t.item) && t.item != .field {
          let s = p.scene.spoken(t.item)
          XCTAssertFalse(s?.name.isEmpty ?? true, "\(name), \(way): \(t.item) has no name")
        }
      }
    }
    // a step up and down, as VoiceOver takes them
    let p = FacePerson(sound: FacePerson.plain)
    p.scene.nudge(.picture(.filter1), 1)
    XCTAssertGreaterThan(p.value("filter1.cutoff"), 1000)
    p.scene.choose(FaceMover.all[FaceMover.place("press")])
    p.scene.nudge(.picture(.filter1), 1)
    XCTAssertGreaterThan(p.depth("press", "filter1.cutoff") ?? 0, 0)
    p.scene.nudge(.picture(.filter1), -1)
    XCTAssertNil(p.depth("press", "filter1.cutoff"), "no route that moves nothing is left")
    p.scene.nudge(.mover(FaceMover.place("macro2")), 1)
    XCTAssertEqual(p.value("macro.m2"), 5)
  }

  func testPagesAndTheWayBackWithoutADrag() {
    let phone = FacePerson(FacePerson.phone)
    XCTAssertEqual(phone.scene.page(across: true, 1), "Waves")
    phone.wait(1)
    XCTAssertEqual(phone.scene.near, .waves)
    XCTAssertEqual(phone.scene.page(across: true, -1), "The sound")
    phone.wait(1)
    XCTAssertNil(phone.scene.page(across: true, -1), "there is nothing before the first")
    phone.scene.open(FaceSheet.effects)
    XCTAssertNotNil(phone.scene.page(across: false, 1))
    phone.wait(1)
    XCTAssertGreaterThan(phone.scene.rolledTo(.sheet), 100)
    XCTAssertNil(FacePerson().scene.page(across: true, 1), "a large screen has it all")
    // what lies on top goes first
    phone.scene.open(FaceCard.choices(FaceTable.at("delay.note")))
    XCTAssertTrue(phone.scene.back())
    XCTAssertNil(phone.scene.card)
    XCTAssertTrue(phone.scene.back())
    XCTAssertNil(phone.scene.sheet)
    XCTAssertFalse(phone.scene.back())
  }

  // MARK: what a finger does

  func testThreeFingersPlayAChordEachItsOwn() {
    let p = FacePerson(sound: FacePerson.plain), keys = FaceKeys(p.box(.keys), from: p.scene.low).all.filter { !$0.black }
    p.bench.forget()
    for (id, k) in [keys[0], keys[2], keys[4]].enumerated() { p.down(id, k.box.midX, k.box.bottom - 20) }
    XCTAssertEqual(p.bench.sent.filter { $0[0] & 0xF0 == 0x90 }.map { $0[1] }, [48, 52, 55])
    XCTAssertEqual(Set(p.bench.sent.filter { $0[0] & 0xF0 == 0x90 }.map { $0[0] }).count, 3, "each on a channel of its own")
    p.bench.play(seconds: 0.2)
    p.wait(0.02)
    XCTAssertEqual(p.bench.voices, 3)
    XCTAssertGreaterThan(p.bench.peak, 0.01)
    XCTAssertTrue(p.scene.sounding)
    // the second one alone is pressed and bent
    p.bench.forget()
    p.move(1, keys[2].box.midX, keys[2].box.bottom - 40)
    p.move(1, keys[2].box.midX + 9 + keys[2].box.w, keys[2].box.bottom - 126)
    let own = p.bench.sent.map { $0[0] & 0x0F }
    XCTAssertEqual(Set(own).count, 1)
    XCTAssertTrue(p.bench.sent.contains { $0[0] & 0xF0 == 0xD0 && $0[1] == 127 })
    let bend = p.bench.sent.last { $0[0] & 0xF0 == 0xE0 }!, semis = (Double(Int(bend[1]) | Int(bend[2]) << 7) - 8192) / 8191 * 48
    XCTAssertEqual(semis, 2, accuracy: 0.01, "a key's width is two semitones")
    for id in 0..<3 { p.up(id) }
    XCTAssertTrue(p.scene.player.notes.isEmpty)
    p.bench.play(seconds: 3)
    p.wait(1)
    XCTAssertEqual(p.bench.voices, 0)
    XCTAssertFalse(p.scene.moving, "it is at rest")
  }

  func testNotesStayWithHold() {
    let p = FacePerson()
    p.tap(.button(.hold))
    p.tap(.keys, at: (0.02, 0.9))
    p.tap(.keys, at: (0.3, 0.9))
    XCTAssertEqual(p.scene.player.notes.count, 2)
    p.tap(.keys, at: (0.02, 0.9))
    XCTAssertEqual(p.scene.player.notes.count, 1, "tapped again it goes")
    p.tap(.button(.hold))
    XCTAssertEqual(p.scene.player.notes.count, 0)
  }

  /// A computer's keyboard plays: the letters by where they lie, one finger of the synth's for each.
  func testTheLettersPlay() {
    let a = 0x04, w = 0x1A, s = 0x16, d = 0x07, g = 0x0A, quote = 0x34, z = 0x1D, x = 0x1B, q = 0x14
    let p = FacePerson(sound: FacePerson.plain)
    func keys() -> [Int] { p.scene.player.notes.values.map(\.key).sorted() }
    p.wait(1)
    for l in [a, d, g] { XCTAssertTrue(p.scene.letter(l, down: true)) }
    XCTAssertEqual(keys(), [48, 52, 55])
    XCTAssertEqual(Set(p.scene.player.notes.values.map(\.channel)).count, 3)
    XCTAssertTrue(p.scene.words.contains("Z and X"), p.scene.words)
    p.bench.play(seconds: 0.1)
    XCTAssertEqual(p.bench.voices, 3)
    XCTAssertTrue(p.scene.letter(d, down: true), "one that stays down is said again")
    XCTAssertEqual(p.bench.sent.filter { $0[0] & 0xF0 == 0x90 }.count, 3)
    // another octave for those that come, and not for those that are held
    XCTAssertTrue(p.scene.letter(x, down: true) && p.scene.letter(x, down: false))
    XCTAssertTrue(p.scene.letter(w, down: true) && p.scene.letter(quote, down: true))
    XCTAssertEqual(keys(), [48, 52, 55, 61, 77])
    for l in [a, d, g, w, quote] { XCTAssertTrue(p.scene.letter(l, down: false)) }
    XCTAssertEqual(keys(), [])
    XCTAssertTrue(p.scene.letter(z, down: true) && p.scene.letter(z, down: false))
    XCTAssertEqual(p.scene.low, 48)
    // what is no key of ours, and one that came up without having gone down here
    XCTAssertFalse(p.scene.letter(q, down: true))
    XCTAssertFalse(p.scene.letter(a, down: false))
    // they stay with "Hold", and a second one takes them away
    p.tap(.button(.hold))
    for l in [a, s, a] { XCTAssertTrue(p.scene.letter(l, down: true) && p.scene.letter(l, down: false)) }
    XCTAssertEqual(keys(), [50])
    p.tap(.button(.hold))
    // while something is written they are letters, and none is left sounding
    XCTAssertTrue(p.scene.letter(a, down: true))
    p.scene.typing = true
    XCTAssertEqual(keys(), [])
    XCTAssertFalse(p.scene.letter(s, down: true))
    p.scene.typing = false
    XCTAssertTrue(p.scene.letter(s, down: true))
    p.scene.leave(now: p.now)
    XCTAssertEqual(keys(), [])
    XCTAssertFalse(p.scene.letter(s, down: false))
    XCTAssertEqual(p.bench.sent.filter { $0[0] & 0xF0 == 0x90 }.count, p.bench.sent.filter { $0[0] & 0xF0 == 0x80 }.count)
  }

  func testOneDragTurnsTheFilterAndUndoTakesItBack() {
    let p = FacePerson(sound: 0), was = p.bench.values
    p.bench.forget()
    p.drag(.picture(.filter1), 60, -40)
    XCTAssertGreaterThan(p.value("filter1.cutoff"), 1500)
    XCTAssertGreaterThan(p.value("filter1.resonance"), 35)
    XCTAssertTrue(p.scene.words.hasPrefix("Cutoff "), p.scene.words)
    // a host that records hears of the finger's coming, its way and its going
    for key in ["filter1.cutoff", "filter1.resonance"] {
      let told = p.bench.told.filter { $0.key == key }.map(\.touch)
      XCTAssertEqual(told.first, .touched, key)
      XCTAssertEqual(told.last, .letGo, key)
      XCTAssertEqual(told.filter { $0 != .moved }.count, 2, key)
    }
    let then = p.bench.values
    p.tap(.button(.undo))
    XCTAssertEqual(p.bench.values, was)
    p.tap(.button(.redo))
    XCTAssertEqual(p.bench.values, then)
  }

  func testUndoLeavesWhatAHostHasTurned() {
    let p = FacePerson(sound: 0)
    p.drag(.fader(FaceTable.at("filter1.drive"), own: false), 60, 0)
    XCTAssertGreaterThan(p.value("filter1.drive"), 5)
    p.bench.set(SynthParam.named("reverb.mix")!, 77, .moved)
    p.tap(.button(.undo))
    XCTAssertEqual(p.value("filter1.drive"), 0)
    XCTAssertEqual(p.value("reverb.mix"), 77)
  }

  func testTwoTouchesMakeAFingerOpenTheFilter() {
    for screen in [FacePerson.iPad, FacePerson.phone, FacePerson.flat, FacePerson.side] {
      let p = FacePerson(screen, sound: FacePerson.plain)
      p.tap(.mover(FaceMover.place("press")))
      XCTAssertEqual(p.scene.mover?.key, "press")
      if screen != FacePerson.iPad { show(.filter, p) }
      let before = p.value("filter1.cutoff")
      p.drag(.picture(.filter1), 47, 3)
      XCTAssertEqual(p.value("filter1.cutoff"), before, "the setting itself stays")
      XCTAssertEqual(Double(p.depth("press", "filter1.cutoff") ?? 0), 47.0 / 235 * log2(1000), accuracy: 0.05)
      XCTAssertNil(p.depth("press", "filter1.resonance"), "one way at a time")
      // dragged back to where it stands: there is no route any more
      p.drag(.picture(.filter1), -47, 0)
      XCTAssertNil(p.depth("press", "filter1.cutoff"))
      XCTAssertEqual(p.bench.routes.compactMap { $0 }.count, 0)
      p.tap(.button(.done))
      XCTAssertNil(p.scene.mover)
    }
  }
  /// Brings a part onto the screen: by its tab, or by swiping where there are none.
  private func show(_ stage: FaceStage, _ p: FacePerson) {
    if p.scene.layout.things.contains(where: { $0.item == .tab(stage) }) {
      p.tap(.tab(stage))
      p.wait(1)
      return
    }
    // (where all of it is there at once there is nothing to turn to)
    for _ in 0..<12 {
      guard let room = p.scene.layout.rooms[.flow] else { return }
      let at = p.scene.layout.starts[stage]! - p.scene.rolledTo(.flow)
      if at < 40 { return }
      let head = p.scene.layout.things.first { if case .word(.side) = $0.item { return true }; if case .head = $0.item { return $0.shown }; return false }!
      let x = min(room.box.right - 10, max(room.box.x + 10, head.box.x + 5)), way = min(at, 150)
      p.down(1, room.box.right - 20, room.box.y + 2)
      p.move(1, room.box.right - 27, room.box.y + 2)
      p.move(1, room.box.right - 27 - way, room.box.y + 2)
      p.wait(0.2)
      p.up(1)
      p.wait(1)
      _ = x
    }
  }

  func testAMoverMovesWhatTheCoreSaysItMoves() {
    // the white mark lies where the core's own sum puts it: cutoff 1000 Hz and two octaves are 4000 Hz
    let p = FacePerson(sound: FacePerson.plain), to = SynthTarget.named("filter1.cutoff")!, i = FaceTable.at("filter1.cutoff")
    XCTAssertEqual(p.scene.edit.moved(i, to, by: 2), 4000, accuracy: 0.01)
    XCTAssertEqual(p.scene.edit.depth(i, to, reaching: 4000), 2, accuracy: 1e-6)
    let mix = SynthTarget.named("reverb.mix")!, m = FaceTable.at("reverb.mix")
    XCTAssertEqual(p.scene.edit.moved(m, mix, by: 30), 30, accuracy: 1e-6)
    // a level in decibels is moved in shares of what is heard: -60 dB is nothing, and half of all is -6
    let level = SynthTarget.named("osc2.level")!, l = FaceTable.at("osc2.level")
    XCTAssertEqual(p.scene.edit.moved(l, level, by: 50), -6.02, accuracy: 0.01)
    XCTAssertEqual(p.scene.edit.depth(l, level, reaching: -6.0206), 50, accuracy: 0.01)
  }

  func testAWavesPitchIsMovedInSmallSteps() {
    let p = FacePerson(sound: FacePerson.plain)
    p.scene.choose(FaceMover.all[FaceMover.place("lfo1")])
    p.drag(.picture(.osc1), 33, 0)
    let d = p.bench.routes.compactMap { $0 }.first { $0.to.key == "osc1.pitch" }!
    XCTAssertTrue(d.bothWays)
    XCTAssertGreaterThan(d.depth, 0.02)
    XCTAssertLessThan(d.depth, 1, "a small way is a vibrato, not a siren")
  }

  func testTapsAndNumbers() {
    let p = FacePerson(sound: 0), drive = FaceTable.at("filter1.drive"), line = FaceItem.fader(FaceTable.at("filter1.drive"), own: false)
    p.tap(line)
    XCTAssertEqual(p.scene.card, .exact(drive))
    XCTAssertFalse(p.scene.exact("loud"))
    XCTAssertTrue(p.scene.exact(" 7,5 "))
    XCTAssertEqual(p.value("filter1.drive"), 7.5)
    XCTAssertEqual(p.scene.written(drive), "7.5")
    p.tap(.button(.greater))
    XCTAssertGreaterThan(p.value("filter1.drive"), 7.5)
    p.tap(.button(.start))
    XCTAssertEqual(p.value("filter1.drive"), 0)
    XCTAssertNil(p.scene.card)
    // written with the device's keys: "Set" takes what stands there, a tap beside the card leaves all as it was
    var field = ""
    p.scene.type = { XCTAssertEqual(p.scene.writes?.label, FaceWords.full(drive)) }
    p.scene.typed = { field }
    for (written, tapped, then) in [("6", FaceItem.button(.set), Float(6)), ("9", .head(.effects), 6), ("11", .button(.start), 0)] {
      p.tap(line)
      p.tap(.field)
      p.scene.typing = true
      field = written
      p.tap(tapped)
      XCTAssertEqual(p.value("filter1.drive"), then, written)
      XCTAssertFalse(p.scene.typing)
      XCTAssertNil(p.scene.card)
      p.scene.open(nil as FaceSheet?)
      p.wait(1)
    }
    // twice at once: back to its start, and no card is left open
    p.drag(line, 80, 0)
    let b = p.box(line)
    for _ in 0..<2 {
      p.down(1, b.midX, b.midY)
      p.wait(0.05)
      p.up(1)
      p.wait(0.05)
    }
    XCTAssertEqual(p.value("filter1.drive"), 0)
    XCTAssertNil(p.scene.card)
    // the semitones: the upper half up, the lower half down
    let semis = FaceItem.semis(FaceTable.at("osc2.semis"))
    for _ in 0..<3 { p.tap(semis, at: (0.5, 0.2)) }
    p.tap(semis, at: (0.5, 0.8))
    XCTAssertEqual(p.value("osc2.semis"), 2)
    // a list: the choice that is tapped, and a tap beside it only closes it
    p.scene.open(FaceSheet.one("delay"))
    let note = FaceTable.at("delay.note")
    p.tap(.opens(note))
    XCTAssertEqual(p.scene.card, .choices(note))
    p.tap(.offer(FaceTable.params[note].choices.firstIndex(of: "1/4")!))
    XCTAssertEqual(p.scene.edit.choice("delay.note"), "1/4")
    p.tap(.opens(note))
    p.tap(.opens(note))
    XCTAssertNil(p.scene.card)
  }

  /// Ten waves: one by one, from the list, and by a finger that drags through one.
  func testThroughTheWaves() {
    let p = FacePerson(sound: 0), shape = FaceTable.at("osc1.shape"), all = FaceTable.params[shape].choices
    let next = FaceItem.step(shape, up: true), before = FaceItem.step(shape, up: false)
    XCTAssertEqual(p.scene.edit.choice("osc1.shape"), "Saw")
    p.scene.fetch = { _ in XCTFail("whoever only comes past a wave of their own is asked for nothing") }
    var met: [String] = [], said: Set<String> = []
    for _ in all {
      p.tap(next)
      met.append(p.scene.edit.choice("osc1.shape"))
      said.insert(p.scene.words)
      XCTAssertTrue(p.scene.words.hasPrefix(met.last! + ". "), p.scene.words)
    }
    XCTAssertEqual(met.first, "Pulse")
    XCTAssertEqual(Set(met), Set(all), "round and round")
    XCTAssertEqual(said.count, all.count, "each has its own sentence")
    p.tap(before)
    XCTAssertEqual(p.scene.edit.choice("osc1.shape"), "Triangle")

    p.tap(.wave(shape))
    XCTAssertEqual(p.scene.card, .choices(shape))
    p.tap(.wave(shape))
    XCTAssertNil(p.scene.card, "a second tap closes it")
    p.tap(.wave(shape))
    p.tap(.offer(all.firstIndex(of: "Voice")!))
    XCTAssertEqual(p.scene.edit.choice("osc1.shape"), "Voice")

    // a finger goes through it, and through a leaning triangle and a narrow pulse, and nothing else moves
    for (wave, key) in [("Voice", "osc1.morph"), ("Sync", "osc1.morph"), ("Triangle", "osc1.width"), ("Pulse", "osc1.width"), ("Saw", "osc1.fine")] {
      p.tap(.wave(shape))
      p.tap(.offer(all.firstIndex(of: wave)!))
      let was = p.scene.edit.values
      p.drag(.picture(.osc1), 40, 0)
      let now = p.scene.edit.values, moved = was.indices.filter { was[$0] != now[$0] }.map { FaceTable.params[$0].key }
      XCTAssertEqual(moved, [key], wave)
      XCTAssertGreaterThan(now[FaceTable.at(key)], was[FaceTable.at(key)], wave)
    }
    // and a mover takes it further
    p.tap(.wave(shape))
    p.tap(.offer(all.firstIndex(of: "Glass")!))
    let press = FaceMover.all[FaceMover.place("press")], morph = FaceTable.targets["osc1.morph"]!
    p.scene.choose(press)
    p.drag(.picture(.osc1), 40, 0)
    XCTAssertGreaterThan(p.scene.edit.depth(press.source, morph), 5)
  }

  /// A wave of the person's own: asked for, listened to, there; and undone.
  func testAWaveOfYourOwn() throws {
    for (name, screen) in [("ipad", FacePerson.iPad), ("phone", FacePerson.phone), ("flat", FacePerson.flat)] {
      let p = FacePerson(screen, sound: 0), shape = FaceTable.at("osc1.shape"), own = FaceItem.offer(FaceTable.ownPlace)
      var asked: [Int] = []
      p.scene.fetch = { asked.append($0) }
      show(.waves, p)
      func has(_ item: FaceItem) -> Bool { p.scene.layout.things.contains { $0.item == item } }
      /// The first wave's picture as it is drawn, and the whole sound's as it is measured.
      func seen() -> [String] {
        let b = p.box(.picture(.osc1))
        return FaceLayer.allCases.flatMap { p.drawn($0).list.shapes }.filter { $0.kind == LightShape.dot && b.holds(Double($0.centre.x), Double($0.centre.y)) }
          .map { "\($0.centre) \($0.extent)" }
      }
      func measured() -> [Float]? { p.scene.look()?.made()?.plain }
      XCTAssertFalse(has(.file(0)), name)

      // (its small picture in the row, or from the list where there is no room for a row)
      func choose() {
        if has(.pick(shape, FaceTable.ownPlace)) { return p.tap(.pick(shape, FaceTable.ownPlace)) }
        p.tap(.wave(shape))
        p.tap(own)
      }
      choose()
      XCTAssertEqual(asked, [0], "\(name): there is none yet, so the files are opened")
      XCTAssertEqual(p.scene.edit.choice("osc1.shape"), "Own")
      XCTAssertTrue(has(.file(0)), name)
      XCTAssertFalse(has(.picture(.osc1)), "\(name): in the place of the picture, for there is nothing to draw")
      p.bench.midi([0x90, 60, 100])
      p.bench.play(seconds: 0.2)
      XCTAssertGreaterThan(p.bench.peak, 0.01, "it is heard all the same")
      p.tap(.file(0))
      XCTAssertEqual(asked, [0, 0])

      // a file comes
      let cello = try SynthWave.read(MadeWave.wav(MadeWave.note(277.2)), name: "Cello"), before = p.bench.values
      p.scene.listens(0, to: "Cello")
      XCTAssertEqual(p.scene.words, "Listening to “Cello”.")
      XCTAssertEqual(p.scene.spoken(.file(0))?.value, "listening")
      p.scene.took(.success(cello), for: 0, from: "Cello")
      XCTAssertEqual(p.scene.words, "Cello: its note is C sharp, followed through \(cello.wave.forms) forms. Drag it sideways to go through them.")
      XCTAssertEqual(p.bench.waves, [cello.wave, nil])
      XCTAssertTrue(p.scene.changed)
      XCTAssertTrue(has(.file(0)) && has(.picture(.osc1)), "\(name): its name, and it")
      XCTAssertEqual(p.scene.spoken(.file(0))?.value, "Cello")
      XCTAssertEqual(p.bench.values, before)

      // a finger goes through it: to where it is another form
      let was = FaceWave.turn(cello.table, morph: Double(p.value("osc1.morph")))
      p.drag(.picture(.osc1), from: (0.2, 0.5), 60, 0)
      XCTAssertGreaterThan(p.value("osc1.morph"), before[FaceTable.at("osc1.morph")])
      let now = FaceWave.turn(cello.table, morph: Double(p.value("osc1.morph")))
      XCTAssertGreaterThan(zip(was, now).map { abs($0 - $1) }.max()!, 0.05)
      choose()
      XCTAssertEqual(asked, [0, 0, 0], "\(name): chosen once more, another file")
      XCTAssertTrue(p.scene.words.hasSuffix("Own. This one is Cello. Drag it sideways to go through it."), p.scene.words)

      // back to where it was, and forth again
      p.scene.tap(.button(.undo))
      p.scene.tap(.button(.undo))
      XCTAssertEqual(p.bench.waves, [nil, nil])
      XCTAssertEqual(p.scene.edit.choice("osc1.shape"), "Own")
      p.scene.tap(.button(.undo))
      XCTAssertEqual(p.scene.edit.choice("osc1.shape"), "Saw")
      XCTAssertFalse(p.scene.changed)
      p.scene.tap(.button(.redo))
      p.scene.tap(.button(.redo))
      XCTAssertEqual(p.bench.waves, [cello.wave, nil])

      // one that is laid on a wave that plays something else makes that its own, in one step
      p.scene.took(.success(MadeWave.four), for: 1, from: "Four")
      XCTAssertEqual(p.scene.words, "Four: 4 forms. Drag it sideways to go through them.")
      XCTAssertEqual(p.scene.edit.choice("osc2.shape"), "Own")
      p.scene.tap(.button(.undo))
      XCTAssertNotEqual(p.scene.edit.choice("osc2.shape"), "Own")
      XCTAssertEqual(p.bench.waves, [cello.wave, nil])

      // what cannot be one changes nothing
      let all = p.bench.values
      p.scene.took(.failure(.noNote), for: 0, from: "Rain")
      XCTAssertEqual(p.scene.words, "No note in “Rain”. One long note works best.")
      XCTAssertEqual(p.bench.waves, [cello.wave, nil])
      XCTAssertEqual(p.bench.values, all)

      // kept in a sound of the person's own, and there again when it is opened
      p.scene.open(FaceCard.naming)
      p.scene.wrote("With a cello")
      p.scene.tap(.button(.set))
      XCTAssertEqual(p.bench.shelf.named("With a cello")?.waves, [cello.wave, nil], name)
      p.scene.load(named: "Slow Weather")
      XCTAssertEqual(p.bench.waves, [nil, nil], "\(name): another sound has none of it")
      p.scene.tap(.button(.undo))
      XCTAssertEqual(p.bench.waves, [cello.wave, nil], "\(name): back at the sound before, its wave is there again")
      p.scene.tap(.button(.redo))
      XCTAssertEqual(p.bench.waves, [nil, nil], name)
      p.scene.load(p.scene.sounds.firstIndex { $0.name == "With a cello" }!)
      XCTAssertEqual(p.bench.waves, [cello.wave, nil], name)
      XCTAssertFalse(p.scene.changed)
      let drawn = seen(), sounds = measured()
      p.scene.took(.success(MadeWave.four), for: 0, from: "Four")
      XCTAssertTrue(p.scene.changed, "\(name): another wave alone is a change, with every value as it was")
      XCTAssertGreaterThan(drawn.count, 50, name)
      XCTAssertNotEqual(seen(), drawn, "\(name): its picture is its own")
      XCTAssertNotNil(sounds, name)
      XCTAssertNotEqual(measured(), sounds, "\(name): and so is the whole sound's")
      p.scene.tap(.button(.undo))
      XCTAssertFalse(p.scene.changed, name)
      XCTAssertEqual(seen(), drawn, name)
      XCTAssertEqual(measured(), sounds, name)
    }
  }

  /// A file may be long on its way (out of a cloud): what comes when another sound has been opened is not for that one.
  func testAFileThatComesTooLate() throws {
    let p = FacePerson(sound: 0), four = MadeWave.four
    p.scene.listens(0, to: "Four")
    p.scene.load(named: "Slow Weather")
    let words = p.scene.words, values = p.bench.values
    XCTAssertTrue(p.scene.listening.isEmpty)
    XCTAssertFalse(p.scene.took(.success(four), for: 0, from: "Four"))
    XCTAssertEqual(p.bench.waves, [nil, nil])
    XCTAssertEqual(p.bench.values, values)
    XCTAssertEqual(p.scene.words, words, "nor is anything said of it")
    XCTAssertFalse(p.scene.changed)
    // the other wave's, asked for since, is taken; and the first one's, asked for again
    p.scene.listens(1, to: "Four")
    XCTAssertTrue(p.scene.took(.success(four), for: 1, from: "Four"))
    XCTAssertEqual(p.bench.waves, [nil, four.wave])
    p.scene.listens(0, to: "Four")
    XCTAssertTrue(p.scene.took(.success(four), for: 0, from: "Four"))
    XCTAssertEqual(p.bench.waves, [four.wave, four.wave])
  }

  /// A file that is held over the screen: it falls into the wave that it is over.
  func testAFileHeldOverAWave() {
    for (name, screen) in FacePerson.screens {
      let p = FacePerson(screen, sound: 0)
      show(.waves, p)
      XCTAssertNil(p.scene.hover((1, 1)), name)
      for (o, picture) in [(0, FacePicture.osc1), (1, .osc2)] {
        guard p.scene.layout.things.contains(where: { $0.item == .picture(picture) && $0.shown }) else { continue }
        let b = p.box(.picture(picture))
        guard b.h > 4 else { continue }
        XCTAssertEqual(p.scene.hover((b.midX, b.midY)), o, name)
        XCTAssertEqual(p.scene.over, o)
        XCTAssertEqual(p.scene.words, "Let go, and it is wave \(o + 1).")
      }
      XCTAssertNil(p.scene.hover(nil))
      XCTAssertNil(p.scene.over)
      XCTAssertFalse(p.scene.words.hasPrefix("Let go"), name)
      p.scene.open(FaceCard.sounds)
      XCTAssertNil(p.scene.hover((screen.w / 2, screen.h / 2)), "\(name): not through a card")
    }
  }

  /// The tile under a wave's pitch: as many dots as it has copies, up for more of them, sideways for how far they are out of tune.
  func testAWavesCopies() {
    for (name, screen) in [("ipad", FacePerson.iPad), ("mini", FacePerson.mini), ("flat", FacePerson.flat)] {
      let p = FacePerson(screen, sound: FacePerson.plain), tile = FaceItem.picture(.copies1), was = p.scene.edit.values
      func moved(_ from: [Float]) -> [String] {
        let now = p.scene.edit.values
        return from.indices.filter { from[$0] != now[$0] }.map { FaceTable.params[$0].key }
      }
      XCTAssertGreaterThanOrEqual(p.box(tile).w, 44, name)
      XCTAssertGreaterThanOrEqual(p.box(tile).h, 44, name)
      // the first touch says what it is, a tap adds one, and after the last there is one again
      p.tap(tile)
      XCTAssertTrue(p.scene.words.contains("copies"), p.scene.words)
      XCTAssertEqual(p.value("osc1.unison"), 2)
      for _ in 0..<6 { p.tap(tile) }
      XCTAssertEqual(p.value("osc1.unison"), 8)
      p.tap(tile)
      XCTAssertEqual(p.value("osc1.unison"), 1)
      // two quick taps are two copies more, and no way back to the start
      for _ in 0..<2 {
        let b = p.box(tile)
        p.down(1, b.midX, b.midY)
        p.wait(0.05)
        p.up(1)
        p.wait(0.05)
      }
      XCTAssertEqual(p.value("osc1.unison"), 3)
      p.wait(1)
      // up: more; sideways: farther out of tune; a hair of the other way counts for nothing
      p.drag(tile, 4, -45)
      XCTAssertGreaterThan(p.value("osc1.unison"), 4)
      XCTAssertEqual(moved(was), ["osc1.unison"], name)
      XCTAssertTrue(p.scene.words.hasPrefix("Oscillator 1, unison "), p.scene.words)
      let then = p.scene.edit.values
      p.drag(tile, 40, 5)
      XCTAssertGreaterThan(p.value("osc1.spread"), 20)
      XCTAssertEqual(moved(then), ["osc1.spread"], name)
      p.tap(.button(.undo))
      XCTAssertEqual(p.scene.edit.values, then, "one step")
      // a finger's press spreads them, and the copies' own number stays
      p.scene.choose(FaceMover.all[FaceMover.place("press")])
      p.drag(tile, 40, -30)
      XCTAssertGreaterThan(p.depth("press", "osc1.spread") ?? 0, 10, name)
      XCTAssertEqual(p.scene.edit.values, then, "the settings stay")
    }
    // for somebody who does not see it: it says how many there are, and a step up is one more
    let p = FacePerson(sound: FacePerson.plain), said = { p.scene.spoken(.picture(.copies1))! }
    XCTAssertTrue(said().turns)
    XCTAssertTrue(said().name.hasSuffix("its copies"), said().name)
    XCTAssertTrue(said().value.contains("Unison 1"), said().value)
    p.scene.nudge(.picture(.copies1), 1)
    XCTAssertTrue(said().value.contains("Unison 2"), said().value)
  }

  /// An LFO in the time of the song: one tap beside its line, which then has a stop for each note.
  func testAnLFOKeepsTime() {
    let rate = FaceItem.fader(FaceTable.at("lfo1.rate"), own: true), note = FaceItem.fader(FaceTable.at("lfo1.note"), own: true), clock = FaceItem.button(.time)
    for (name, screen) in [("ipad", FacePerson.iPad), ("mini", FacePerson.mini), ("flat", FacePerson.flat)] {
      let p = FacePerson(screen, sound: FacePerson.plain)
      p.scene.edit.once { p.scene.edit.load(SynthPatch(), tempo: 120) }
      p.scene.choose(FaceMover.all[FaceMover.place("lfo1")])
      XCTAssertEqual(min(p.box(clock).w, p.box(clock).h), 44, name)
      XCTAssertGreaterThan(p.box(rate).w, 100, name)
      // it goes on about as fast as it went: of the plain notes at 120, an eighth's 4 Hz are nearest to its 5
      p.tap(clock)
      XCTAssertEqual(p.scene.edit.choice("lfo1.note"), "1/8", name)
      XCTAssertEqual(p.scene.edit.pace("lfo1"), 4, accuracy: 1e-9, name)
      XCTAssertTrue(p.scene.words.contains("keeps the song’s time"), p.scene.words)
      XCTAssertNil(p.scene.layout.things.first { $0.item == rate }, "one line, not two")
      // let go at once, it has its own rate again, and each tap was one step that can be taken back
      p.tap(clock)
      XCTAssertEqual(p.value("lfo1.rate"), 5, name)
      XCTAssertEqual(p.scene.edit.choice("lfo1.note"), "Free", name)
      p.tap(.button(.undo))
      XCTAssertNotEqual(p.scene.edit.choice("lfo1.note"), "Free", name)
      // the line: every note is one stop, from the slowest to the fastest, and "Free" is none of them
      p.drag(note, -600, 0)
      XCTAssertEqual(p.scene.edit.choice("lfo1.note"), "8/1", name)
      p.drag(note, p.box(note).w - 16, 0)
      XCTAssertEqual(p.scene.edit.choice("lfo1.note"), "1/32", name)
      p.drag(note, -(p.box(note).w - 16) * 8 / 16, 0)
      XCTAssertEqual(p.scene.edit.choice("lfo1.note"), "1/4", name)
      // what it has now, it takes along
      p.tap(clock)
      XCTAssertEqual(p.value("lfo1.rate"), 2, accuracy: 0.001, "a quarter at 120")
      // a tap on the line is the list of all notes, beside the line
      p.tap(clock)
      p.tap(note)
      XCTAssertEqual(p.scene.card, .choices(FaceTable.at("lfo1.note")))
      p.tap(.offer(6))
      XCTAssertEqual(p.scene.edit.choice("lfo1.note"), "1/2", name)
      XCTAssertEqual(p.scene.edit.pace("lfo1"), 1, accuracy: 1e-9, name)
    }
    // the other one has its own, and for somebody who does not see it the button says whether it is on
    let p = FacePerson(sound: FacePerson.plain)
    p.scene.choose(FaceMover.all[FaceMover.place("lfo2")])
    XCTAssertEqual(p.scene.spoken(clock)?.on, false)
    p.tap(clock)
    XCTAssertEqual(p.scene.spoken(clock)?.on, true)
    XCTAssertEqual(p.value("lfo1.note"), 0)
    let line = FaceItem.fader(FaceTable.at("lfo2.note"), own: true)
    for _ in 0..<20 { p.scene.nudge(line, -1) }
    XCTAssertEqual(p.scene.spoken(line)?.value, "8/1", "a step down ends at the slowest")
  }

  func testTapsMakeATempo() {
    func tempo(_ at: [Double]) -> Double? {
      var t = FaceTaps(), last: Double?
      for x in at { last = t.tap(x) }
      return last
    }
    XCTAssertNil(tempo([5]))
    XCTAssertEqual(tempo([5, 5.5])!, 120, accuracy: 1e-9)
    XCTAssertEqual(tempo((0..<40).map { 1000 + 0.6 * Double($0) })!, 100, accuracy: 1e-6)
    // a hand is some hundredths of a second off, and the last tap most of all: the line through all of them minds it less
    // than the mean of the gaps does
    let off = [0.0, 0.012, -0.015, 0.008, -0.01, 0.014, -0.006, 0.02], hand = off.enumerated().map { 0.5 * Double($0.offset) + $0.element }
    let line = abs(tempo(hand)! - 120), mean = abs(60 * 7 / (hand.last! - hand[0]) - 120)
    XCTAssertLessThan(line, 0.5)
    XCTAssertLessThan(line, mean)
    // another tempo at once: two taps have it; after a pause the first tap says nothing; a finger that bounces counts once
    XCTAssertEqual(tempo([0, 0.5, 1, 1.5, 2.3, 3.1])!, 75, accuracy: 1e-6)
    XCTAssertNil(tempo([0, 0.5, 1, 9]))
    XCTAssertEqual(tempo([0, 0.04, 0.5, 0.55, 1])!, 120, accuracy: 1e-9)
  }

  func testTheTempoIsThePersonsInTheApp() {
    for (name, screen) in [("ipad", FacePerson.iPad), ("upright", FacePerson.upright), ("phone", FacePerson.phone), ("side", FacePerson.side)] {
      let p = FacePerson(screen, sound: FacePerson.plain), own = p.scene.sound!.bpm, beat = FaceItem.button(.beat)
      XCTAssertEqual(p.bench.tempo, own)
      XCTAssertFalse(p.scene.changed, name)
      // tapped, and the finger's going is no beat; all the taps are one step
      p.tap(beat)
      XCTAssertEqual(p.scene.card, .tempo, name)
      let pad = p.box(.button(.tap))
      for _ in 0..<8 {
        p.down(1, pad.midX, pad.midY)
        p.wait(0.11)
        p.up(1)
        p.wait(0.48 - 0.11)
      }
      XCTAssertEqual(p.bench.tempo, 125, name)
      XCTAssertTrue(p.scene.words.hasPrefix("125 beats a minute"), p.scene.words)
      XCTAssertTrue(p.scene.changed, "it is not as it was made: \(name)")
      p.tap(.button(.set))
      XCTAssertNil(p.scene.card)
      p.tap(.button(.undo))
      XCTAssertEqual(p.bench.tempo, own, name)
      p.tap(.button(.redo))
      XCTAssertEqual(p.bench.tempo, 125, name)
      // dragged, three points a beat, and never further than it goes
      p.drag(beat, 0, 45)
      XCTAssertEqual(p.bench.tempo, 110, name)
      p.drag(beat, 0, 900)
      XCTAssertEqual(p.bench.tempo, 20, name)
      p.tap(.button(.undo))
      XCTAssertEqual(p.bench.tempo, 110, name)
      // written, and a little more or less
      p.tap(beat)
      XCTAssertEqual(p.scene.writes?.text, "110")
      XCTAssertFalse(p.scene.exact("fast"))
      XCTAssertTrue(p.scene.exact("92,5"))
      XCTAssertEqual(p.bench.tempo, 92.5, name)
      p.tap(.button(.greater))
      XCTAssertEqual(p.bench.tempo, 93, name)
      p.tap(.button(.less))
      p.tap(.button(.less))
      XCTAssertEqual(p.bench.tempo, 91, name)
      XCTAssertTrue(p.scene.exact("5000"))
      XCTAssertEqual(p.bench.tempo, 300, name)
      p.tap(.button(.start))
      XCTAssertEqual(p.bench.tempo, own, name)
      XCTAssertNil(p.scene.card)
      XCTAssertFalse(p.scene.changed, name)
    }
  }

  func testATempoThatStays() {
    let p = FacePerson(sound: FacePerson.plain), other = FaceSound.all.firstIndex { $0.bpm != p.bench.tempo && $0.bpm != 97 }!
    p.scene.edit.keep(tempo: 97)
    p.scene.load(other)
    XCTAssertEqual(p.bench.tempo, FaceSound.all[other].bpm, "a sound brings its own")
    p.scene.edit.keep(tempo: 97)
    p.tap(.button(.beat))
    p.tap(.button(.steady))
    XCTAssertEqual(p.scene.spoken(.button(.steady))?.on, true)
    p.tap(.button(.set))
    XCTAssertFalse(p.scene.changed, "that is no change to the sound")
    p.tap(.button(.after))
    p.tap(.button(.after))
    XCTAssertEqual(p.bench.tempo, 97, "now it stays")
    for _ in 0..<3 { p.scene.nudge(.button(.beat), 1) }
    XCTAssertEqual(p.scene.spoken(.button(.beat))?.value, "100 beats a minute")
    // in a host it is the host's: there is no button, and nothing sets it
    let q = FacePerson(sound: FacePerson.plain, finds: false), was = q.bench.tempo
    XCTAssertNil(q.scene.layout.box(.button(.beat)))
    XCTAssertFalse(q.scene.edit.keep(tempo: 97))
    XCTAssertEqual(q.bench.tempo, was)
    XCTAssertFalse(q.scene.changed, "a host's tempo is no change to the sound")
  }

  func testAMoverThatWaitsForAnother() {
    let p = FacePerson(sound: FacePerson.plain)
    p.scene.choose(FaceMover.all[FaceMover.place("lfo1")])
    p.drag(.only("voice.pitch"), 20, 0)
    let place = p.scene.listed.first!
    p.tap(.by(place))
    p.tap(.offer(FaceLayout.partners(p.scene.mover).firstIndex { $0?.key == "press" }!))
    XCTAssertEqual(p.bench.routes[place]?.by?.key, "press")
    XCTAssertTrue(p.scene.words.contains("only as much as Press"), p.scene.words)
    p.tap(.drop(place))
    XCTAssertNil(p.bench.routes[place])
    p.tap(.button(.undo))
    XCTAssertEqual(p.bench.routes[place]?.by?.key, "press")
  }

  func testMacrosAndTheWheelAreTurnedByHand() {
    let p = FacePerson(sound: 0)
    p.drag(.mover(FaceMover.place("macro1")), 0, -80)
    XCTAssertEqual(p.value("macro.m1"), 50, accuracy: 1)
    XCTAssertNil(p.scene.mover, "a drag does not choose it")
    p.bench.forget()
    p.drag(.mover(FaceMover.place("wheel")), 0, -160)
    XCTAssertEqual(p.bench.sent.last, [0xB0, 1, 127])
    // where the row scrolls, a drag along it scrolls
    let phone = FacePerson(FacePerson.phone, sound: 0)
    phone.drag(.mover(FaceMover.place("slide")), -100, 0)
    phone.wait(1.5)
    XCTAssertGreaterThan(phone.scene.rolledTo(.movers), 80)
    XCTAssertNil(phone.scene.mover)
  }

  func testAPhoneTurnsItsPagesAndScrolls() {
    let p = FacePerson(FacePerson.phone, sound: 0), wide = p.scene.layout.rooms[.flow]!.box.w
    XCTAssertEqual(p.scene.near, .sound)
    let b = p.scene.layout.rooms[.flow]!.box
    // a flick: one page on, whole
    p.down(1, b.right - 30, b.y + 12)
    p.move(1, b.right - 40, b.y + 12)
    for i in 1...5 {
      p.wait(1.0 / 60)
      p.move(1, b.right - 40 - Double(i) * 20, b.y + 12)
    }
    p.up(1)
    p.wait(1.5)
    XCTAssertEqual(p.scene.rolledTo(.flow), wide, accuracy: 0.5)
    XCTAssertEqual(p.scene.near, .waves)
    XCTAssertFalse(p.scene.moving)
    p.tap(.tab(.effects))
    p.wait(1)
    XCTAssertEqual(p.scene.near, .effects)
    XCTAssertEqual(p.scene.layout.rooms[.stage(.effects)]?.most, 0, "all of it is there at once")
  }

  func testAlongALineItTurnsAndAcrossItThePageScrolls() {
    let p = FacePerson(FacePerson.small, sound: 0)
    show(.effects, p)
    XCTAssertEqual(p.scene.effect, "reverb")
    let mix = FaceItem.fader(FaceTable.at("reverb.mix"), own: false), was = p.value("reverb.mix")
    p.drag(mix, 0, -60)
    XCTAssertEqual(p.value("reverb.mix"), was)
    XCTAssertGreaterThan(p.scene.rolledTo(.stage(.effects)), 0)
    p.wait(1)
    p.drag(mix, 50, 5)
    XCTAssertGreaterThan(p.value("reverb.mix"), was + 5)
  }

  // MARK: the row of effects

  /// Seven tiles in the order the sound goes through them: a tap brings one out large, a drag moves it.
  func testEffectsAreMovedAlongTheirRow() {
    for (name, screen) in FacePerson.screens {
      let p = FacePerson(screen, sound: 0), all = FaceTable.effects
      if screen.w < 1060 || screen.h < 540 { show(.effects, p) }
      let was = p.bench.values, page = p.scene.rolledTo(.flow)
      XCTAssertEqual(p.scene.edit.row, all, name)
      let boxes = all.map { p.box(.link($0)) }
      for (a, b) in zip(boxes, boxes.dropFirst()) { XCTAssertEqual(a.right, b.x, accuracy: 0.01, name) }
      // the drive, first, goes behind the phaser: two tiles on
      p.bench.forget()
      p.drag(.link("drive"), 2 * boxes[0].w, 3)
      XCTAssertEqual(p.scene.edit.row, ["eq", "phaser", "drive", "chorus", "delay", "reverb", "comp"], name)
      XCTAssertEqual(p.scene.effect, "drive", "\(name): and it is large now")
      XCTAssertEqual(p.scene.words, "The drive comes after the phaser, before the chorus.")
      XCTAssertEqual(p.scene.rolledTo(.flow), page, "\(name): the page stays")
      XCTAssertEqual(p.box(.link("drive")).x, boxes[2].x, accuracy: 0.01, name)
      for key in ["drive.place", "eq.place", "phaser.place"] {
        let told = p.bench.told.filter { $0.key == key }.map(\.touch)
        XCTAssertEqual([told.first, told.last], [.touched, .letGo], "\(name): \(key)")
      }
      XCTAssertFalse(p.bench.told.contains { !$0.key.hasSuffix(".place") }, "\(name): and nothing else")
      // far beyond the end it is last, back at its start nothing is left to take back
      p.drag(.link("eq"), 900, 0)
      XCTAssertEqual(p.scene.edit.row.last, "eq", name)
      XCTAssertEqual(p.scene.words, "The equalizer comes last, after the compressor.")
      p.tap(.button(.undo))
      p.tap(.button(.undo))
      XCTAssertEqual(p.bench.values, was, name)
    }
  }

  func testTheEffectThatIsLarge() {
    let p = FacePerson(sound: 0), was = p.bench.values
    for e in FaceTable.effects {
      p.tap(.link(e))
      XCTAssertEqual(p.scene.effect, e)
      XCTAssertTrue(p.scene.words.hasPrefix(FaceWords.effects[e]!), p.scene.words)
      XCTAssertNotNil(p.scene.layout.box(.picture(FacePicture(rawValue: e)!)))
      for key in FaceTable.first[e]! {
        XCTAssertTrue(p.scene.layout.things.contains { t in
          if case .pick(let i, _) = t.item { return i == FaceTable.at(key) }
          return t.item == .fader(FaceTable.at(key), own: false)
        }, key)
      }
      p.tap(.effect(e))
      XCTAssertEqual(p.scene.sheet, .one(e))
      p.tap(.button(.close))
    }
    XCTAssertEqual(p.bench.values, was, "looking changes nothing")
    // a sound with other effects: one that it has comes out; one that is heard stays
    p.scene.load(FacePerson.plain)
    XCTAssertFalse(p.scene.edit.heard("comp"))
    p.scene.edit.once { p.scene.edit.set(FaceTable.at("eq.mid"), -4) }
    XCTAssertTrue(p.scene.edit.heard("eq"))
    p.scene.load(0)
    XCTAssertTrue(p.scene.edit.heard(p.scene.effect))
    // what is moved by nobody and does nothing is off, and a mover brings it to life
    let to = FaceTable.targets["phaser.mix"]!
    XCTAssertFalse(p.scene.edit.heard("phaser"))
    p.scene.edit.once { p.scene.edit.setDepth(FaceMover.all[FaceMover.place("press")], to, 40) }
    XCTAssertTrue(p.scene.edit.heard("phaser"))
    // and its route leads there
    p.tap(.route(p.scene.listed.first { p.bench.routes[$0]?.to == to }!))
    XCTAssertEqual(p.scene.mover?.key, "press")
    XCTAssertEqual(p.scene.effect, "phaser")
    // a mover moves no effect along the row
    let row = p.scene.edit.row
    p.drag(.link("drive"), 80, 0)
    XCTAssertEqual(p.scene.edit.row, row)
    XCTAssertEqual(p.scene.words, "Press cannot move this.")
  }

  /// Another program may number the places as it likes, and give two the same one.
  func testTheRowIsTheCores() {
    let p = FacePerson(sound: 0)
    for (e, at) in [("drive", 9), ("eq", 3), ("phaser", 16), ("chorus", 3), ("delay", 1), ("reverb", 9), ("comp", 2)] { p.bench.set(SynthParam.named(e + ".place")!, Float(at), .moved) }
    p.scene.refresh()
    XCTAssertEqual(p.scene.edit.row, ["delay", "comp", "eq", "chorus", "drive", "reverb", "phaser"])
    // the first time one is moved they get numbers of their own, all in one step
    p.scene.nudge(.link("comp"), 1)
    XCTAssertEqual(p.scene.edit.row, ["delay", "eq", "comp", "chorus", "drive", "reverb", "phaser"])
    XCTAssertEqual(p.scene.edit.row.map { p.value($0 + ".place") }, [1, 2, 3, 4, 5, 6, 7])
    XCTAssertEqual(p.scene.spoken(.link("comp"))?.value, "off, 3 of 7")
    p.scene.edit.undo()
    XCTAssertEqual(p.value("phaser.place"), 16)
    p.scene.nudge(.link("delay"), -1)
    XCTAssertEqual(p.scene.words, "The delay comes first, before the compressor.")
  }

  /// A ring in a picture lies where its setting is, and stays under the finger.
  func testRingsStayUnderTheFinger() {
    let p = FacePerson(sound: FacePerson.plain)
    p.tap(.link("eq"))
    let b = p.box(.picture(.eq))
    for (n, from, dx, dy) in [("low", 0.2, 20.0, -30.0), ("mid", 0.55, -14, 25), ("high", 0.95, -20, -20)] {
      let at = p.value("eq.\(n)_at"), was = p.value("eq." + n)
      p.drag(.picture(.eq), from: (from, 0.5), dx, dy)
      XCTAssertEqual(FaceFilter.across(Double(p.value("eq.\(n)_at"))) * b.w, FaceFilter.across(Double(at)) * b.w + dx, accuracy: 0.6, n)
      XCTAssertEqual(Double(p.value("eq." + n)), Double(was) - dy / b.h * 44, accuracy: 0.1, n)
    }
    p.tap(.link("comp"))
    p.drag(.picture(.comp), 20, 0)
    XCTAssertEqual(Double(p.value("comp.threshold")), -24 + 20 / p.box(.picture(.comp)).w * 60, accuracy: 0.1)
    p.tap(.link("phaser"))
    p.drag(.picture(.phaser), 30, 0)
    XCTAssertEqual(log2(Double(p.value("phaser.at")) / 800), 30 / p.box(.picture(.phaser)).w * log2(1000), accuracy: 0.02)
    // a mover takes the equalizer's middle along, wherever the finger comes down
    p.tap(.link("eq"))
    p.scene.choose(FaceMover.all[FaceMover.place("press")])
    p.drag(.picture(.eq), from: (0.05, 0.5), 30, 0)
    XCTAssertGreaterThan(p.depth("press", "eq.mid_at") ?? 0, 0.5)
  }

  /// Windows of a host come in every size: nothing that is tapped is ever under 28 points.
  func testNoWindowMakesATargetTooSmall() {
    for w in stride(from: 320.0, through: 1400, by: 20) {
      for h in stride(from: 240.0, through: 1000, by: 40) {
        for effect in ["drive", "delay"] {
          let l = FaceLayout(FaceScreen(w: w, h: h), FacePose(row: FaceTable.effects, effect: effect, name: "Slow Weather"))
          for t in l.things where FaceScene.answers(t.item) {
            guard min(t.box.w, t.box.h) < 28 else { continue }
            XCTFail("\(Int(w)) x \(Int(h)): \(t.item) \(t.box)")
            return
          }
        }
      }
    }
  }

  /// And none of what stands still lies outside the window, or on something else: the app has two buttons more than the plug-in.
  func testNoWindowCutsAButtonOff() {
    var press = FacePose(row: FaceTable.effects, name: "Slow Weather With A Long Name")
    press.mover = FaceMover.all[FaceMover.place("press")]
    for w in stride(from: 320.0, through: 1400, by: 20) {
      for h in stride(from: 240.0, through: 1000, by: 40) {
        for pose in [FacePose(row: FaceTable.effects, name: "Slow Weather With A Long Name"), FacePose(row: FaceTable.effects, name: "Undertow"), press] {
          for app in [false, true] {
            var pose = pose
            (pose.finds, pose.beats) = (app, app)
            let still = FaceLayout(FaceScreen(w: w, h: h), pose).things.filter { FaceScene.answers($0.item) && $0.rolls.isEmpty }
            for (i, t) in still.enumerated() {
              let out = t.box.x < -0.01 || t.box.y < -0.01 || t.box.right > w + 0.01 || t.box.bottom > h + 0.01
              let on = still[(i + 1)...].first { !t.box.inset(0.5, 0.5).apart(from: $0.box.inset(0.5, 0.5)) }
              guard out || on != nil else { continue }
              XCTFail("\(Int(w)) x \(Int(h)), \(app ? "app" : "plug-in"), \(pose.name), \(pose.mover?.key ?? "no mover"): \(t.item) \(t.box) \(out ? "is outside" : "lies on \(on!.item) \(on!.box)")")
            }
          }
        }
      }
    }
  }

  func testAnotherSoundIsOneStep() {
    let p = FacePerson(sound: 0), was = p.bench.values, routes = p.bench.routes
    p.tap(.button(.after))
    XCTAssertEqual(p.bench.name, "Copper Bass")
    XCTAssertEqual(p.scene.ink.ink, .sun)
    XCTAssertEqual(p.bench.tempo, 104)
    p.tap(.button(.name))
    p.tap(.offer(3))
    XCTAssertEqual(p.bench.name, "Night Tram")
    p.tap(.button(.undo))
    p.tap(.button(.undo))
    XCTAssertEqual(p.bench.name, "Slow Weather")
    XCTAssertEqual(p.bench.tempo, 72, "its tempo comes back with it")
    XCTAssertEqual(p.bench.values, was)
    XCTAssertEqual(p.bench.routes, routes)
    XCTAssertEqual(p.scene.ink.ink, .orchid)
    p.tap(.button(.redo))
    XCTAssertEqual(p.bench.tempo, 104)
    // a patch of somebody else's keeps one colour
    XCTAssertEqual(FaceSound.ink(of: "Glass"), FaceSound.ink(of: "Glass"))
  }

  func testShowMePlaysEverySoundAndEnds() {
    for (i, s) in FaceSound.all.enumerated() {
      let p = FacePerson(sound: i)
      p.bench.forget()
      p.tap(.button(.show))
      XCTAssertTrue(p.scene.player.showing)
      var most: Float = 0
      for _ in 0..<900 where p.scene.player.showing {
        p.wait(0.05)
        p.bench.play(seconds: 0.05)
        most = max(most, p.bench.peak)
      }
      XCTAssertFalse(p.scene.player.showing, s.name)
      XCTAssertGreaterThan(most, 0.05, s.name)
      XCTAssertLessThan(most, 0.9, "\(s.name) is not too loud")
      XCTAssertEqual(p.bench.sent.filter { $0[0] & 0xF0 == 0x90 }.count, s.phrase.reduce(0) { $0 + $1.keys.count }, s.name)
      XCTAssertEqual(p.bench.sent.filter { $0[0] & 0xF0 == 0x90 }.count, p.bench.sent.filter { $0[0] & 0xF0 == 0x80 }.count, "\(s.name): every note ends")
    }
    // a finger on the keys stops it
    let p = FacePerson(sound: 0)
    p.tap(.button(.show))
    p.wait(0.5)
    p.tap(.keys)
    XCTAssertFalse(p.scene.player.showing)
    XCTAssertTrue(p.scene.player.notes.isEmpty)
  }

  func testNothingIsLeftSoundingWhenItGoes() {
    let p = FacePerson(sound: 0)
    p.tap(.button(.hold))
    p.tap(.keys)
    p.down(4, p.box(.keys).x + 10, p.box(.keys).bottom - 10)
    XCTAssertEqual(p.scene.player.notes.count, 2)
    p.scene.leave(now: p.now)
    XCTAssertTrue(p.scene.player.notes.isEmpty)
    XCTAssertEqual(p.bench.sent.filter { $0[0] & 0xF0 == 0x90 }.count, p.bench.sent.filter { $0[0] & 0xF0 == 0x80 }.count)
  }

  func testAHostsNotesLightItUpToo() {
    let p = FacePerson(sound: FacePerson.plain)
    p.wait(1)
    XCTAssertFalse(p.scene.moving)
    synth_midi(p.bench.engine.raw, 0x90, 60, 100)
    p.bench.play(seconds: 0.05)
    p.wait(0.05)
    XCTAssertTrue(p.scene.sounding)
    XCTAssertEqual(p.scene.struck, p.now, accuracy: 0.06)
  }

  /// An instrument plays: its keys light up, its finger stands on the tiles, its wheel turns the one on the screen.
  func testAnInstrumentIsSeenAsItPlays() throws {
    let p = FacePerson(sound: FacePerson.plain), engine = p.bench.engine
    p.wait(1)
    let still = p.drawn(.live).list.shapes.count
    XCTAssertFalse(p.scene.hand.live)
    for m in [[0x91, 60, 100], [0x92, 64, 100], [0xD2, 127], [0xE2, 0, 80], [0xB0, 1, 127]] as [[UInt8]] { XCTAssertTrue(engine.say(3, m)) }
    p.bench.play(seconds: 0.05)
    p.wait(0.05)
    XCTAssertTrue(engine.played.holds(60) && engine.played.holds(64) && !engine.played.holds(62))
    XCTAssertEqual(p.scene.hand.last.key, 64)
    XCTAssertEqual(p.scene.hand.last.press, 1)
    XCTAssertEqual(p.scene.hand.last.bend, 12, accuracy: 0.01)
    XCTAssertTrue(p.scene.hand.live)
    XCTAssertEqual(p.scene.player.wheel, 1)
    XCTAssertGreaterThan(p.drawn(.live).list.shapes.count, still + 20, "both keys are lit")
    // (a finger on the screen's own keys comes first, and bends nobody else's note)
    p.down(1, p.box(.keys).x + 10, p.box(.keys).bottom - 10)
    XCTAssertEqual(p.scene.hand.last.key, 48)
    p.up(1)
    XCTAssertEqual(p.scene.hand.last.key, 64)
    engine.say(3, [0xFF])
    p.bench.play(seconds: 3)
    p.wait(0.1)
    XCTAssertFalse(p.scene.hand.live)
    XCTAssertFalse(engine.played.any)
    XCTAssertEqual(p.scene.player.wheel, 1, "the wheel stays where it was left")
    // (and the screen's own turns it for all)
    p.drag(.mover(FaceMover.place("wheel")), 0, 80)
    let here = p.scene.player.wheel
    p.bench.play(seconds: 0.05)
    p.wait(0.05)
    XCTAssertLessThan(here, 0.6)
    XCTAssertEqual(engine.played.wheel, here, accuracy: 0.01)
    XCTAssertEqual(p.scene.player.wheel, here, accuracy: 0.01)
  }

  func testInstrumentsComeAndGo() {
    let p = FacePerson(sound: 0)
    p.scene.instruments = ["LUMI Keys"]
    XCTAssertEqual(p.scene.words, "LUMI Keys is connected. Play it.")
    XCTAssertEqual(p.scene.spoken(.button(.find))?.value, "LUMI Keys")
    p.scene.instruments = ["LUMI Keys", "Lightpad", "Seaboard"]
    XCTAssertEqual(p.scene.words, "Lightpad and Seaboard are connected. Play them.")
    p.tap(.button(.find))
    XCTAssertEqual(p.found, 1)
    XCTAssertEqual(p.scene.words, "LUMI Keys, Lightpad and Seaboard play it now.")
    p.scene.instruments = ["LUMI Keys", "Seaboard"]
    XCTAssertEqual(p.scene.words, "Lightpad is gone.")
    p.wait(5)
    XCTAssertEqual(p.scene.words, "Drag any picture. Tap below to choose what moves it.")
    XCTAssertNil(FacePerson(sound: 0, finds: false).scene.layout.box(.button(.find)), "a host connects them itself")
  }

  /// Every instrument has a hand of its own, and one that goes gives it back.
  func testInstrumentsHaveHandsOfTheirOwn() {
    var hands = SynthHands<String>()
    let first = (1...14).map { hands.come("\($0)") }
    XCTAssertEqual(first, Array(1...14))
    XCTAssertEqual(hands.come("3"), 3, "it has one already")
    XCTAssertEqual(hands.come("one more"), 14, "more than there are: two share the last")
    XCTAssertEqual(hands.leave("14"), 14)
    XCTAssertTrue(hands.taken.contains(14), "the other still has it")
    XCTAssertEqual(hands.leave("5"), 5)
    XCTAssertEqual(hands.leave("2"), 2)
    XCTAssertEqual([hands.come("a"), hands.come("b"), hands.come("c")], [5, 2, 14])
    XCTAssertEqual(hands.leave("nobody"), 14)
    XCTAssertFalse(hands.taken.contains(SynthEngine.host) || hands.taken.contains(SynthEngine.screen))
  }

  // MARK: its pictures

  func testTheSoundsOwnPictureIsMadeOnceForEachChange() throws {
    let p = FacePerson(sound: 0)
    p.look()
    XCTAssertGreaterThan(p.scene.dots.filter(\.on).count, 100)
    XCTAssertNil(p.scene.look(), "nothing has changed")
    XCTAssertNil(p.scene.more)
    // pressed it is brighter, and there is white to be seen
    p.scene.choose(FaceMover.all[FaceMover.place("press")])
    p.look()
    let more = try XCTUnwrap(p.scene.more)
    XCTAssertGreaterThan(zip(p.scene.dots, more).filter { $1.r > $0.r + 0.0045 && $1.value > 0.08 }.count, 20)
    // ours do not look alike
    let all = FaceLook.ours.map { FaceLook.dots($0) }
    for i in all.indices {
      for j in all.indices where j > i {
        let apart = zip(all[i], all[j]).reduce(0) { $0 + abs($1.0.value - $1.1.value) } / Double(all[i].count)
        XCTAssertGreaterThan(apart, 0.05, "\(FaceSound.all[i].name) and \(FaceSound.all[j].name)")
      }
    }
  }

  func testThereIsRoomForAllItDraws() {
    var small: [String: [SoundPicture.Dot]] = [:]
    for (name, screen) in FacePerson.screens {
      everyWay(screen, sound: 0) { p, way in
        p.scene.took((FaceLook.dots(FaceLook.ours[0]), FaceLook.dots(FaceLook.ours[5])))
        while let s = p.scene.unseenSound {
          let dots = small[s.name] ?? FaceLook.small(s)
          small[s.name] = dots
          p.scene.took(s, dots)
        }
        let keys = p.scene.layout.keys ? p.box(.keys) : nil
        if let k = keys { for i in 0..<5 { p.down(i, k.x + k.w * (0.1 + 0.2 * Double(i)), k.bottom - 10); p.move(i, k.x + k.w * (0.1 + 0.2 * Double(i)), k.y) } }
        for layer in FaceLayer.allCases {
          var pen = FacePen(room: 40_000)
          p.scene.draw(layer, &pen)
          XCTAssertLessThan(pen.list.shapes.count, FaceScene.room(layer), "\(name), \(way): \(layer)")
        }
      }
    }
  }

  /// FACE_SHOTS=FOLDER: the screen in every size, as pictures a browser opens. Nothing is checked here.
  func testPicturesForAPersonToLookAt() throws {
    guard let folder = ProcessInfo.processInfo.environment["FACE_SHOTS"] else { return }
    func save(_ name: String, _ p: FacePerson) throws {
      p.look()
      p.wait(5)
      try p.svg().write(toFile: "\(folder)/\(name).svg", atomically: true, encoding: .utf8)
    }
    for (name, screen) in FacePerson.screens {
      try save(name, FacePerson(screen, sound: 0))
      let press = FacePerson(screen, sound: 0)
      press.scene.choose(FaceMover.all[FaceMover.place("press")])
      try save("\(name)_press", press)
      // (a wave of many copies, and what leaning in does with them)
      let many = FacePerson(screen, sound: FaceSound.all.firstIndex { $0.name == "Beehive" }!)
      show(.waves, many)
      try save("\(name)_many", many)
      many.scene.choose(FaceMover.all[FaceMover.place("press")])
      try save("\(name)_many_press", many)
      // (a lead whose notes are tied and glide)
      let lead = FacePerson(screen, sound: FaceSound.all.firstIndex { $0.name == "Long Road" }!)
      show(.note, lead)
      try save("\(name)_lead", lead)
      // (an LFO in the time of the song, and the list of its notes)
      let time = FacePerson(screen, sound: FaceSound.all.firstIndex { $0.name == "Lighthouse" }!)
      time.scene.choose(FaceMover.all[FaceMover.place("lfo1")])
      try save("\(name)_time", time)
      time.tap(.fader(FaceTable.at("lfo1.note"), own: true))
      try save("\(name)_notes", time)
      // (the tempo, that stays for every sound)
      let beat = FacePerson(screen, sound: 0)
      beat.scene.edit.keep(tempo: 112)
      beat.tap(.button(.beat))
      beat.tap(.button(.steady))
      try save("\(name)_tempo", beat)
      // (each effect large, in a row that is not in its first order)
      for e in ["ipad", "phone", "flat"].contains(name) ? FaceTable.effects : [] {
        let p = FacePerson(screen, sound: 0)
        p.scene.edit.once {
          for (key, v) in FaceTests.allOn { p.scene.edit.set(FaceTable.at(key), key == "delay.mix" ? 0 : v) }
          p.scene.edit.move("comp", to: 1)
        }
        p.scene.bring(e)
        if name != "ipad" { show(.effects, p) }
        try save("\(name)_\(e)", p)
      }
      // (a wave of the person's own: none yet, one that is there, and in the sheet)
      for (way, wave) in [("own", MadeWave.four), ("wanted", nil)] as [(String, SynthWave.Found?)] {
        let p = FacePerson(screen, sound: 0)
        show(.waves, p)
        if let w = wave { p.scene.took(.success(w), for: 0, from: "Four") } else { p.scene.edit.once { p.scene.edit.set(FaceTable.at("osc1.shape"), Float(FaceTable.ownPlace)) } }
        p.scene.edit.once { p.scene.edit.set(FaceTable.at("osc1.morph"), 60) }
        try save("\(name)_\(way)", p)
        p.scene.open(FaceSheet.waves)
        try save("\(name)_\(way)_sheet", p)
      }
      let sheet = FacePerson(screen, sound: 2)
      sheet.scene.open(FaceSheet.effects)
      try save("\(name)_sheet", sheet)
      // (sounds of the person's own among ours, and one that is about to be kept)
      let own = FacePerson(screen, sound: 1)
      for (n, i) in [("Attic Choir", FacePerson.plain), ("My Bass", 1), ("Rain on Tin", 0), ("Slow Weather 2", 0)] {
        var kept = FaceSound.all[i].patch
        (kept.name, kept.like) = (n, FaceSound.all[i].name)
        try own.bench.shelf.keep(kept)
      }
      own.scene.load(1)
      own.scene.edit.once { own.scene.edit.set(FaceTable.at("filter1.drive"), 24) }
      own.scene.open(FaceCard.sounds)
      while let s = own.scene.unseenSound { own.scene.took(s, FaceLook.small(s)) }
      try save("\(name)_sounds", own)
      own.scene.tap(.button(.keep))
      try save("\(name)_naming", own)
    }
  }
}
