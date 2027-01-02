// ATELIER for the iPad – the pictures that are taken of the app: how the desk is set up for each name in ATELIER_SHOT.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

#if DEBUG
import UIKit
import GlowKit
import GlowCore

extension StageDesk {
  /// A picture of a page was asked for (AtelierModel.shot plays the made-up instruments): "seated-sound-turned" is the sound's page,
  /// "seated-rows-turned" the loops' with more of them, one always on its way.
  func pose() {
    guard let what = ProcessInfo.processInfo.environment["ATELIER_SHOT"] else { return }
    let words = what.split(separator: "-").map(String.init)
    func after(_ s: Double, _ work: @escaping () -> Void) { DispatchQueue.main.asyncAfter(deadline: .now() + s, execute: work) }
    for w in words {
      switch w {
      case "sound":
        after(3.6) {
          self.step(to: 2)
          self.page = .sound
        }
        after(4.6) { self.turnTrack { $0.knobs[0] = 0.88 } }
      case "land", "landchord":
        // (two notes are held, pressed and slid, so that the land and the cells have something to show; or one key plays a chord)
        after(3.6) {
          self.step(to: w == "land" ? 2 : 1)
          self.page = .sound
          self.keyLook = KeyLook()
          if words.contains("clock") { after(4) { self.model?.note = LandSurface.said } }
          if w == "landchord" {
            self.turnTrack { $0.chords = true }
            self.keyLook.names = .all
          }
        }
        after(5) {
          self.send(0x91, 60, 110)
          if w == "land" { self.send(0x92, 67, 90) }
          for i in 0..<600 {
            after(0.1 + 0.05 * Double(i)) {
              let u = Double(i) * 0.05
              for c in 1...2 { self.send(0xD0 | c, Int(64 + 60 * sin(u * 1.3 + Double(c))), 0) }
              self.send(0xB1, 74, Int(64 + 60 * sin(u * 0.9)))
              if w == "land" { self.send(0xE2, 0, 64 + Int(6 * sin(u * 0.7))) }
            }
          }
        }
      case "settings": after(3.6) { self.panel = .settings }
      case "chords":
        after(3.6) {
          self.step(to: 1)
          self.page = .chords
          self.turnTrack {
            $0.chords = true
            $0.arp = true
          }
        }
        // (a chord is held, and given another shape under the finger; "key": the same on the chords of the key)
        after(4.6) {
          if words.contains("key") {
            self.turnWheel()
            self.turnTrack { $0.arp = false }
          }
          guard let engine = self.model?.engine, let s = self.wheel(engine).spots.first(where: { $0.fits && !$0.home && $0.kind == .major }) else { return }
          self.chord(s, on: true)
          self.edit(words.contains("piano") ? .shape(.minorSeven) : .shape(.sus4))
          if words.contains("piano") {
            self.edit(.turn)
            if !self.book.piano { self.turnPiano() }
          } else if words.contains("key") { for i in 0..<5 { after(0.6 + 0.06 * Double(i)) { self.string(i, 96) } } }
        }
      case "press":
        // (a finger leans on each of the three surfaces)
        after(4.2) { for s in self.seats.values { if let v = s.it as? FingerSurface, let at = v.home()?.at ?? v.drum(5) { v.show(point: at, press: 0.75) } } }
      case "chordpad":
        // (it is on the left; a chord on the keys is altered, one string plucked, and HOLD is on)
        after(3.6) { self.model?.turnOver(0) }
        after(4.4) {
          guard let q = self.model?.quads else { return }
          self.send(0x91, 60, 100, track: 1)
          q.finger(.down, 1, x: 400, y: 400, z: 0.5)
          q.finger(.moved, 1, x: 400, y: 700, z: 0.5)
          q.finger(.down, 2, x: 1550, y: 1500, z: 0.5)
          q.finger(.down, 3, x: 1000, y: 1000, z: 0.5)
          q.turn = 1
        }
      case "wires":
        // (the wiring table: an effect is put on it from the list, and a fiber pulled to it from the keys' corner)
        after(3.6) { self.page = .wires }
        after(4.6) {
          let life = self.wires, side = Tabletop.Point(x: WiringList.width, y: 0)
          guard let row = life.list.rows.first(where: { $0.isEffect }) else { return }
          life.down(1, at: row.frame.mid, time: 0)
          life.up(1, at: row.frame.mid, time: 0.05)
          guard let shapes = life.plan?.shapes, let keys = shapes.first(where: { $0.name == Seats.name(1) }), let effect = shapes.first(where: { $0.name == row.name }) else { return }
          let from = keys.frame.corners[2] + side, to = effect.frame.mid + side
          life.down(1, at: from, time: 1)
          for k in 1...10 { life.moved(1, at: from + (to - from) * (Double(k) / 10), time: 1 + 0.03 * Double(k)) }
          life.up(1, at: to, time: 1.3)
        }
      case "effects":
        after(3.6) {
          self.page = .effects
          self.turn {
            $0.slots[3].stays = true
            $0.slots[2].stays = true
          }
        }
      case "punch":
        // (two of them are held: one that plays, and an effect on top of it)
        after(3.6) {
          self.page = .effects
          self.punching = true
        }
        after(4.6) {
          self.punch(9, 0.6)
          self.punch(13, 0.3)
        }
      case "punchpad":
        // (they are the right pad's; on the glass when nobody sits there)
        after(3.6) { self.givePunches(to: 2) }
        after(4.6) { self.punch(6, 0.6, track: 2) }
      case "loops": after(3.6) { self.page = .loops }
      case "bench", "benchchords", "benchloops", "benchshape", "benchfingers":
        after(3.6) {
          self.page = .bench
          if w != "bench" { self.setBench { $0.choose(String(w.dropFirst(5))) } }
          self.turnTrack {
            $0.chords = true
            $0.arp = true
          }
          self.turn { $0.slots[2].stays = true }
        }
        after(5) {
          guard let engine = self.model?.engine, let s = self.wheel(engine).spots.first(where: { $0.home }) else { return }
          self.chord(s, on: true)
        }
      case "drums", "loopbox", "effectbox":
        // (a module that no ready setup begins with, first on the bench; the drums need a kit in front)
        after(4.4) {
          if w == "drums" { self.step(to: 0) }
          self.setBench { $0.change { $0.put(w == "drums" ? .drums : w == "loopbox" ? .loops : .effects, at: 0) } }
        }
      case "fold": after(4.4) { self.fold(true) }
      case "rows":
        // (more loops, kept of what is played, and always one of them on its way)
        after(3.6) { self.page = .loops }
        for (i, one) in [(1, [60, 64, 67]), (2, [43, 46]), (1, [72, 67, 64]), (2, [36, 48])].enumerated() {
          after(4.6 + 1.2 * Double(i)) {
            for (k, n) in one.1.enumerated() {
              self.send(0x90 | (1 + k), n, 96, track: one.0)
              after(0.1 + 0.2 * Double(k)) { self.send(0x80 | (1 + k), n, 64, track: one.0) }
            }
            after(0.9) { self.model?.keep(track: one.0) }
          }
        }
        func round(_ row: Int) {
          bring(1, row)
          after(2.4) { round(1 - row) }
        }
        after(10) { round(1) }
      case "jams", "build", "blend", "openjam", "perform":
        // (three jams, one with nobody on the keys and one without the right pad, and a song of them)
        after(3.6) { self.page = .loops }
        after(9) { self.model?.stage?.newLetter(1) }
        after(11.8) {
          self.model?.clear(track: 1, slot: 1)
          self.model?.stage?.newLetter(2)
        }
        after(14.6) {
          self.model?.clear(track: 2, slot: 2)
          guard w != "jams" else { return }
          var ids: [Int] = []
          self.jam.change { s in
            for l in [0, 0, 1, 1, 2, 0, 1, 0] { if let id = s.add(l, self.jam.jams) { ids.append(id) } }
            guard ids.count == 8 else { return }
            s.set(ids[1], blend: .echo, beats: 4)
            s.set(ids[3], blend: .riser, beats: 8)
            s.set(ids[6], blend: .hand)
            s.set(ids[5], player: 2, from: 1)
            s.change(ids[2]) { $0.effect = .muffle }
            s.change(ids[4]) { ($0.effect, $0.slope) = (.gate, .rises) }
          }
          self.jam.mode = w == "perform" ? .perform : .build
          guard ids.count == 8 else { return }
          switch w {
          case "build": self.jam.pick(.block(ids[5]))
          case "blend": self.jam.pick(.joint(ids[3]))
          case "openjam": self.jam.opened = 1
          default: self.jam.tap(1, 0)
          }
          if w == "perform" { after(1) { self.jam.finger(CGPoint(x: 0.4, y: 0.5)) } } else { self.jam.play(from: 0) }
        }
      case "hub":
        // (a module on two of the players, and the page that lists them all)
        after(3.6) {
          if let s = GlowLibrary.instruments.last?.sounds.first { self.choose(s) }
          self.page = .hub
        }
      case "chains", "chained", "knobs":
        // (effects in the chains of the player in front and of everything, one of them off)
        after(3.6) {
          let all = GlowLibrary.instruments.compactMap { $0.sounds.first }.filter { $0.isEffect }
          self.emptyChains()
          for s in all.prefix(3) { self.add(effect: s.id, to: self.front) }
          if let s = all.last { self.add(effect: s.id, to: EffectChains.everything) }
          self.change { $0.pass(self.front * EffectChains.long + 1, true) }
          self.page = .hub
          if w != "chains" { self.open(place: self.front * EffectChains.long) }
          self.faceKnobs = w == "knobs"
        }
      case "cables":
        // (the back of a module that a player has, with two cables in it)
        after(3.6) {
          guard let s = GlowLibrary.instruments.lazy.compactMap({ $0.sounds.first }).first(where: { !$0.isEffect && $0.instrument?.of.face != nil }) else { return }
          self.choose(s)
          after(1.4) {
            guard let s = self.synth(self.front) else { return }
            let rows = s.of.rows.filter { !$0.steps }.prefix(2).map { $0.key }, all: [Cables.From] = [.wave(.sine, 4), .player(self.front, .press)]
            self.cable { c in for (f, r) in zip(all, rows) { c.put(Cables.One(from: f, to: .player(self.front), module: s.of.id, row: r, depth: 0.4)) } }
            self.page = .hub          // (a face opens over the Modules page or the Bench)
            self.synthFace = true
            self.faceBack = true
          }
        }
      case "steer", "steers":
        // (the left pad steers a module's knobs, and a finger has slid on it: held, so that it is seen; and where they are chosen)
        after(3.6) {
          let t = GlowStage.Seat.left.rawValue
          guard let model = self.model, let s = GlowLibrary.instruments.lazy.compactMap({ $0.sounds.first }).first(where: { !$0.isEffect && $0.instrument?.of.face != nil }) else { return }
          self.step(to: t)
          self.choose(s)
          self.puts(steer: true, behind: t)
          after(1.4) {
            guard let s = self.synth(t) else { return }
            let ways: [(Cables.Push, Double)] = [(.across, 0.45), (.across, -0.5), (.up, 0.5), (.up, 0.35), (.press, 0.6)]
            self.cable { c in for ((p, d), r) in zip(ways, s.of.rows.filter { !$0.steps }) { c.put(Cables.One(from: .steer(t, p), to: .player(t), module: s.of.id, row: r.key, depth: d)) } }
            model.steers[t].hold = true
            model.steers[t].finger(.down, 200, x: 800, y: 1200, z: 0.3)
            model.steers[t].finger(.moved, 200, x: 1500, y: 600, z: 0.3)
            if w == "steers" { self.panel = .steer(t) }
          }
        }
      case "sounds", "found": after(3.6) { self.panel = .sounds }
      case "module":
        // (a sound of a module that is built in: a debug build has the example)
        after(3.6) { if let s = GlowLibrary.instruments.first?.sounds.first { self.choose(s) } }
        after(5) { self.panel = .sounds }
      case "face": synthFace = true
      case "synth":
        // (its knobs on the bench)
        after(3.6) {
          self.page = .bench
          self.setBench { $0.change { $0.put(.synth, at: 1) } }
          if let s = GlowLibrary.instruments.first?.sounds.first { self.choose(s) }
        }
        after(5) { if let s = self.synth(self.front) { self.turn(s, 0, to: s.of.rows[0].max) } }
      case "layouts":
        after(3.6) {
          self.step(to: 2)
          self.panel = .layouts(.right)
        }
      case "song": after(3.6) { self.panel = .song }
      case "songs": after(3.6) { self.panel = .songs }
      case "instruments": after(3.6) { self.panel = .instruments }
      default: break
      }
    }
  }
}
#endif
