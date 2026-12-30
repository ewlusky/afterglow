// The synth's face - how each thing looks.
// SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
//
// Three layers. The still one is drawn again only when something in it changes. The live one has what moves while the synth
// sounds: the sound's picture, the movers and the keys. The card lies over both.

import Foundation

extension Ink { static let worn = InkCase.matte }

extension FaceScene {
  static func layer(_ t: FaceThing) -> FaceLayer {
    if t.card { return .card }
    switch t.item {
    case .sound, .mover, .keys: return .live
    default: return .still
    }
  }

  /// More shapes than a layer ever has (testThereIsRoomForAllItDraws).
  static func room(_ layer: FaceLayer) -> Int { layer == .still ? 16_000 : 6_000 }

  func draw(_ layer: FaceLayer, _ pen: inout FacePen) {
    let art = FaceArt(edit: edit, ink: ink, mover: mover, lit: sounding)
    for t in layout.things where t.shown && FaceScene.layer(t) == layer {
      pen.place(t.box, clip: t.clip)
      switch layer {
      case .still: still(t, art, &pen)
      case .live: live(t, art, &pen)
      case .card: card(t, art, &pen)
      }
    }
  }

  // MARK: the still layer

  private func still(_ t: FaceThing, _ art: FaceArt, _ pen: inout FacePen) {
    let k = art.ink.ink, say = k.say, box = t.box
    /// A mover is chosen, and it cannot move this.
    func cannot(_ target: SynthTarget?) { if mover != nil, target == nil { pen.alpha = 0.38 } }
    switch t.item {
    case .ground(.panel): pen.fill(corner: 24, k.panel)
    case .ground(.square): pen.fill(corner: 0, k.panel)
    case .ground(.edge): pen.fill(corner: 0, k.button)

    case .word(let w): word(w, k, &pen)

    case .button(.before): symbol("chevron.left", 20, Ink.cream, &pen)
    case .button(.after): symbol("chevron.right", 20, Ink.cream, &pen)
    case .button(.name):
      var size: Double = layout.shape == .low ? 19 : screen.w > 680 ? 24 : 21
      // (on the narrowest iPhone a long name is written smaller)
      let name = edit.synth.name, room = box.w - (changed ? 24 : 12)
      while size > 15, FaceFont.width(name, size, .bold) > room { size -= 1 }
      pen.write(FaceFont.cut(name, size, .bold, in: room), size, .bold, Ink.cream, in: box.inset(6, 0))
      // (a dot beside it: it is not as it was kept)
      if changed { pen.dot(6 + min(FaceFont.width(name, size, .bold), room) + 9, box.h / 2, 3, k.high) }
    case .button(.undo): symbol("arrow.uturn.backward", 19, Ink.cream, &pen, there: edit.canUndo)
    case .button(.redo): symbol("arrow.uturn.forward", 19, Ink.cream, &pen, there: edit.canRedo)
    case .button(.find): symbol("pianokeys", 19, instruments.isEmpty ? Ink.cream : k.high, &pen)
    case .button(.beat):                             // (a note, and how many of them a minute has)
      let s = FaceWords.tempo(edit.synth.tempo), wide = FaceFont.width(s, 15, .semibold), x = (box.w - wide - 16) / 2
      if pressed(t.item) { pen.fill(corner: 12, k.button) }
      note(x + 4.5, box.h / 2 + 5, edit.synth.steady ? k.high : Ink.cream, &pen)
      pen.write(s, 15, .semibold, Ink.cream, in: FaceBox(box.x + x + 16, box.y, wide + 2, box.h))
    case .button(.done):
      pen.fill(corner: 12, .white)
      pen.write("Done", 14, .bold, Ink.onLight, .middle)
    case .button(.more): button("More", k.button, &pen, pressed: pressed(t.item))
    case .button(.time):                             // (a note)
      let on = timed
      pen.fill(corner: 12, on ? k.main : pressed(t.item) ? k.rest : k.button)
      note(box.w / 2 - 3, box.h / 2 + 7, on ? Ink.onLight : k.high, &pen)
    case .button(.close): button("Close", k.button, &pen, pressed: pressed(t.item))
    case .button(.show):
      let on = player.showing
      if layout.keys { button("Show me", on ? Ink.cream : Ink.raised, &pen, on: on, pressed: pressed(t.item)) } else {
        if on { pen.fill(corner: 12, Ink.cream) }
        symbol(on ? "stop.fill" : "play.fill", 18, on ? Ink.onLight : Ink.cream, &pen)
      }
    case .button(.hold): button("Hold", keeps ? Ink.cream : Ink.raised, &pen, on: keeps, pressed: pressed(t.item))
    case .button(.down): button("−", Ink.raised, &pen, pressed: pressed(t.item), size: 19)
    case .button(.up): button("+", Ink.raised, &pen, pressed: pressed(t.item), size: 19)

    case .tab(let stage):
      let on = sheet == nil && stage == near
      pen.write(stage.tab, 14, .semibold, on ? Ink.cream : Ink.dim, .middle)
      if on { pen.fill(FaceBox(box.midX - 14, box.bottom - 5, 28, 3), corner: 1.5, Ink.cream) }
    case .head(let stage):
      pen.write(stage.title, 18, .bold, Ink.cream)
      pen.write("More", 13, .medium, say, .right)
    case .effect(let key):
      let name = FaceTable.groups(key)[0].group, room = box.w - FaceFont.width(name, 15, .bold) - 10, said = state(of: key)
      pen.write(name, 15, .bold, Ink.cream)
      pen.write(said.first { FaceFont.width($0, 13, .medium) <= room } ?? "", 13, .medium, say, .right)

    case .link(let key): link(key, art, &pen, pressed: pressed(t.item))

    case .picture(let p):
      let (x, y) = art.grips(p, at: box.w / 4, w: box.w, h: box.h)
      if p == .amp || p == .env2 { cannot(nil) } else { cannot(x?.target ?? y?.target) }
      if let o = over, !p.small, FacePicture(rawValue: "osc\(o + 1)") == p { pen.fill(corner: 12, k.button) }
      art.draw(p, &pen)
    case .fader(let i, let own):
      let p = FaceTable.params[i], to = own ? nil : FaceTable.target[i], d = art.depth(to)
      if !own { cannot(to) }
      let name = p.groupKey == "sub" || p.groupKey == "noise" ? (sheet == nil ? p.group : p.name) : p.name
      let value = d == 0 ? edit.text(i) : to!.text(Float(d))
      label(name, value, white: d != 0, k, &pen)
      under(&pen) { art.line(i, to, plain: own, &$0) }
    case .only(let key):
      let to = FaceTable.targets[key]!, d = art.depth(to), moved = mover == nil && !edit.all(to: to).isEmpty
      let name = ["voice.pitch": "Pitch", "voice.level": "Level", "voice.pan": "Left and right"][key]!
      label(name, d != 0 ? to.text(Float(d)) : moved ? "moved" : "still", white: d != 0, k, &pen)
      under(&pen) { art.line(to, &$0) }
    case .semis(let i):
      let to = FaceTable.targets[FaceTable.params[i].groupKey + ".pitch"], d = art.depth(to)
      if d == 0 { cannot(nil) }
      pen.fill(corner: 12, k.button)
      pen.write("+", 19, .semibold, k.high, .middle, in: FaceBox(box.x, box.y + 1, box.w, 24))
      pen.write("−", 19, .semibold, k.high, .middle, in: FaceBox(box.x, box.bottom - 25, box.w, 24))
      pen.write(d == 0 ? edit.text(i) : to!.text(Float(d)).replacingOccurrences(of: " st", with: ""), 13, .semibold, d == 0 ? Ink.cream : .white, .middle)
    case .pick(let i, let c):
      let on = Int(edit.values[i]) == c, name = FaceTable.params[i].choices[c], own = mover.map { FaceTable.params[i].groupKey == $0.key } ?? false
      if !own { cannot(nil) }
      let word = FaceArt.icon(name) == nil               // (a word stands on the lighter ink, or it can hardly be read)
      if on { pen.fill(corner: 12, word ? k.high : k.main) } else if pressed(t.item) { pen.fill(corner: 12, k.button) }
      if word { pen.write(name, 14, .semibold, on ? Ink.onLight : k.high, .middle) } else { FaceArt.draw(name, on ? Ink.onLight : k.main, &pen) }
    case .wave(let i):
      let name = edit.text(i), own = FaceBox(box.x, box.y, box.w, box.h)
      cannot(nil)
      pen.fill(corner: 12, pressed(t.item) ? k.rest : k.button)
      let wide = FaceFont.width(name, 14, .semibold), room = box.w - 40 >= wide
      if room { pen.write(name, 14, .semibold, Ink.cream, in: FaceBox(box.midX - (wide + 30) / 2 + 30, box.y, wide + 2, box.h)) }
      pen.place(room ? FaceBox(box.midX - (wide + 30) / 2 - 2, box.y, 28, box.h) : own, clip: pen.clip)
      FaceArt.draw(name, k.high, &pen)
    case .file(let o): file(o, k, &pen, pressed: pressed(t.item))
    case .step(_, let up):
      cannot(nil)
      if pressed(t.item) { pen.fill(corner: 12, k.button) }
      symbol(up ? "chevron.right" : "chevron.left", 16, k.high, &pen)
    case .opens(let i):
      pen.fill(corner: 12, k.button)
      pen.write(FaceTable.params[i].name, 14, .semibold, Ink.cream, in: box.inset(12, 0))
      pen.write(edit.text(i), 14, .semibold, k.high, .right, in: FaceBox(box.x + 12, box.y, box.w - 40, box.h))
      pen.write("chevron.down", 12, .semibold, k.high, .middle, in: FaceBox(box.right - 26, box.y, 20, box.h), symbol: true)

    case .route(let place):
      guard let r = edit.routes[place] else { return }
      let far = r.to.text(r.depth), wide = FaceFont.width(far, 13, .bold) + 2
      let name = (mover == nil ? FaceWords.short(FaceMover.of(r.from)) + " → " : "") + FaceWords.short(r.to)
      let size: Double = FaceFont.width(name, 14, .medium) > box.w - wide - 8 ? 13 : 14
      pen.write(name, size, .medium, Ink.cream, in: FaceBox(box.x, box.y, box.w - wide - 8, box.h))
      pen.write(far, 13, .bold, .white, .right)
    case .drop: pen.write("xmark", 14, .semibold, say, .middle, symbol: true)
    case .by(let place):
      let by = edit.routes[place]?.by.map { "as much as \(FaceWords.short(FaceMover.of($0)))" } ?? "always"
      pen.write(by, 13, .medium, say, in: FaceBox(box.x, box.y, box.w - 24, 28))
      pen.write("chevron.down", 11, .semibold, say, .right, in: FaceBox(box.x, box.y, box.w - 15, 28), symbol: true)
    default: break
    }
  }

  private func word(_ w: FaceWord, _ k: Ink, _ pen: inout FacePen) {
    let box = pen.box
    switch w {
    case .line:
      let size: Double = layout.shape == .low ? 14 : screen.w < 680 ? 15 : 16
      // (what it is gives way to what to do where there is no room for both)
      let long = FaceFont.wrapped(words, size, .semibold, in: box.w).count > 2, last = words.range(of: ". ").map { String(words[$0.upperBound...]) }
      pen.write(FaceFont.balanced(long ? last ?? words : words, size, .semibold, in: box.w), size, .semibold, mover == nil ? Ink.cream : .white, .middle, lines: 2)
    case .side: pen.write(mover?.name ?? "The sound", 18, .bold, Ink.cream)
    case .routes:
      let n = listed.count
      pen.write(mover != nil ? (n == 0 ? "It moves nothing yet" : "It moves") : n == 0 ? "Nothing moves in it yet" : "What moves in it: \(n)", 13, .medium, k.say)
    case .follows: pen.write("It follows the curve in Each note: what you give it swells and falls with the note.", 14, .medium, k.say, lines: 3)
    case .title: pen.write(sheet?.title ?? "", 22, .bold, Ink.cream)
    case .heading(let group): pen.write(FaceTable.groups(group)[0].group, 16, .bold, k.high)
    case .label(let i): pen.write(FaceTable.params[i].name, 14, .semibold, Ink.cream)
    case .help(let i): pen.write(FaceWords.help(i), 13, .medium, k.say, lines: max(1, Int(box.h / FaceFont.line(13))))
    default: break
    }
  }

  /// The part whose tab is lit: the one a finger's width inside the row's left edge.
  var near: FaceStage {
    let l = layout
    guard let room = l.rooms[.flow] else { return .sound }
    let at = rolledTo(.flow)
    if at >= room.most - 4, l.shape == .low || room.stops.last != room.stops.dropLast().last { return .effects }
    return FaceStage.allCases.last { l.starts[$0]! <= at + room.box.w * 0.3 } ?? .sound
  }

  /// An effect in two words, beside its name; and in one, where there is no room for them.
  private func state(of key: String) -> [String] {
    guard edit.heard(key) else { return ["Off"] }
    func t(_ own: String) -> String { edit.text(FaceTable.at("\(key).\(own)")) }
    switch key {
    case "drive": return ["\(t("kind")), \(t("amount"))", t("kind")]
    case "eq":                                       // (what it does most)
      let most = ["low", "mid", "high"].max { abs(edit["eq." + $0]) < abs(edit["eq." + $1]) }!
      return ["\(FaceTable.params[FaceTable.at("eq." + most)].name) \(t(most))", t(most)]
    case "phaser", "chorus": return [t("rate")]
    case "comp": return ["\(t("ratio")), \(t("threshold"))", t("ratio")]
    case "delay": return [edit.choice("delay.note") == "Free" ? t("time") : t("note")]
    default: return ["\(t("size")), \(t("decay"))", t("decay")]
    }
  }

  /// The name of a wave of the person's own; or, as large as there is room, that it waits for one.
  private func file(_ o: Int, _ k: Ink, _ pen: inout FacePen, pressed: Bool) {
    let box = pen.box, held = over == o, sign = held ? Ink.onLight : k.high, word = held ? Ink.onLight : Ink.cream
    pen.fill(corner: 12, held ? Ink.cream : pressed ? k.button.mix(.white, 0.12) : k.button)
    if let w = edit.waves[o], listening[o] == nil {
      let size = 14.0, room = box.w - 44
      pen.write(FaceFont.cut(w.name, size, .semibold, in: room), size, .semibold, word, in: FaceBox(box.x + 12, box.y, room + 2, box.h))
      pen.write("folder", 13, .semibold, sign, .middle, in: FaceBox(box.right - 32, box.y, 24, box.h), symbol: true)
      return
    }
    let title = listening[o] != nil ? "Listening" : held ? "Let go here" : "Pick a sound", wide = box.w - 12
    let small = "A wavetable, or one long note", lines = FaceFont.wrapped(small, 13, .medium, in: wide).count, below = Double(lines) * FaceFont.line(13)
    let above = box.h >= 26 + 22 + 4 + below + 12, said = box.h >= 22 + 4 + below + 12 && listening[o] == nil
    guard above || said else {                        // (one line, with its sign before it)
      let w = FaceFont.width(title, 14, .semibold), x = box.midX - (w + 24) / 2
      pen.write("folder", 14, .semibold, sign, .middle, in: FaceBox(x, box.y, 18, box.h), symbol: true)
      pen.write(title, 14, .semibold, word, in: FaceBox(x + 24, box.y, w + 2, box.h))
      return
    }
    var y = box.midY - ((above ? 26 : 0) + 22 + (said ? 4 + below : 0)) / 2
    if above {
      pen.write("folder", 18, .semibold, sign, .middle, in: FaceBox(box.x, y, box.w, 24), symbol: true)
      y += 26
    }
    pen.write(title, 15, .semibold, word, .middle, in: FaceBox(box.x + 6, y, wide, 22))
    if said { pen.write(small, 13, .medium, held ? Ink.onLight : k.say, .middle, in: FaceBox(box.x + 6, y + 26, wide, below), lines: lines) }
  }

  /// A tile of the row of effects: lit when it is heard, white when the mover that is chosen moves something in it, light
  /// while a finger carries it.
  private func link(_ key: String, _ art: FaceArt, _ pen: inout FacePen, pressed: Bool) {
    let k = art.ink.ink, on = key == effect, held = carried == key, room = pen.box, inner = FaceBox(room.x + 1, room.y, room.w - 2, room.h)
    if held { pen.fill(inner, corner: 10, Ink.cream) } else if on || pressed { pen.fill(inner, corner: 10, k.button) }
    let moved = mover.map { m in edit.routes.contains { r in r.map { $0.from == m.source && $0.depth != 0 && $0.to.key.hasPrefix(key + ".") } ?? false } } ?? false
    FaceArt.draw(key, held ? Ink.onLight : moved ? .white : edit.heard(key) ? (on ? k.high : k.main) : k.rest, &pen)
  }

  /// A quarter note whose head lies there in the box.
  private func note(_ x: Double, _ y: Double, _ c: RGB, _ pen: inout FacePen) {
    pen.dot(x, y, 4.6, c)
    pen.fill(FaceBox(pen.box.x + x + 2.8, pen.box.y + y - 18, 1.8, 18), corner: 0.9, c)
  }
  private func symbol(_ name: String, _ size: Double, _ c: RGB, _ pen: inout FacePen, there: Bool = true) {
    if !there { pen.alpha = 0.35 }
    pen.write(name, size, .semibold, c, .middle, symbol: true)
  }
  private func button(_ s: String, _ c: RGB, _ pen: inout FacePen, on: Bool = false, pressed: Bool = false, size: Double = 14) {
    pen.fill(corner: 12, pressed ? c.mix(.white, 0.12) : c)
    pen.write(s, size, .semibold, on ? Ink.onLight : Ink.cream, .middle)
  }
  private func label(_ name: String, _ value: String, white: Bool, _ k: Ink, _ pen: inout FacePen) {
    let b = pen.box, wide = FaceFont.width(value, 13, white ? .bold : .medium) + 2, h = min(22, b.h - 22)
    pen.write(name, 14, .semibold, Ink.cream, in: FaceBox(b.x, b.y, b.w - wide - 6, h))
    pen.write(value, 13, white ? .bold : .medium, white ? .white : k.say, .right, in: FaceBox(b.right - wide, b.y, wide, h))
  }
  /// The line of dots under its words.
  private func under(_ pen: inout FacePen, _ draw: (inout FacePen) -> Void) {
    let b = pen.box, clip = pen.clip, alpha = pen.alpha
    pen.place(FaceBox(b.x, b.bottom - 22, b.w, 20), clip: clip)
    pen.alpha = alpha
    draw(&pen)
  }

  // MARK: the live layer

  private func live(_ t: FaceThing, _ art: FaceArt, _ pen: inout FacePen) {
    switch t.item {
    case .sound: picture(&pen, art.ink.ink)
    case .mover(let i): tile(FaceMover.all[i], art, &pen)
    case .keys: keys(&pen, art.ink)
    default: break
    }
  }

  private func picture(_ pen: inout FacePen, _ k: Ink) {
    guard !dots.isEmpty, pen.box.w > 40, pen.box.h > 40, !pen.box.apart(from: pen.clip) else { return }
    // (half on the screen while the row of parts moves: then all of it is drawn, the others' ground lies beside it)
    let r = min(pen.w, pen.h) * 0.47, x = pen.box.midX, y = pen.box.midY
    let gone = clock - struck, held = player.notes.isEmpty && !sounding
    // (where in its picture a held note stands: it waits before the end, until it is let go)
    let at: Double? = gone > 60 && held ? nil : held ? (freed >= struck ? min(1.36, freed - struck) + clock - freed : nil) : min(1.36, gone)
    let place = at.map { SoundPicture.place(seconds: $0) }.flatMap { $0 < 1.05 ? $0 : nil }
    if let more = more, mover != nil {
      PictureLight.compare(dots, with: more, in: &pen.list, x: x, y: y, radius: r, ink: k, at: place)
    } else {
      PictureLight.draw(dots, in: &pen.list, x: x, y: y, radius: r, ink: k, at: place)
    }
  }

  private func tile(_ m: FaceMover, _ art: FaceArt, _ pen: inout FacePen) {
    let box = pen.box, clip = pen.clip, on = mover?.key == m.key, used = edit.routes.contains { r in r.map { ($0.from == m.source || $0.by == m.source) && $0.depth != 0 } ?? false }
    if on {
      pen.fill(corner: 14, .white)
      pen.fill(box.inset(2.5, 2.5), corner: 11.5, Ink.table)
    } else if pressed(.mover(FaceMover.place(m.key))) {
      pen.fill(corner: 14, Ink.board)
    }
    pen.write(m.name, 13, .semibold, on ? .white : used ? Ink.cream : Ink.dim, .middle, in: FaceBox(box.x, box.bottom - 23, box.w, 18))
    pen.place(FaceBox(box.midX - 29, box.y + 2, 58, box.h - 25), clip: clip)
    let k = art.ink.ink
    let light: RGB = on ? .white : used ? k.main : RGB(0x6B6572), rest = on || used ? art.ink.faint : RGB(0x2F2B37)
    let (x, y, h) = (pen.w / 2, pen.h / 2, pen.h), (last, live) = hand

    /// Seven by seven dots about the middle.
    func seven(_ each: (_ i: Double, _ j: Double, _ x: Double, _ y: Double) -> (Double, RGB)) {
      for i in -3...3 {
        for j in -3...3 {
          let (a, b) = (x + Double(i) * 6, y + Double(j) * 6), (r, c) = each(Double(i), Double(j), a, b)
          pen.dot(a, b, r, c)
        }
      }
    }
    switch m.key {
    case "strike": seven { i, j, _, _ in
      let d = hypot(i, j), age = clock - struck, there = abs(d - 2) < 0.6 || d < 0.5
      return (there ? 2.4 : 1, abs(d - 1 - age * 14) < 0.8 && age < 0.3 ? .white : there ? light : rest)
    }
    case "press": seven { i, j, _, _ in
      let d = hypot(i, j), p = live ? last.press : 0, far = 2.6 + 2.4 * p
      return (max(0.9, 3 * (1 - d / far)), d < far ? (p > d / 4 ? .white : light) : rest)
    }
    case "slide": seven { i, j, _, _ in
      let z = live ? (last.slide - 0.5) * 6 : 0, there = i == 0 || i == 1
      return (there ? max(1, 2.4 - 0.25 * abs(j + z)) : 1, there ? (live && abs(j + z) < 0.7 ? .white : light) : rest)
    }
    case "bend": seven { i, j, _, _ in
      let z = live ? bounded(last.bend, -3, 3) : 0
      return (j == 0 ? max(1, 2.6 - 0.25 * abs(i - z)) : 1, j == 0 ? (live && abs(i - z) < 0.6 ? .white : light) : rest)
    }
    case "lift": seven { i, j, _, _ in
      let there = abs(hypot(i, j) - 2.6) < 0.55
      return (there ? (j < 0 ? 2.6 : 1.6) : 1, there ? (clock - freed < 0.4 ? .white : light) : rest)
    }
    case "dice": seven { i, j, _, _ in
      let there = (abs(i) == 2 && abs(j) == 2) || (i == 0 && j == 0)
      return (there ? 3.2 : 0.9, there ? light : rest)
    }
    case "env2", "amp": curve(m.key, light, rest, &pen)
    case "key":
      for i in 0..<7 {
        for j in 0...i {
          pen.dot(x + Double(i - 3) * 6, h - 5 - Double(j) * 5.4, 2 - 0.1 * Double(j), live && abs(Double(last.key - 36) / 8 - Double(i)) < 0.7 ? .white : light)
        }
      }
    default:
      if m.isLFO {
        let shape = edit.choice(m.key + ".shape"), at = calm ? 0 : edit.pace(m.key) * clock + edit[m.key + ".phase"] / 100
        for i in 0..<11 {
          let u = (Double(i) - 5) / 11, z = FaceWave.value(shape, (u + 0.5 + at).truncatingRemainder(dividingBy: 2))
          pen.dot(x + Double(i - 5) * 4.8, y - z * h * 0.33, i == 5 ? 3.6 : 1.9, i == 5 ? (on || used ? .white : RGB(0x8D8794)) : light)
        }
      } else {                                       // (a macro, or the wheel)
        let v = m.macro.map { Double(edit.values[$0]) / 100 } ?? player.wheel, r = h * 0.4
        func spot(_ u: Double) -> (Double, Double) { let a = (-140 + 280 * u) * Double.pi / 180; return (x + r * sin(a), y + 2 - r * cos(a)) }
        for i in 0..<13 {
          let (a, b) = spot(Double(i) / 12)
          pen.dot(a, b, 1.2 + 1.5 * Double(i) / 13, Double(i) <= v * 12 ? light : rest)
        }
        let (a, b) = spot(v)
        pen.dot(a, b, 4, Ink.cream)
        pen.write("\(Int((v * 100).rounded()))", 14, .semibold, on ? .white : Ink.cream, .middle, in: FaceBox(pen.box.x, pen.box.y + 2, pen.box.w, pen.box.h))
      }
    }
  }

  private func curve(_ e: String, _ light: RGB, _ rest: RGB, _ pen: inout FacePen) {
    func knob(_ n: String) -> Double { edit.knob(FaceTable.at("\(e).\(n)")) }
    let hold = edit[e + ".sustain"] / 100, a = 0.06 + 0.3 * knob("attack"), d = a + 0.08 + 0.3 * knob("decay"), s = d + 0.12, r = s + 0.06 + 0.3 * knob("release")
    func fall(_ u: Double, _ from: Double, _ to: Double) -> Double { let z = 1 - (u - from) / (to - from); return z * z }
    for i in 0..<9 {
      let u = (Double(i) + 0.5) / 9
      let z = u < a ? u / a : u < d ? hold + (1 - hold) * fall(u, a, d) : u < s ? hold : u < r ? hold * fall(u, s, r) : 0
      for j in 0..<6 {
        let there = Double(j) / 5.2 <= z
        pen.dot(pen.w / 2 + Double(i - 4) * 5.4, pen.h - 5 - Double(j) * 6, there ? 2.2 : 0.9, there ? light : rest)
      }
    }
  }

  private func keys(_ pen: inout FacePen, _ ink: FaceInk) {
    let k = ink.ink, down = Dictionary(player.notes.values.map { ($0.key, $0) }) { a, _ in a }, all = edit.synth.played
    for key in FaceKeys(pen.box, from: low).all {
      let b = key.box, n = down[key.note] ?? FacePlayer.Note(key.note, of: all)
      let c = n != nil ? k.main : key.black ? RGB(0x211E29) : k.deep.mix(k.rest, 0.42)
      let own = FaceBox(b.x + 1.5, b.y, b.w - 3, b.h)
      // (round below, straight above)
      if key.black {
        pen.fill(FaceBox(own.x - 2, own.y, own.w + 4, own.h + 2), corner: 8, Ink.ground)
        pen.fill(FaceBox(own.x - 2, own.y, own.w + 4, 12), Ink.ground)
      }
      pen.fill(own, corner: 7, c)
      pen.fill(FaceBox(own.x, own.y, own.w, 12), c)
      let x = b.midX - pen.box.x, foot = b.bottom - pen.box.y
      guard let n = n else {
        if !key.black { pen.dot(x, foot - 16, key.note % 12 == 0 ? 7 : 3.4, key.note % 12 == 0 ? Ink.cream : k.rest.mix(k.main, 0.5)) }
        continue
      }
      // (light rises up the key as the finger presses, and leans the way it bends)
      let up = bounded(0.28 + 0.72 * max(n.press, (n.slide - 0.5) * 2)) * b.h
      for y in stride(from: 5.0, to: up, by: 7) {
        for dx in stride(from: 6.0, to: b.w - 4, by: 7) {
          let px = b.x - pen.box.x + dx, near = max(0, 1 - abs(px - x - n.bend * 6) / (b.w * 0.6))
          pen.dot(px, foot - y, 3.5 * near * (1 - y / up * 0.75), .white)
        }
      }
    }
  }

  // MARK: a card

  private func card(_ t: FaceThing, _ art: FaceArt, _ pen: inout FacePen) {
    let box = t.box, dark = Ink.onLight
    switch t.item {
    case .ground(.card):
      pen.fill(FaceBox(box.x - 1, box.y - 1, box.w + 2, box.h + 2), corner: 21, Ink.edge)
      pen.fill(corner: 20, Ink.raised)
    case .ground: pen.fill(corner: 18, Ink.cream)
    case .offer(let i):
      if case .sounds = self.card {
        let s = sounds[i], r = (box.h - 46) / 2
        if i == number || pressed(t.item) { pen.fill(corner: 14, Ink.table) }
        let y = box.y + 12 + r, size: Double = FaceFont.width(s.name, 14, .semibold) > box.w - 6 ? 13 : 14
        // (only as far as the list goes)
        let seen = (gallery[s.name]?.dots ?? []).filter { t.clip.holds(box.midX, y + $0.y * r) }
        PictureLight.draw(seen, in: &pen.list, x: box.midX, y: y, radius: r, ink: s.ink)
        pen.write(FaceFont.cut(s.name, size, .semibold, in: box.w - 6), size, .semibold, Ink.cream, .middle, in: FaceBox(box.x, box.bottom - 28, box.w, 20))
        return
      }
      let on: Bool, name: String
      switch self.card {
      case .choices(let p): (on, name) = (Int(edit.values[p]) == i, FaceTable.params[p].choices[i])
      case .by(let place):
        let who = FaceLayout.partners(mover)[i]
        (on, name) = (edit.routes[place]?.by == who?.source, who.map { "as much as \(FaceWords.short($0))" } ?? "always")
      default: return
      }
      if on { pen.fill(corner: 12, Ink.cream) } else if pressed(t.item) { pen.fill(corner: 12, Ink.edge) }
      var pictured = false
      if case .choices(let p) = self.card { pictured = FaceTable.params[p].choices.allSatisfy { FaceArt.icon($0) != nil } }
      let left: Double = pictured ? 46 : 14
      pen.write(name, FaceFont.width(name, 15, .semibold) > box.w - left - 14 ? 13 : 15, .semibold, on ? dark : Ink.cream, in: FaceBox(box.x + left, box.y, box.w - left - 14, box.h))
      if pictured {
        pen.place(FaceBox(box.x + 10, box.y, 28, box.h), clip: pen.clip)
        FaceArt.draw(name, on ? dark : art.ink.ink.main, &pen)
      }
    case .word(.yours): pen.write("Yours", 15, .bold, Ink.cream)
    case .word(.ours): pen.write("Made for it", 15, .bold, Ink.cream)
    case .word(let w):
      if self.card == .naming { pen.write("Keep this sound as", 14, .bold, dark) }
      if self.card == .tempo {
        if w == .exact { pen.write("Tempo, beats a minute", 14, .bold, dark) } else { pen.write("\(Int(FaceEdit.tempos.lowerBound)) to \(Int(FaceEdit.tempos.upperBound))", 13, .medium, dark, .right) }
      }
      guard case .exact(let i) = self.card else { return }
      let p = FaceTable.params[i]
      switch w {
      case .exact: pen.write(FaceWords.full(i), 14, .bold, dark)
      case .range: pen.write("\(p.text(p.range.lowerBound)) to \(p.text(p.range.upperBound))", 13, .medium, dark, .right)
      default: pen.write(p.unit, 14, .semibold, dark)
      }
    case .field:
      pen.fill(FaceBox(box.x, box.bottom - 2, box.w + (self.card == .naming || self.card == .tempo ? 0 : 36), 2), dark)
      if let w = writes, !typing { pen.write(FaceFont.cut(w.text, 20, .semibold, in: box.w), 20, .semibold, dark) }
    case .button(.keep):
      pen.fill(corner: 12, pressed(t.item) ? .white : Ink.cream)
      pen.write("Keep this sound", 14, .semibold, dark, .middle)
    case .button(.remove): button("Remove", Ink.table, &pen, pressed: pressed(t.item))
    case .button(.tap):
      let down = pressed(t.item)
      pen.fill(corner: 16, down ? dark : Ink.cream.mix(dark, 0.16))
      pen.write("Tap the beat here", 17, .bold, down ? Ink.cream : dark, .middle)
    case .button(.steady):
      let on = edit.synth.steady
      pen.fill(corner: 12, on ? dark : Ink.cream.mix(dark, pressed(t.item) ? 0.2 : 0.09))
      pen.write("For every sound", 14, .semibold, on ? Ink.cream : dark, .middle)
    case .button(let b):
      let strong = b == .set
      pen.fill(corner: 12, strong ? dark : Ink.cream.mix(dark, pressed(t.item) ? 0.2 : 0.09))
      pen.write([.less: "−", .greater: "+", .start: self.card == .tempo ? "Its own, \(FaceWords.tempo(ownTempo))" : "Start value", .set: self.card != .naming ? "Set" : replaces ? "Replace" : "Keep"][b] ?? "", b == .less || b == .greater ? 19 : 14, .semibold, strong ? Ink.cream : dark, .middle)
    default: break
    }
  }
}
