// The synth's face - the same screen for someone who hears it instead of seeing it: what each thing is called, what it
// stands at, and a step up or down.
// SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).

import Foundation

extension FaceScene {
  struct Spoken: Equatable {
    var name: String
    var value = ""
    var hint = ""
    /// It goes up and down in steps.
    var turns = false
    /// It is the one that is chosen.
    var on = false
    /// There to be read, not to be tapped.
    var still = false
  }

  /// Nil: only there to be looked at.
  func spoken(_ item: FaceItem) -> Spoken? {
    func to(_ t: SynthTarget?) -> String? {
      guard let m = mover else { return nil }
      return t.map { let d = edit.depth(m.source, $0); return d == 0 ? "not moved by \(m.name)" : "moved by \($0.text(Float(d)))" } ?? "\(m.name) cannot move this"
    }
    switch item {
    case .ground, .word(.exact), .word(.range), .word(.unit), .word(.help), .word(.label): return nil
    // (while it is written in, the device's own field is what is read out)
    case .field: return card == .naming && !typing ? Spoken(name: "Its name", value: naming, hint: "Tap to write it") : nil
    case .word(.yours): return Spoken(name: "Yours", still: true)
    case .word(.ours): return Spoken(name: "Made for it", still: true)
    case .word(.line): return Spoken(name: words, still: true)
    case .word(.side): return Spoken(name: mover?.name ?? "The sound", still: true)
    case .word(.title): return Spoken(name: sheet?.title ?? "", still: true)
    case .word(.heading(let g)): return Spoken(name: FaceTable.groups(g)[0].group, still: true)
    case .word(.routes): return Spoken(name: mover == nil ? "What moves in the sound: \(listed.count)" : listed.isEmpty ? "It moves nothing yet" : "It moves", still: true)
    case .word(.follows): return Spoken(name: "It follows the curve in Each note", still: true)
    case .sound: return Spoken(name: "The sound’s own picture", still: true)
    case .picture(let p):
      let (x, y) = stands(p), names = [x, y].compactMap { $0 }.map { FaceTable.params[$0.param].name }, whose = FaceTable.groups(p.group)[0].group
      let value = mover == nil ? [x, y].compactMap { $0 }.map { "\(FaceTable.params[$0.param].name) \(edit.text($0.param))" }.joined(separator: ", ") : to(x?.target ?? y?.target) ?? ""
      return Spoken(name: p.small ? "\(whose), its copies" : "\(whose), picture", value: value, hint: "Drag for \(names.joined(separator: " and ").lowercased())", turns: true)
    case .fader(let i, let own):
      return Spoken(name: FaceWords.full(i), value: own ? edit.text(i) : to(FaceTable.target[i]) ?? edit.text(i), hint: FaceWords.help(i), turns: true)
    case .only(let key):
      let t = FaceTable.targets[key]!
      return Spoken(name: "Each note’s \(t.name.lowercased())", value: to(t) ?? (edit.all(to: t).isEmpty ? "still" : "moved"),
                    hint: mover == nil ? "Choose a mover first" : "", turns: mover != nil)
    case .semis(let i): return Spoken(name: FaceWords.full(i), value: edit.text(i), hint: FaceWords.help(i), turns: true)
    case .mover(let i):
      let m = FaceMover.all[i], value = m.macro.map { edit.text($0) } ?? (m.isWheel ? "\(Int(player.wheel * 100)) %" : "")
      return Spoken(name: m.name, value: value, hint: "\(m.about). Choose it, then turn what it should move", turns: m.turns, on: mover?.key == m.key)
    case .keys: return Spoken(name: "Keys", hint: "Drag up a key to press harder, sideways to bend")
    case .tab(let s): return Spoken(name: s.title, on: s == near && sheet == nil)
    case .head(let s): return Spoken(name: s.title, hint: "Opens all its settings")
    case .effect(let g): return Spoken(name: "All settings of \(FaceWords.the(g))")
    case .link(let e):
      let row = edit.row
      return Spoken(name: FaceTable.groups(e)[0].group, value: "\(edit.heard(e) ? "on" : "off"), \(row.firstIndex(of: e)! + 1) of \(row.count)",
                    hint: "Shows it. Up and down moves it along the row", turns: true, on: e == effect)
    case .pick(let i, let c): return Spoken(name: "\(FaceWords.full(i)): \(FaceTable.params[i].choices[c])", on: Int(edit.values[i]) == c)
    case .wave(let i): return Spoken(name: FaceWords.full(i), value: edit.text(i), hint: FaceWords.help(i, choice: Int(edit.values[i])), turns: true)
    case .file(let o):
      return Spoken(name: "\(FaceTable.groups("osc\(o + 1)")[0].group), a wave of your own", value: listening[o] != nil ? "listening" : edit.waves[o]?.name ?? "none yet", hint: "Picks a wavetable, or a sound with one long note")
    case .step(let i, let up): return Spoken(name: "\(FaceWords.full(i)): the \(up ? "next" : "one before")")
    case .opens(let i): return Spoken(name: FaceWords.full(i), value: edit.text(i), hint: FaceWords.help(i))
    case .route(let place):
      guard let r = edit.routes[place] else { return nil }
      return Spoken(name: "\(FaceMover.of(r.from).name) moves \(FaceWords.what(r.to))", value: r.to.text(r.depth), still: mover != nil)
    case .drop(let place): return Spoken(name: edit.routes[place].map { "Leave \(FaceWords.what($0.to)) alone" } ?? "Take it away")
    case .by(let place): return Spoken(name: "How much of it", value: edit.routes[place]?.by.map { "as much as \(FaceMover.of($0).name)" } ?? "always")
    case .offer(let i):
      switch card {
      case .sounds: return Spoken(name: sounds[i].name, on: i == number)
      case .choices(let p): return Spoken(name: FaceTable.params[p].choices[i], on: Int(edit.values[p]) == i)
      case .by(let place):
        let who = FaceLayout.partners(mover)[i]
        return Spoken(name: who.map { "as much as \($0.name)" } ?? "always", on: edit.routes[place]?.by == who?.source)
      default: return nil
      }
    case .button(let b): return button(b)
    }
  }

  private func button(_ b: FaceButton) -> Spoken {
    let n = edit.synth.name
    switch b {
    case .before: return Spoken(name: "The sound before")
    case .name: return Spoken(name: n, value: changed ? "changed" : "", hint: "Opens the list of sounds")
    case .after: return Spoken(name: "The next sound")
    case .undo: return Spoken(name: "Undo")
    case .redo: return Spoken(name: "Redo")
    case .find: return Spoken(name: "Instruments", value: instruments.isEmpty ? "none connected" : FaceWords.list(instruments), hint: "Connects one by Bluetooth")
    case .beat: return Spoken(name: "Tempo", value: "\(FaceWords.tempo(edit.synth.tempo)) beats a minute", hint: "Opens a card where you can tap it", turns: true)
    case .tap: return Spoken(name: "Tap the beat here", value: "\(FaceWords.tempo(edit.synth.tempo)) beats a minute", hint: "The tempo follows your taps")
    case .steady: return Spoken(name: "For every sound", hint: "The tempo stays when you change the sound", on: edit.synth.steady)
    case .done: return Spoken(name: "Done")
    case .more: return Spoken(name: "All settings of \(mover?.name ?? n)")
    case .time: return Spoken(name: "In the song’s time", hint: "Once round takes a note, not a number of seconds", on: timed)
    case .show: return Spoken(name: "Show me", hint: "The sound plays itself", on: player.showing)
    case .hold: return Spoken(name: "Hold", hint: "Notes stay until you tap them again", on: keeps)
    case .down: return Spoken(name: "An octave lower")
    case .up: return Spoken(name: "An octave higher")
    case .close: return Spoken(name: "Close")
    case .less: return Spoken(name: "A little less")
    case .greater: return Spoken(name: "A little more")
    case .start: return Spoken(name: card == .tempo ? "The sound’s own tempo, \(FaceWords.tempo(ownTempo))" : "Start value")
    case .set: return Spoken(name: card != .naming ? "Set" : replaces ? "Replace the one of that name" : "Keep")
    case .keep: return Spoken(name: "Keep this sound", hint: "Asks for a name")
    case .remove: return Spoken(name: "Remove \(n) from the list")
    }
  }

  /// What a picture is stepped by: across where there is something, else up and down.
  private func stands(_ p: FacePicture) -> (x: FaceGrip?, y: FaceGrip?) { FaceArt(edit: edit, ink: ink, mover: mover, lit: false).grips(p, at: 0, w: 200, h: 100) }

  /// Three fingers turn a page: the parts beside each other, or a sheet's settings below each other. -> what stands there
  /// now, nil where there is no more.
  func page(across: Bool, _ way: Int) -> String? {
    let flow = layout.rooms[.flow]
    if across, sheet == nil, let room = flow {
      let at = near.rawValue + way
      guard FaceStage.allCases.indices.contains(at), room.most > 0 else { return nil }
      tap(.tab(FaceStage.allCases[at]))
      return FaceStage.allCases[at].title
    }
    let r: FaceRoll = sheet != nil ? .sheet : .stage(near)
    guard !across, let room = layout.rooms[r] else { return nil }
    let at = rolledTo(r), to = bounded(at + Double(way) * room.box.h * 0.8, 0, room.most)
    guard abs(to - at) > 1 else { return nil }
    glide(r, to: to)
    return "\(Int(100 * to / room.most)) %"
  }

  /// Two fingers draw a Z: whatever lies on top goes. False: nothing does.
  func back() -> Bool {
    if card != nil { open(nil as FaceCard?) } else if sheet != nil { open(nil as FaceSheet?) } else if mover != nil { choose(nil) } else { return false }
    return true
  }

  /// One step up or down.
  func nudge(_ item: FaceItem, _ way: Int) {
    func one(_ i: Int, _ t: SynthTarget?, own: Bool = false) {
      guard let m = mover, !own else { return step(i, way) }
      guard let t = t else { return say("\(m.name) cannot move this.") }
      deeper(m, t)
    }
    func deeper(_ m: FaceMover, _ t: SynthTarget) {
      let k = Double(t.knob(Float(edit.depth(m.source, t)))) + 0.05 * Double(way)
      edit.once {
        edit.setDepth(m, t, abs(k) < 0.02 ? 0 : Double(t.turn(Float(bounded(k, -1, 1)))))
        edit.tidy(m)
      }
      say("\(m.name) moves \(FaceWords.what(t)) by \(t.text(Float(edit.depth(m.source, t)))).")
    }
    switch item {
    case .fader(let i, let own): one(i, FaceTable.target[i], own: own)
    case .semis(let i), .wave(let i): step(i, way)
    case .button(.beat): faster(way)
    case .link(let e):
      let at = edit.row.firstIndex(of: e)! + way
      guard edit.row.indices.contains(at) else { return say(FaceWords.stands(e, in: edit.row)) }
      edit.begin()
      carry(e, to: at)
      edit.end()
    case .picture(let p):
      let (x, y) = stands(p)
      if let g = p.small && mover == nil ? y : mover == nil || x?.target != nil ? x : y { one(g.param, g.target) }
    case .only(let key): if let m = mover { deeper(m, FaceTable.targets[key]!) }
    case .mover(let i):
      let m = FaceMover.all[i]
      if let p = m.macro { edit.once { edit.set(p, edit.values[p] + 5 * Float(way)) } } else if m.isWheel { player.turnWheel(player.wheel + 0.05 * Double(way)) }
      wake(.live)
    default: break
    }
  }
}
